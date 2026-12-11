/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Mapping of I2C-style send / receive requests (what the QNX I2C DDK hands a
 * master driver) onto the SMBus transactions a PIIX4 can perform. Shapes
 * with no SMBus equivalent are refused with SMB_ERR_UNSUPP rather than
 * approximated. See docs/decisions/0002-i2c-to-smbus-mapping.md.
 */
#include <stddef.h>

#include "config.h"
#include "smbus_core.h"

#define SMB_I2C_BLOCK_SEND_MIN 4u                       /* cmd + at least 3 data bytes */
#define SMB_I2C_BLOCK_SEND_MAX (1u + SMB_CFG_BLOCK_MAX) /* cmd + 32 data bytes */

static int take_pending(struct smb_dev *dev, unsigned addr, uint8_t *cmd)
{
    int pending = dev->pending_cmd;
    unsigned owner = dev->pending_addr;
    dev->pending_cmd = -1;
    if (pending < 0) {
        return 0;
    }
    if (owner != addr) {
        return -1;
    }
    *cmd = (uint8_t)pending;
    return 1;
}

int smb_i2c_send(struct smb_dev *dev, unsigned addr, const uint8_t *buf, unsigned len, int stop)
{
    uint8_t unused;
    if (dev == NULL || addr > 0x7fu || (len > 0u && buf == NULL)) {
        return SMB_ERR_ARG;
    }
    if (take_pending(dev, addr, &unused) != 0) {
        return SMB_ERR_UNSUPP;   /* write after an unfinished command write */
    }
    if (!stop) {
        if (len != 1u) {
            return SMB_ERR_UNSUPP;
        }
        dev->pending_cmd = buf[0];
        dev->pending_addr = addr;
        return SMB_OK;
    }
    switch (len) {
    case 0u:
        return smb_quick(dev, addr, 0);
    case 1u:
        return smb_write_byte(dev, addr, buf[0]);
    case 2u:
        return smb_write_byte_data(dev, addr, buf[0], buf[1]);
    case 3u:
        return smb_write_word_data(dev, addr, buf[0], (uint16_t)(buf[1] | ((unsigned)buf[2] << 8)));
    default:
        if (len >= SMB_I2C_BLOCK_SEND_MIN && len <= SMB_I2C_BLOCK_SEND_MAX) {
            return smb_block_write(dev, addr, buf[0], buf + 1, len - 1u);
        }
        return SMB_ERR_UNSUPP;
    }
}

int smb_i2c_recv(struct smb_dev *dev, unsigned addr, uint8_t *buf, unsigned len, int stop)
{
    uint8_t cmd = 0u;
    (void)stop;   /* every SMBus transaction ends with a stop condition */
    if (dev == NULL || addr > 0x7fu || (len > 0u && buf == NULL)) {
        return SMB_ERR_ARG;
    }
    int pending = take_pending(dev, addr, &cmd);
    if (pending < 0) {
        return SMB_ERR_UNSUPP;   /* command was written to another address */
    }
    if (pending) {
        if (len == 1u) {
            return smb_read_byte_data(dev, addr, cmd, buf);
        }
        if (len == 2u) {
            uint16_t w = 0u;
            int rc = smb_read_word_data(dev, addr, cmd, &w);
            if (rc == SMB_OK) {
                buf[0] = (uint8_t)(w & 0xffu);
                buf[1] = (uint8_t)(w >> 8);
            }
            return rc;
        }
        return SMB_ERR_UNSUPP;
    }
    if (len == 0u) {
        return smb_quick(dev, addr, 1);
    }
    if (len == 1u) {
        return smb_read_byte(dev, addr, buf);
    }
    return SMB_ERR_UNSUPP;
}

int smb_i2c_xfer(struct smb_dev *dev, unsigned addr, const uint8_t *sbuf, unsigned slen,
                 uint8_t *rbuf, unsigned rlen)
{
    int rc = SMB_OK;
    if (slen > 0u) {
        rc = smb_i2c_send(dev, addr, sbuf, slen, rlen == 0u);
    }
    if (rc == SMB_OK && (rlen > 0u || slen == 0u)) {
        rc = smb_i2c_recv(dev, addr, rbuf, rlen, 1);
    }
    return rc;
}

int smb_i2c_class(int status)
{
    switch (status) {
    case SMB_OK:       return SMB_I2C_DONE;
    case SMB_ERR_NACK: return SMB_I2C_NACK;
    case SMB_ERR_BUS:  return SMB_I2C_ARBL;
    default:           return SMB_I2C_ERROR;
    }
}
