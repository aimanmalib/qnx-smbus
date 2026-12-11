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

#endif
