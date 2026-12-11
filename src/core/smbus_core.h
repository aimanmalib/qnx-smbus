/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Portable PIIX4 SMBus protocol core. No QNX headers: the QNX glue in
 * src/qnx/ supplies port I/O through struct smb_hw, and the host tests
 * supply a register simulator through the same interface.
 */
#ifndef QNX_SMBUS_CORE_H
#define QNX_SMBUS_CORE_H

#include <stddef.h>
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
    SMB_ERR_NODEV   = -7,   /* no PIIX4 SMBus at the given base */
    SMB_ERR_PROTO   = -8,   /* device returned an invalid block length */
    SMB_ERR_UNSUPP  = -9    /* I2C transfer shape has no SMBus equivalent */
};
#define SMB_STATUS_MIN SMB_ERR_UNSUPP

/* Controller handle. Fill with smb_bind(); the polling budget fields may be
 * overridden afterwards (driver command-line options). */
struct smb_dev {
    const struct smb_hw *hw;
    unsigned base;          /* I/O base (SMBBA) */
    unsigned poll_max;      /* status reads per transaction */
    unsigned poll_delay_us; /* delay between status reads */
    unsigned busy_retries;  /* status reads while waiting for an idle host */
    int pending_cmd;        /* I2C mapping: command byte awaiting a read, or -1 */
    unsigned pending_addr;  /* address the pending command belongs to */
};

/* Size of struct smb_dev, so bindings can check their layout. */
size_t smb_dev_sizeof(void);

/* Bind a handle to a port base; SMB_ERR_ARG on null hardware or zero base. */
int smb_bind(struct smb_dev *dev, const struct smb_hw *hw, unsigned base);

/* Sanity check of the register block: rejects a floating bus (all 0xFF)
 * so the driver never starts on a wrong or unmapped base address. */
int smb_probe(const struct smb_dev *dev);

/* Abort any transaction (KILL), clear status. SMB_ERR_BUSY if the host
 * still reports busy afterwards. */
int smb_bus_reset(struct smb_dev *dev);

/* Human-readable name of a result code. */
const char *smb_strerror(int status);

/* SMBus transactions. addr is a 7-bit address (0x00-0x7f). */
int smb_quick(struct smb_dev *dev, unsigned addr, int read);
int smb_read_byte(struct smb_dev *dev, unsigned addr, uint8_t *val);
int smb_write_byte(struct smb_dev *dev, unsigned addr, uint8_t val);
int smb_read_byte_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t *val);
int smb_write_byte_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t val);
int smb_read_word_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint16_t *val);
int smb_write_word_data(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint16_t val);
/* Block transfers: 1..SMB_CFG_BLOCK_MAX data bytes. smb_block_read needs a
 * buffer of SMB_CFG_BLOCK_MAX bytes and stores the count in *len. */
int smb_block_read(struct smb_dev *dev, unsigned addr, uint8_t cmd, uint8_t *buf, unsigned *len);
int smb_block_write(struct smb_dev *dev, unsigned addr, uint8_t cmd, const uint8_t *buf, unsigned len);

/* I2C-style transfers mapped onto SMBus transactions (docs/decisions/0002).
 * A one-byte send without stop stores a command byte for the next receive
 * from the same address (the DDK's send + receive pair). */
int smb_i2c_send(struct smb_dev *dev, unsigned addr, const uint8_t *buf, unsigned len, int stop);
int smb_i2c_recv(struct smb_dev *dev, unsigned addr, uint8_t *buf, unsigned len, int stop);
/* Combined write-then-read (the DDK's xfer / DCMD_I2C_SENDRECV): the
 * controller cannot hold the bus between messages, so the pair becomes one
 * SMBus transaction (e.g. command byte + read = read-byte-data). */
int smb_i2c_xfer(struct smb_dev *dev, unsigned addr, const uint8_t *sbuf, unsigned slen,
                 uint8_t *rbuf, unsigned rlen);

/* Outcome classes; the QNX glue maps them onto I2C_STATUS_* values. */
enum smb_i2c_class {
    SMB_I2C_DONE  = 0,
    SMB_I2C_NACK  = 1,
    SMB_I2C_ARBL  = 2,
    SMB_I2C_ERROR = 3
};
int smb_i2c_class(int status);

#endif
