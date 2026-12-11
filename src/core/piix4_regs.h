/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Intel 82371AB (PIIX4) SMBus host controller register map.
 * Source: Intel 82371AB PCI-TO-ISA / IDE XCELERATOR (PIIX4) datasheet,
 * section "SMBus Controller Registers" (function 3, I/O space at SMBBA).
 */
#ifndef QNX_SMBUS_PIIX4_REGS_H
#define QNX_SMBUS_PIIX4_REGS_H

/* PCI configuration space of function 3 (power management / SMBus). */
#define PIIX4_CFG_SMBBA        0x90u   /* SMBus base address (bits 15:4), bit 0 = I/O space */
#define PIIX4_CFG_SMBBA_MASK   0xfff0u
#define PIIX4_CFG_SMBHSTCFG    0xd2u   /* host configuration */
#define PIIX4_SMBHSTCFG_EN     0x01u   /* SMB_HST_EN: host interface enable */

/* I/O register offsets from SMBBA. The block occupies 16 ports. */
#define PIIX4_IO_SIZE          16u
#define PIIX4_SMBHSTSTS        0x00u   /* host status */
#define PIIX4_SMBSLVSTS        0x01u   /* slave status */
#define PIIX4_SMBHSTCNT        0x02u   /* host control */
#define PIIX4_SMBHSTCMD        0x03u   /* host command (SMBus command code) */
#define PIIX4_SMBHSTADD        0x04u   /* host address: 7-bit address << 1 | R/W */
#define PIIX4_SMBHSTDAT0       0x05u   /* host data 0 (also block byte count) */
#define PIIX4_SMBHSTDAT1       0x06u   /* host data 1 */
#define PIIX4_SMBBLKDAT        0x07u   /* block data (32-byte FIFO, index reset by reading HSTCNT) */
#define PIIX4_SMBSLVCNT        0x08u
#define PIIX4_SMBSHDWCMD       0x09u
#define PIIX4_SMBSLVEVT        0x0au
#define PIIX4_SMBSLVDAT        0x0cu

/* SMBHSTSTS bits (write 1 to clear, except HOST_BUSY). */
#define PIIX4_STS_HOST_BUSY    0x01u
#define PIIX4_STS_INTR         0x02u   /* transaction completed */
#define PIIX4_STS_DEV_ERR      0x04u   /* no acknowledge / illegal command */
#define PIIX4_STS_BUS_ERR      0x08u   /* bus collision */
#define PIIX4_STS_FAILED       0x10u   /* killed by KILL */
#define PIIX4_STS_ERR_MASK     (PIIX4_STS_DEV_ERR | PIIX4_STS_BUS_ERR | PIIX4_STS_FAILED)
#define PIIX4_STS_CLEAR_MASK   (PIIX4_STS_INTR | PIIX4_STS_ERR_MASK)

/* SMBHSTCNT bits. */
#define PIIX4_CNT_INTEREN      0x01u
#define PIIX4_CNT_KILL         0x02u
#define PIIX4_CNT_PROT_SHIFT   2u
#define PIIX4_CNT_PROT_MASK    (0x07u << PIIX4_CNT_PROT_SHIFT)
#define PIIX4_CNT_START        0x40u

/* SMBus protocol encodings for SMBHSTCNT bits 4:2. */
#define PIIX4_PROT_QUICK       0x0u
#define PIIX4_PROT_BYTE        0x1u
#define PIIX4_PROT_BYTE_DATA   0x2u
#define PIIX4_PROT_WORD_DATA   0x3u
#define PIIX4_PROT_BLOCK       0x5u

/* SMBHSTADD read/write bit. */
#define PIIX4_ADD_READ         0x01u

#endif
