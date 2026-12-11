/* SPDX-License-Identifier: Apache-2.0 */
/*
 * devctl() helpers of smbus-tool: one SMBus transaction per call, through
 * the public <hw/i2c.h> interface of any QNX I2C DDK master driver.
 */
#ifndef QNX_SMBUS_SMBT_IO_H
#define QNX_SMBUS_SMBT_IO_H

#include <stdint.h>

#define SMBT_EXIT_XFER  1
#define SMBT_EXIT_USAGE 2

/* Open /dev/i2cN; every helper below uses it. */
extern int smbt_fd;

/* After a failed devctl: print what failed and the I2C status the driver
 * recorded (NACK, collision, ...). Returns rc. */
int smbt_report(const char *what, unsigned addr, int rc);
int smbt_status_is_nack(void);
/* SMBus read-byte (receive only); silent, the caller classifies errors. */
int smbt_read_byte(unsigned addr, uint8_t *val);
/* read-byte-data / write-byte-data; errors are reported. EOK or errno. */
int smbt_read_byte_data(unsigned addr, unsigned off, uint8_t *val);
int smbt_write_byte_data(unsigned addr, unsigned off, uint8_t val);
/* n consecutive offsets; 0 or SMBT_EXIT_XFER. */
int smbt_read_range(unsigned addr, unsigned off, unsigned n, uint8_t *buf);
int smbt_write_range(unsigned addr, unsigned off, const uint8_t *buf, unsigned n);

#endif
