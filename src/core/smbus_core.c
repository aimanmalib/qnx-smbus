/* SPDX-License-Identifier: Apache-2.0 */
#include "smbus_core.h"

#include <stddef.h>

#include "piix4_regs.h"

int smb_bind(struct smb_dev *dev, const struct smb_hw *hw, unsigned base)
{
    if (dev == NULL || hw == NULL || hw->in8 == NULL || hw->out8 == NULL ||
        hw->delay_us == NULL || base == 0u) {
        return SMB_ERR_ARG;
    }
    dev->hw = hw;
    dev->base = base;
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
    default:              return "unknown status";
    }
}
