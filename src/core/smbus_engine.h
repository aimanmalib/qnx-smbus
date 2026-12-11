/* SPDX-License-Identifier: Apache-2.0 */
/* Internal: one PIIX4 host transaction. Used by smbus_xfer.c. */
#ifndef QNX_SMBUS_ENGINE_H
#define QNX_SMBUS_ENGINE_H

#include "smbus_core.h"

struct smb_req {
    unsigned prot;      /* PIIX4_PROT_* */
    unsigned addr;      /* 7-bit address */
    int read;           /* 1 = read transaction */
    uint8_t cmd;        /* SMBHSTCMD (data byte for a send-byte write) */
    uint8_t d0, d1;     /* data in (write) / out (read) */
    uint8_t *blk;       /* block data, SMB_CFG_BLOCK_MAX bytes */
    unsigned blk_len;   /* block length in (write) / out (read) */
};

int smb_transact(struct smb_dev *dev, struct smb_req *req);

#endif
