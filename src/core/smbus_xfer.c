/* SPDX-License-Identifier: Apache-2.0 */
/* Typed SMBus transactions on top of the PIIX4 engine. */
#include <stddef.h>

#include "config.h"
#include "piix4_regs.h"
#include "smbus_core.h"
#include "smbus_engine.h"

#define SMB_ADDR_MAX 0x7fu

static int check(const struct smb_dev *dev, unsigned addr)
{
    if (dev == NULL || dev->hw == NULL || addr > SMB_ADDR_MAX) {
        return SMB_ERR_ARG;
    }
    return SMB_OK;
}

static int run(struct smb_dev *dev, unsigned prot, unsigned addr, int read,
               uint8_t cmd, struct smb_req *r)
{
    int rc = check(dev, addr);
    if (rc != SMB_OK) {
        return rc;
    }
    r->prot = prot;
    r->addr = addr;
    r->read = read;
    r->cmd = cmd;
    return smb_transact(dev, r);
}

int smb_quick(struct smb_dev *dev, unsigned addr, int read)
{
    struct smb_req r = {0};
    return run(dev, PIIX4_PROT_QUICK, addr, read != 0, 0u, &r);
}

int smb_read_byte(struct smb_dev *dev, unsigned addr, uint8_t *val)
{
    struct smb_req r = {0};
    if (val == NULL) {
        return SMB_ERR_ARG;
    }
    int rc = run(dev, PIIX4_PROT_BYTE, addr, 1, 0u, &r);
    if (rc == SMB_OK) {
        *val = r.d0;
    }
    return rc;
}

int smb_write_byte(struct smb_dev *dev, unsigned addr, uint8_t val)
{
    struct smb_req r = {0};
    /* Send Byte: the PIIX4 puts the HSTCMD register on the wire. */
    return run(dev, PIIX4_PROT_BYTE, addr, 0, val, &r);
}

int smb_read_byte_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t *val)
{
    struct smb_req r = {0};
    if (val == NULL) {
        return SMB_ERR_ARG;
    }
    int rc = run(dev, PIIX4_PROT_BYTE_DATA, addr, 1, cmd, &r);
    if (rc == SMB_OK) {
        *val = r.d0;
    }
    return rc;
}

int smb_write_byte_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t val)
{
    struct smb_req r = {0};
    r.d0 = val;
    return run(dev, PIIX4_PROT_BYTE_DATA, addr, 0, cmd, &r);
}

int smb_read_word_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint16_t *val)
{
    struct smb_req r = {0};
    if (val == NULL) {
        return SMB_ERR_ARG;
    }
    int rc = run(dev, PIIX4_PROT_WORD_DATA, addr, 1, cmd, &r);
    if (rc == SMB_OK) {
        *val = (uint16_t)(r.d0 | ((unsigned)r.d1 << 8));   /* SMBus words are little-endian */
    }
    return rc;
}

int smb_write_word_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint16_t val)
{
    struct smb_req r = {0};
    r.d0 = (uint8_t)(val & 0xffu);
    r.d1 = (uint8_t)(val >> 8);
    return run(dev, PIIX4_PROT_WORD_DATA, addr, 0, cmd, &r);
}

int smb_block_read(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t *buf, unsigned *len)
{
    struct smb_req r = {0};
    if (buf == NULL || len == NULL) {
        return SMB_ERR_ARG;
    }
    r.blk = buf;
    int rc = run(dev, PIIX4_PROT_BLOCK, addr, 1, cmd, &r);
    *len = (rc == SMB_OK) ? r.blk_len : 0u;
    return rc;
}

int smb_block_write(struct smb_dev *dev, unsigned addr, uint8_t cmd, const uint8_t *buf, unsigned len)
{
    struct smb_req r = {0};
    uint8_t copy[SMB_CFG_BLOCK_MAX];
    if (buf == NULL || len == 0u || len > SMB_CFG_BLOCK_MAX) {
        return SMB_ERR_ARG;
    }
    for (unsigned i = 0; i < len; i++) {
        copy[i] = buf[i];
    }
    r.blk = copy;
    r.blk_len = len;
    return run(dev, PIIX4_PROT_BLOCK, addr, 0, cmd, &r);
}
