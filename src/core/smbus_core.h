/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Portable PIIX4 SMBus protocol core. No QNX headers: the QNX glue in
 * src/qnx/ supplies port I/O through struct smb_hw, and the host tests
 * supply a register simulator through the same interface.
 */
#ifndef QNX_SMBUS_CORE_H
#define QNX_SMBUS_CORE_H

#include <stdint.h>

struct smb_hw {
    uint8_t (*in8)(void *ctx, unsigned port);
    void (*out8)(void *ctx, unsigned port, uint8_t value);
    void (*delay_us)(void *ctx, unsigned usec);
    void *ctx;
};

/* Result codes. Negative values are errors. */
enum smb_status {
    SMB_OK          =  0,
    SMB_ERR_NACK    = -1,   /* DEV_ERR: no device acknowledged */
    SMB_ERR_BUS     = -2,   /* BUS_ERR: collision / arbitration lost */
    SMB_ERR_FAILED  = -3,   /* FAILED: transaction killed */
    SMB_ERR_TIMEOUT = -4,   /* no completion within the poll budget */
    SMB_ERR_BUSY    = -5,   /* host stayed busy and could not be reset */
    SMB_ERR_ARG     = -6,   /* invalid argument */
    SMB_ERR_NODEV   = -7    /* no PIIX4 SMBus at the given base */
};

/* Controller handle. */
struct smb_dev {
    const struct smb_hw *hw;
    unsigned base;          /* I/O base (SMBBA) */
};

/* Bind a handle to a port base; SMB_ERR_ARG on null hardware or zero base. */
int smb_bind(struct smb_dev *dev, const struct smb_hw *hw, unsigned base);

/* Sanity check of the register block: rejects a floating bus (all 0xFF)
 * so the driver never starts on a wrong or unmapped base address. */
int smb_probe(const struct smb_dev *dev);

/* Human-readable name of a result code. */
const char *smb_strerror(int status);

#endif
