/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Tunable values for qnx-smbus, in one place. Values a user may want to
 * change at run time are also exposed as driver / tool command-line options;
 * these are the defaults.
 */
#ifndef QNX_SMBUS_CONFIG_H
#define QNX_SMBUS_CONFIG_H

/* PCI identity of the PIIX4 power-management / SMBus function. */
#define SMB_CFG_PCI_VENDOR        0x8086u
#define SMB_CFG_PCI_DEVICE        0x7113u

/* Accepted SMBus I/O base range: SMBBA bits 15:4, so 16-byte aligned. */
#define SMB_CFG_PORT_MIN          0x10u
#define SMB_CFG_PORT_MAX          0xfff0u
#define SMB_CFG_PORT_ALIGN        0x10u
/* Number of I/O ports the controller decodes (and the driver maps). */
#define SMB_CFG_PORT_SPAN         16u

/* Upper bounds accepted for the polling options (-n/-r, -d). */
#define SMB_CFG_POLL_MAX_LIMIT    1000000u
#define SMB_CFG_POLL_DELAY_LIMIT  10000u

/* Nominal SMBus clock (SMBus specification, standard mode); the PIIX4
 * clock is fixed by hardware, so this is reported, never measured. */
#define SMB_CFG_BUS_SPEED_HZ      100000u

/* Buffer size for option / start-up error messages. */
#define SMB_CFG_ERRMSG_LEN        160u

/* -U <uid>:<gid>: largest id accepted, and the longest uid text. */
#define SMB_CFG_ID_MAX            0x7fffffffu
#define SMB_CFG_IDS_LEN           16u

/* Default resource manager unit: /dev/i2c<unit>. */
#define SMB_CFG_DEFAULT_UNIT      0u

/* Completion polling: at most this many status reads per transaction,
 * with SMB_CFG_POLL_DELAY_US between them. A bounded retry count, not a
 * wall-clock deadline, so behaviour is identical on host and target. */
#define SMB_CFG_POLL_MAX          10000u
#define SMB_CFG_POLL_DELAY_US     10u

/* Times to wait for a busy bus before resetting it at start-up. */
#define SMB_CFG_BUSY_RETRIES      100u

/* SMBus block transfers carry at most this many data bytes. */
#define SMB_CFG_BLOCK_MAX         32u

/* Address range probed by "smbus-tool scan" (7-bit, i2cdetect default). */
#define SMB_CFG_SCAN_FIRST        0x03u
#define SMB_CFG_SCAN_LAST         0x77u

/* smbus-tool defaults. */
#define SMB_CFG_TOOL_DEVICE       "/dev/i2c0"
/* Bytes addressable with an 8-bit offset (24C02-class EEPROM, SPD). */
#define SMB_CFG_EEPROM_SIZE       256u
/* Bytes per hex-dump line. */
#define SMB_CFG_DUMP_WIDTH        16u
/* A real EEPROM NACKs while it programs a byte: retry a write this many
 * times, pausing SMB_CFG_TOOL_RETRY_DELAY_US between attempts. */
#define SMB_CFG_TOOL_WRITE_RETRIES   50u
#define SMB_CFG_TOOL_RETRY_DELAY_US  1000u
/* Largest repeat count "smbus-tool loop" accepts (0 = until an error). */
#define SMB_CFG_TOOL_LOOP_MAX        1000000u

#endif
