/* SPDX-License-Identifier: Apache-2.0 */
#include "smbt_ipmi.h"

#include <devctl.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

#include "smbt_fmt.h"
#include "smbt_io.h"
#include "ssif.h"

struct block_msg {
    i2c_send_t hdr;
    uint8_t data[SSIF_REQ_MAX];
};
struct sendrecv_msg {
    i2c_sendrecv_t hdr;
    uint8_t data[1];
};

static int io_status(int rc)
{
    if (rc == EOK) {
        return SSIF_IO_OK;
    }
    return smbt_status_is_nack() ? SSIF_IO_NACK : SSIF_IO_FAIL;
}

/* One I2C send with stop; the driver turns 4..33 bytes into a block write. */
static int io_block_write(void *ctx, unsigned addr, const uint8_t *buf, unsigned len)
{
    struct block_msg m;
    (void)ctx;
    if (len > sizeof(m.data)) {
        return SSIF_IO_FAIL;
    }
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.len = len;
    m.hdr.stop = 1;
    memcpy(m.data, buf, len);
    return io_status(devctl(smbt_fd, DCMD_I2C_SEND, &m, sizeof(m.hdr) + len, NULL));
}

/* read-byte-data without the error report of smbt_read_byte_data(): a NACK
 * here only means the BMC has no response ready yet. */
static int io_read_byte_data(void *ctx, unsigned addr, uint8_t cmd, uint8_t *val)
{
    struct sendrecv_msg m;
    (void)ctx;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.send_len = 1;
    m.hdr.recv_len = 1;
    m.hdr.stop = 1;
    m.data[0] = cmd;
    int rc = devctl(smbt_fd, DCMD_I2C_SENDRECV, &m, sizeof(m), NULL);
    if (rc == EOK) {
        *val = m.data[0];
    }
    return io_status(rc);
}

static int io_read_byte(void *ctx, unsigned addr, uint8_t *val)
{
    (void)ctx;
    return io_status(smbt_read_byte(addr, val));
}

static void io_delay(void *ctx, unsigned usec)
{
    (void)ctx;
    usleep(usec);
}

static const struct ssif_io g_io = { io_block_write, io_read_byte_data, io_read_byte, io_delay, NULL };

static int bad_addr(const char *s, unsigned *addr)
{
    if (smbt_parse_addr(s, addr) != 0) {
        fprintf(stderr, "smbus-tool: bad address '%s'\n", s);
        return 1;
    }
    return 0;
}

/* Send one request and print the response line; 0, or SMBT_EXIT_XFER. */
static int request(unsigned addr, unsigned netfn, unsigned cmd, const uint8_t *data, unsigned n,
                   struct ssif_response *rsp)
{
    char line[IPMI_TEXT_MAX + 3u * SSIF_MSG_MAX];
    unsigned tries = 0u;
    printf("ipmi 0x%02x: request netfn 0x%02x cmd 0x%02x over SSIF (block write 0x%02x, response 0x%02x)\n",
           addr, netfn, cmd, SSIF_SMB_WRITE, SSIF_SMB_READ);
    fflush(stdout);   /* keep the order of stdout and stderr in captured output */
    int rc = ssif_transact(&g_io, addr, netfn, cmd, data, n, SSIF_CFG_RETRIES, rsp, &tries);
    if (rc != SSIF_OK) {
        fprintf(stderr, "smbus-tool: ipmi 0x%02x: %s; %u attempt(s)\n", addr, ssif_strerror(rc), tries);
        return SMBT_EXIT_XFER;
    }
    if (ssif_format_response(line, sizeof(line), rsp) >= 0) {
        printf("ipmi 0x%02x: response %s\n", addr, line);
    }
    return 0;
}

int smbt_cmd_ipmi_id(int argc, char *argv[])
{
    unsigned addr = SSIF_DEFAULT_ADDR;
    struct ssif_response rsp;
    struct ipmi_device_id id;
    char line[IPMI_TEXT_MAX];
    if (argc > 1 || (argc == 1 && bad_addr(argv[0], &addr))) {
        return SMBT_EXIT_USAGE;
    }
    if (request(addr, IPMI_NETFN_APP, IPMI_CMD_GET_DEVICE_ID, NULL, 0u, &rsp) != 0) {
        return SMBT_EXIT_XFER;
    }
    if (rsp.cc != IPMI_CC_OK) {
        fprintf(stderr, "smbus-tool: ipmi 0x%02x: Get Device ID completion code 0x%02x (%s)\n", addr, rsp.cc,
                ipmi_cc_name(rsp.cc));
        return SMBT_EXIT_XFER;
    }
    int rc = ipmi_decode_device_id(&rsp, &id);
    if (rc != SSIF_OK || ipmi_format_device_id(line, sizeof(line), &id) < 0) {
        fprintf(stderr, "smbus-tool: ipmi 0x%02x: %s\n", addr, ssif_strerror(rc));
        return SMBT_EXIT_XFER;
    }
    printf("ipmi 0x%02x: Get Device ID: %s\n", addr, line);
    return 0;
}

int smbt_cmd_ipmi(int argc, char *argv[])
{
    unsigned addr, netfn, cmd;
    uint8_t data[SSIF_MSG_MAX];
    struct ssif_response rsp;
    if (argc < 3 || bad_addr(argv[0], &addr) || smbt_parse_uint(argv[1], IPMI_NETFN_MAX, &netfn) != 0 ||
        smbt_parse_uint(argv[2], 0xffu, &cmd) != 0) {
        fprintf(stderr, "usage: smbus-tool ipmi <addr> <netfn 0-0x3f> <cmd> [byte...]\n");
        return SMBT_EXIT_USAGE;
    }
    int n = smbt_parse_bytes(argc - 3, argv + 3, data, SSIF_MSG_MAX - 2u);
    if (n < 0) {
        fprintf(stderr, "smbus-tool: bad data byte, or more than %u\n", SSIF_MSG_MAX - 2u);
        return SMBT_EXIT_USAGE;
    }
    if (request(addr, netfn, cmd, data, (unsigned)n, &rsp) != 0) {
        return SMBT_EXIT_XFER;
    }
    return rsp.cc == IPMI_CC_OK ? 0 : SMBT_EXIT_XFER;
}

int smbt_cmd_edid(int argc, char *argv[])
{
    unsigned addr;
    uint8_t blk[EDID_BLOCK_SIZE];
    struct edid_info info;
    char line[EDID_TEXT_MAX], hdr[8u * 5u + 1u];
    if (argc != 1 || bad_addr(argv[0], &addr)) {
        return SMBT_EXIT_USAGE;
    }
    if (smbt_read_range(addr, 0u, EDID_BLOCK_SIZE, blk) != 0) {
        return SMBT_EXIT_XFER;
    }
    if (smbt_format_bytes(hdr, sizeof(hdr), blk, 8u) >= 0) {
        printf("edid 0x%02x: header %s\n", addr, hdr);
    }
    int rc = edid_decode(blk, EDID_BLOCK_SIZE, &info);
    if (rc != SSIF_OK || edid_format(line, sizeof(line), &info) < 0) {
        fprintf(stderr, "smbus-tool: edid 0x%02x: %s\n", addr, ssif_strerror(rc));
        return SMBT_EXIT_XFER;
    }
    printf("edid 0x%02x: %s\n", addr, line);
    return info.checksum_ok ? 0 : SMBT_EXIT_XFER;
}
