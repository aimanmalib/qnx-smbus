/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Messages for devices other than the SPD EEPROMs, used by smbus-tool:
 *  - IPMI over SSIF (IPMI 2.0 chapter 12, "SMBus System Interface"): a BMC
 *    takes a request as an SMBus block write to command 0x02 and returns the
 *    response on command 0x03. Get Device ID is IPMI 2.0 section 20.1.
 *  - EDID 1.3 (VESA): the 128-byte block of a DDC display.
 * No I/O and no QNX headers: the tool supplies the four bus operations in
 * struct ssif_io (devctl on the target, the simulator in the host tests),
 * and they map onto the driver's existing I2C-to-SMBus rules
 * (docs/decisions/0002, docs/decisions/0009).
 */
#ifndef QNX_SMBUS_SSIF_H
#define QNX_SMBUS_SSIF_H

#include <stddef.h>
#include <stdint.h>

#define SSIF_SMB_WRITE        0x02u   /* SMBus command: single-part write */
#define SSIF_SMB_READ         0x03u   /* SMBus command: single-part read */
#define SSIF_DEFAULT_ADDR     0x10u   /* SSIF slave address (IPMI 2.0 ch. 12) */
#define SSIF_MSG_MIN          3u      /* response: netfn/lun, cmd, completion code */
#define SSIF_MSG_MAX          32u     /* one SMBus block */
/* The driver turns a send of 4..33 bytes (command + 3..32) into an SMBus
 * block write; shorter requests are padded with SSIF_PAD_BYTE. */
#define SSIF_REQ_DATA_MIN     3u
#define SSIF_PAD_BYTE         0x00u
#define SSIF_REQ_MAX          (1u + SSIF_MSG_MAX)
/* Bounded retries while the BMC is busy (NACK or completion code 0xC0). */
#define SSIF_CFG_RETRIES      10u
#define SSIF_CFG_RETRY_DELAY_US 10000u

#define IPMI_NETFN_APP         0x06u
#define IPMI_NETFN_MAX         0x3fu
#define IPMI_CMD_GET_DEVICE_ID 0x01u
#define IPMI_CMD_GET_SELF_TEST 0x04u
#define IPMI_CC_OK             0x00u
#define IPMI_CC_NODE_BUSY      0xc0u
#define IPMI_CC_INVALID_CMD    0xc1u
#define IPMI_CC_REQ_LEN        0xc7u
#define IPMI_DEVICE_ID_LEN     11u    /* required response data bytes */

#define EDID_BLOCK_SIZE        128u
#define EDID_TEXT_MAX          160u
#define IPMI_TEXT_MAX          160u

enum ssif_status {
    SSIF_OK           =  0,
    SSIF_ERR_ARG      = -1,   /* bad argument or buffer too small */
    SSIF_ERR_SHORT    = -2,   /* response shorter than netfn, cmd, cc */
    SSIF_ERR_LEN      = -3,   /* byte count outside 3..32 or not matching */
    SSIF_ERR_MISMATCH = -4,   /* response is not for the request sent */
    SSIF_ERR_IO       = -5,   /* bus operation failed (not a NACK) */
    SSIF_ERR_BUSY     = -6,   /* still busy after the retries */
    SSIF_ERR_HEADER   = -7,   /* EDID header is not 00 FF FF FF FF FF FF 00 */
    SSIF_ERR_DATA     = -8    /* completion code not 0 or response too short to decode */
};

/* Return values of the ssif_io operations. */
#define SSIF_IO_OK   0
#define SSIF_IO_NACK 1        /* no acknowledge: the BMC is not ready */
#define SSIF_IO_FAIL 2        /* any other error */

struct ssif_io {
    /* I2C send of buf[0..len) with stop: buf[0] is the SMBus command. */
    int (*block_write)(void *ctx, unsigned addr, const uint8_t *buf, unsigned len);
    int (*read_byte_data)(void *ctx, unsigned addr, uint8_t cmd, uint8_t *val);
    int (*read_byte)(void *ctx, unsigned addr, uint8_t *val);
    void (*delay_us)(void *ctx, unsigned usec);   /* may be NULL */
    void *ctx;
};

struct ssif_response {
    unsigned netfn, lun, cmd, cc;
    unsigned len;                         /* data bytes after cc */
    uint8_t data[SSIF_MSG_MAX];
};

struct ipmi_device_id {
    unsigned device_id, device_rev, provides_sdr;
    unsigned fw_major, fw_minor;          /* fw_minor is BCD, printed as hex */
    unsigned ipmi_major, ipmi_minor, dev_support;
    unsigned long mfg_id;                 /* 20-bit IANA enterprise number */
    unsigned product_id;
};

struct edid_info {
    char mfg[4];                          /* three letters from the PNP ID */
    unsigned product, version, revision, week, year;
    unsigned long serial;
    unsigned width, height;               /* preferred mode; 0 if none */
    int checksum_ok;
};

const char *ssif_strerror(int status);

/* I2C send buffer for a request: SSIF_SMB_WRITE, netfn << 2 | lun, cmd,
 * data, then padding up to SSIF_REQ_DATA_MIN message bytes. Returns the
 * length, or SSIF_ERR_ARG. */
int ssif_build_request(unsigned netfn, unsigned lun, unsigned cmd, const uint8_t *data, unsigned n,
                       uint8_t *out, unsigned cap);

/* Parse a response message (the bytes after the count byte). count is the
 * byte count the BMC announced, n the bytes actually received. */
int ssif_parse_response(const uint8_t *msg, unsigned n, unsigned count, struct ssif_response *out);

/* Full request / response exchange; *attempts (may be NULL) counts tries. */
int ssif_transact(const struct ssif_io *io, unsigned addr, unsigned netfn, unsigned cmd,
                  const uint8_t *data, unsigned n, unsigned retries, struct ssif_response *rsp,
                  unsigned *attempts);

int ipmi_decode_device_id(const struct ssif_response *rsp, struct ipmi_device_id *out);
int ipmi_format_device_id(char *buf, size_t cap, const struct ipmi_device_id *id);
/* "netfn 0x07 cmd 0x01 cc 0x00 (ok): 20 01 ..." */
int ssif_format_response(char *buf, size_t cap, const struct ssif_response *rsp);
const char *ipmi_cc_name(unsigned cc);

int edid_decode(const uint8_t *blk, unsigned n, struct edid_info *out);
int edid_format(char *buf, size_t cap, const struct edid_info *info);

#endif
