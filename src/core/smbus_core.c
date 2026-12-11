/* SPDX-License-Identifier: Apache-2.0 */
#include "smbus_core.h"

#include <stddef.h>

#include "config.h"
#include "piix4_regs.h"
#include "smbus_engine.h"

size_t smb_dev_sizeof(void)
{
    return sizeof(struct smb_dev);
}

int smb_bind(struct smb_dev *dev, const struct smb_hw *hw, unsigned base)
{
    if (dev == NULL || hw == NULL || hw->in8 == NULL || hw->out8 == NULL ||
        hw->delay_us == NULL || base == 0u) {
        return SMB_ERR_ARG;
    }
    dev->hw = hw;
    dev->base = base;
    dev->poll_max = SMB_CFG_POLL_MAX;
    dev->poll_delay_us = SMB_CFG_POLL_DELAY_US;
    dev->busy_retries = SMB_CFG_BUSY_RETRIES;
    dev->pending_cmd = -1;
    dev->pending_addr = 0u;
    return SMB_OK;
}

static uint8_t rd(const struct smb_dev *dev, unsigned reg)
{
    return dev->hw->in8(dev->hw->ctx, dev->base + reg);
}

int smb_probe(const struct smb_dev *dev)
{
    if (dev == NULL || dev->hw == NULL) {
        return SMB_ERR_ARG;
    }
    /* An unmapped I/O range reads back 0xFF on every port. A real PIIX4
     * never reports all status and control bits set at once. */
    if (rd(dev, PIIX4_SMBHSTSTS) == 0xffu && rd(dev, PIIX4_SMBHSTCNT) == 0xffu) {
        return SMB_ERR_NODEV;
    }
    return SMB_OK;
}

static void wr(const struct smb_dev *dev, unsigned reg, uint8_t value)
{
    dev->hw->out8(dev->hw->ctx, dev->base + reg, value);
}

static void poll_delay(const struct smb_dev *dev)
{
    dev->hw->delay_us(dev->hw->ctx, dev->poll_delay_us);
}

/* Write-one-to-clear every latched completion / error bit. */
static void clear_status(const struct smb_dev *dev)
{
    uint8_t sts = rd(dev, PIIX4_SMBHSTSTS);
    if ((sts & PIIX4_STS_CLEAR_MASK) != 0u) {
        wr(dev, PIIX4_SMBHSTSTS, (uint8_t)(sts & PIIX4_STS_CLEAR_MASK));
    }
}

int smb_bus_reset(struct smb_dev *dev)
{
    if (dev == NULL || dev->hw == NULL) {
        return SMB_ERR_ARG;
    }
    dev->pending_cmd = -1;
    wr(dev, PIIX4_SMBHSTCNT, PIIX4_CNT_KILL);
    poll_delay(dev);
    wr(dev, PIIX4_SMBHSTCNT, 0u);
    clear_status(dev);
    return (rd(dev, PIIX4_SMBHSTSTS) & PIIX4_STS_HOST_BUSY) ? SMB_ERR_BUSY : SMB_OK;
}

/* Bounded wait for an idle host; a host that stays busy is reset once. */
static int wait_idle(struct smb_dev *dev)
{
    for (unsigned i = 0; i <= dev->busy_retries; i++) {
        if ((rd(dev, PIIX4_SMBHSTSTS) & PIIX4_STS_HOST_BUSY) == 0u) {
            return SMB_OK;
        }
        poll_delay(dev);
    }
    return smb_bus_reset(dev);
}

static void load_write_data(const struct smb_dev *dev, const struct smb_req *r)
{
    switch (r->prot) {
    case PIIX4_PROT_BYTE_DATA:
        wr(dev, PIIX4_SMBHSTDAT0, r->d0);
        break;
    case PIIX4_PROT_WORD_DATA:
        wr(dev, PIIX4_SMBHSTDAT0, r->d0);
        wr(dev, PIIX4_SMBHSTDAT1, r->d1);
        break;
    case PIIX4_PROT_BLOCK:
        (void)rd(dev, PIIX4_SMBHSTCNT);   /* reading HSTCNT resets the block index */
        wr(dev, PIIX4_SMBHSTDAT0, (uint8_t)r->blk_len);
        for (unsigned i = 0; i < r->blk_len; i++) {
            wr(dev, PIIX4_SMBBLKDAT, r->blk[i]);
        }
        break;
    default:
        break;
    }
}

static int fetch_read_data(const struct smb_dev *dev, struct smb_req *r)
{
    if (r->prot == PIIX4_PROT_BLOCK) {
        unsigned n = rd(dev, PIIX4_SMBHSTDAT0);
        if (n == 0u || n > SMB_CFG_BLOCK_MAX) {
            return SMB_ERR_PROTO;
        }
        (void)rd(dev, PIIX4_SMBHSTCNT);
        for (unsigned i = 0; i < n; i++) {
            r->blk[i] = rd(dev, PIIX4_SMBBLKDAT);
        }
        r->blk_len = n;
    } else if (r->prot != PIIX4_PROT_QUICK) {
        r->d0 = rd(dev, PIIX4_SMBHSTDAT0);
        if (r->prot == PIIX4_PROT_WORD_DATA) {
            r->d1 = rd(dev, PIIX4_SMBHSTDAT1);
        }
    }
    return SMB_OK;
}

static int status_to_result(uint8_t sts)
{
    if (sts & PIIX4_STS_FAILED) {
        return SMB_ERR_FAILED;
    }
    if (sts & PIIX4_STS_BUS_ERR) {
        return SMB_ERR_BUS;
    }
    if (sts & PIIX4_STS_DEV_ERR) {
        return SMB_ERR_NACK;
    }
    return SMB_OK;
}

int smb_transact(struct smb_dev *dev, struct smb_req *r)
{
    int rc = wait_idle(dev);
    if (rc != SMB_OK) {
        return rc;
    }
    clear_status(dev);
    wr(dev, PIIX4_SMBHSTADD, (uint8_t)((r->addr << 1) | (r->read ? PIIX4_ADD_READ : 0u)));
    if (r->prot != PIIX4_PROT_QUICK) {
        wr(dev, PIIX4_SMBHSTCMD, r->cmd);
    }
    if (!r->read) {
        load_write_data(dev, r);
    }
    wr(dev, PIIX4_SMBHSTCNT, (uint8_t)((r->prot << PIIX4_CNT_PROT_SHIFT) | PIIX4_CNT_START));

    for (unsigned i = 0; i < dev->poll_max; i++) {
        poll_delay(dev);
        uint8_t sts = rd(dev, PIIX4_SMBHSTSTS);
        if ((sts & PIIX4_STS_HOST_BUSY) == 0u &&
            (sts & (PIIX4_STS_INTR | PIIX4_STS_ERR_MASK)) != 0u) {
            wr(dev, PIIX4_SMBHSTSTS, (uint8_t)(sts & PIIX4_STS_CLEAR_MASK));
            rc = status_to_result(sts);
            if (rc != SMB_OK) {
                return rc;
            }
            return r->read ? fetch_read_data(dev, r) : SMB_OK;
        }
    }
    (void)smb_bus_reset(dev);
    return SMB_ERR_TIMEOUT;
}

const char *smb_strerror(int status)
{
    switch (status) {
    case SMB_OK:          return "ok";
    case SMB_ERR_NACK:    return "no acknowledge (DEV_ERR)";
    case SMB_ERR_BUS:     return "bus collision (BUS_ERR)";
    case SMB_ERR_FAILED:  return "transaction killed (FAILED)";
    case SMB_ERR_TIMEOUT: return "no completion within poll budget";
    case SMB_ERR_BUSY:    return "host busy, reset failed";
    case SMB_ERR_ARG:     return "invalid argument";
    case SMB_ERR_NODEV:   return "no PIIX4 SMBus at base";
    case SMB_ERR_PROTO:   return "invalid block length from device";
    case SMB_ERR_UNSUPP:  return "transfer has no SMBus equivalent";
    default:              return "unknown status";
    }
}
