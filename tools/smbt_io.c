/* SPDX-License-Identifier: Apache-2.0 */
#include "smbt_io.h"

#include <devctl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

#include "config.h"

int smbt_fd = -1;

/* Each devctl takes its header immediately followed by the data bytes. */
struct send_msg {
    i2c_send_t hdr;
    uint8_t data[2];
};
struct recv_msg {
    i2c_recv_t hdr;
    uint8_t data[1];
};
struct sendrecv_msg {
    i2c_sendrecv_t hdr;
    uint8_t data[1];
};

/* After a failed devctl: name the I2C status the driver recorded. */
int smbt_report(const char *what, unsigned addr, int rc)
{
    i2c_status_t st = 0;
    int src = devctl(smbt_fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL);
    fprintf(stderr, "smbus-tool: %s 0x%02x: %s", what, addr, strerror(rc));
    if (src == EOK && (st & I2C_STATUS_NACK)) {
        fprintf(stderr, "; NACK (no device acknowledged)\n");
    } else if (src == EOK && (st & I2C_STATUS_ARBL)) {
        fprintf(stderr, "; bus collision (arbitration lost)\n");
    } else if (src == EOK) {
        fprintf(stderr, "; status 0x%x\n", (unsigned)st);
    } else {
        fprintf(stderr, "\n");
    }
    return rc;
}

int smbt_status_is_nack(void)
{
    i2c_status_t st = 0;
    return devctl(smbt_fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL) == EOK && (st & I2C_STATUS_NACK);
}

/* SMBus read-byte (receive only); silent, the caller classifies errors. */
int smbt_read_byte(unsigned addr, uint8_t *val)
{
    struct recv_msg m;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.len = 1;
    m.hdr.stop = 1;
    int rc = devctl(smbt_fd, DCMD_I2C_RECV, &m, sizeof(m), NULL);
    if (rc == EOK) {
        *val = m.data[0];
    }
    return rc;
}

/* SMBus read-byte-data: command byte out, one byte back. */
int smbt_read_byte_data(unsigned addr, unsigned off, uint8_t *val)
{
    struct sendrecv_msg m;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.send_len = 1;
    m.hdr.recv_len = 1;
    m.hdr.stop = 1;
    m.data[0] = (uint8_t)off;
    int rc = devctl(smbt_fd, DCMD_I2C_SENDRECV, &m, sizeof(m), NULL);
    if (rc != EOK) {
        return smbt_report("read", addr, rc);
    }
    *val = m.data[0];
    return EOK;
}

/* SMBus write-byte-data. A device busy programming a previous byte NACKs:
 * retry a bounded number of times before reporting the error. */
int smbt_write_byte_data(unsigned addr, unsigned off, uint8_t val)
{
    struct send_msg m;
    int rc = EIO;
    for (unsigned attempt = 0; attempt <= SMB_CFG_TOOL_WRITE_RETRIES; attempt++) {
        memset(&m, 0, sizeof(m));
        m.hdr.slave.addr = addr;
        m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
        m.hdr.len = 2;
        m.hdr.stop = 1;
        m.data[0] = (uint8_t)off;
        m.data[1] = val;
        rc = devctl(smbt_fd, DCMD_I2C_SEND, &m, sizeof(m), NULL);
        if (rc == EOK || !smbt_status_is_nack()) {
            break;
        }
        usleep(SMB_CFG_TOOL_RETRY_DELAY_US);
    }
    return rc == EOK ? EOK : smbt_report("write", addr, rc);
}

int smbt_read_range(unsigned addr, unsigned off, unsigned n, uint8_t *buf)
{
    for (unsigned i = 0; i < n; i++) {
        if (smbt_read_byte_data(addr, off + i, &buf[i]) != EOK) {
            return SMBT_EXIT_XFER;
        }
    }
    return 0;
}

int smbt_write_range(unsigned addr, unsigned off, const uint8_t *buf, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        if (smbt_write_byte_data(addr, off + i, buf[i]) != EOK) {
            return SMBT_EXIT_XFER;
        }
    }
    return 0;
}
