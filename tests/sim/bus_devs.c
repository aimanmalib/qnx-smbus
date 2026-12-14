/* SPDX-License-Identifier: Apache-2.0 */
#include "bus_devs.h"

#include <stdlib.h>
#include <string.h>

#define BMC_IPMI_VERSION 0x02u   /* IPMI 2.0: major in bits 3:0, minor in 7:4 */
#define BMC_SELF_TEST_OK 0x55u
#define DDC_PNP_ID       0x4d2du /* "SIM": S=19, I=9, M=13 in 5-bit letters */
#define DDC_PRODUCT      0x0b0au
#define DDC_PIXEL_CLOCK  7100u   /* in 10 kHz units, any non-zero value */

struct bmc_sim {
    unsigned long knob[BMC_SIM_BAD_COUNT + 1];
    uint8_t rsp[1u + SSIF_MSG_MAX];   /* count, then the message */
    unsigned rpos, rlen, requests, reqlen;
    int have_rsp;
    uint8_t req[SSIF_MSG_MAX];
    struct piix4_sim_dev dev;
};

static void bmc_answer(struct bmc_sim *b, const uint8_t *msg, unsigned n)
{
    unsigned netfn = msg[0] >> 2, cmd = msg[1], dlen = n - 2u, k = 4u;
    uint8_t *r = b->rsp;
    unsigned long *v = b->knob;
    r[1] = (uint8_t)((netfn | 1u) << 2 | (msg[0] & 3u));
    r[2] = (uint8_t)cmd;
    if (v[BMC_SIM_BUSY_CC] > 0u) {
        v[BMC_SIM_BUSY_CC]--;
        r[3] = IPMI_CC_NODE_BUSY;
    } else if (netfn == IPMI_NETFN_APP && cmd == IPMI_CMD_GET_DEVICE_ID) {
        if (v[BMC_SIM_STRICT_LEN] && dlen > 0u) {
            r[3] = IPMI_CC_REQ_LEN;
        } else {
            const uint8_t id[IPMI_DEVICE_ID_LEN] = {
                (uint8_t)v[BMC_SIM_DEVICE_ID], (uint8_t)v[BMC_SIM_DEVICE_REV],
                (uint8_t)(v[BMC_SIM_FW1] & 0x7fu), (uint8_t)v[BMC_SIM_FW2], BMC_IPMI_VERSION, 0x00u,
                (uint8_t)v[BMC_SIM_MFG_ID], (uint8_t)(v[BMC_SIM_MFG_ID] >> 8),
                (uint8_t)((v[BMC_SIM_MFG_ID] >> 16) & 0x0fu), (uint8_t)v[BMC_SIM_PRODUCT_ID],
                (uint8_t)(v[BMC_SIM_PRODUCT_ID] >> 8) };
            r[3] = IPMI_CC_OK;
            memcpy(r + 4, id, sizeof(id));
            k += sizeof(id);
        }
    } else if (netfn == IPMI_NETFN_APP && cmd == IPMI_CMD_GET_SELF_TEST) {
        r[3] = IPMI_CC_OK;
        r[k++] = BMC_SELF_TEST_OK;
        r[k++] = 0x00u;
    } else {
        r[3] = IPMI_CC_INVALID_CMD;
    }
    b->rlen = k;
    r[0] = (uint8_t)(v[BMC_SIM_BAD_COUNT] ? v[BMC_SIM_BAD_COUNT] : k - 1u);
    b->have_rsp = 1;
}

static int bmc_write(void *ctx, const uint8_t *buf, unsigned n)
{
    struct bmc_sim *b = ctx;
    if (n == 0u) {
        return 0;
    }
    if (buf[0] == SSIF_SMB_WRITE && n >= 2u) {
        unsigned count = buf[1];
        if (count < 2u || count > SSIF_MSG_MAX || n != 2u + count) {
            return 1;
        }
        b->requests++;
        b->reqlen = count;
        memcpy(b->req, buf + 2, count);
        bmc_answer(b, buf + 2, count);
    }
    b->rpos = 0u;   /* any command write restarts the response read */
    return 0;
}

static int bmc_read(void *ctx, uint8_t *val)
{
    struct bmc_sim *b = ctx;
    if (b->rpos == 0u && (!b->have_rsp || b->knob[BMC_SIM_BUSY_READS] > 0u)) {
        if (b->knob[BMC_SIM_BUSY_READS] > 0u) {
            b->knob[BMC_SIM_BUSY_READS]--;
        }
        return 1;
    }
    *val = b->rpos < b->rlen ? b->rsp[b->rpos] : 0xffu;
    b->rpos++;
    return 0;
}

struct bmc_sim *bmc_sim_new(void)
{
    struct bmc_sim *b = calloc(1, sizeof(*b));
    if (b != NULL) {
        b->dev.write = bmc_write;
        b->dev.read = bmc_read;
        b->dev.ctx = b;
    }
    return b;
}

void bmc_sim_free(struct bmc_sim *b) { free(b); }
int bmc_sim_attach(struct bmc_sim *b, struct piix4_sim *sim, unsigned addr)
{
    return piix4_sim_attach(sim, addr, &b->dev);
}
void bmc_sim_set(struct bmc_sim *b, int knob, unsigned long value)
{
    if (knob >= 0 && knob <= BMC_SIM_BAD_COUNT) {
        b->knob[knob] = value;
    }
}
unsigned bmc_sim_requests(const struct bmc_sim *b) { return b->requests; }
unsigned bmc_sim_last_request(const struct bmc_sim *b, uint8_t *buf, unsigned cap)
{
    unsigned n = b->reqlen < cap ? b->reqlen : cap;
    memcpy(buf, b->req, n);
    return n;
}

struct ddc_sim {
    uint8_t edid[EDID_BLOCK_SIZE];
    unsigned ptr;
    struct piix4_sim_dev dev;
};

static void ddc_checksum(struct ddc_sim *d)
{
    unsigned sum = 0u;
    for (unsigned i = 0; i + 1u < EDID_BLOCK_SIZE; i++) {
        sum += d->edid[i];
    }
    d->edid[EDID_BLOCK_SIZE - 1u] = (uint8_t)(0x100u - (sum & 0xffu));
}

static int ddc_write(void *ctx, const uint8_t *buf, unsigned n)
{
    struct ddc_sim *d = ctx;
    if (n > 0u) {
        d->ptr = buf[0] % EDID_BLOCK_SIZE;   /* read-only: only the offset is taken */
    }
    return 0;
}

static int ddc_read(void *ctx, uint8_t *val)
{
    struct ddc_sim *d = ctx;
    *val = d->edid[d->ptr];
    d->ptr = (d->ptr + 1u) % EDID_BLOCK_SIZE;
    return 0;
}

struct ddc_sim *ddc_sim_new(unsigned width, unsigned height)
{
    static const uint8_t header[8] = { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00 };
    struct ddc_sim *d = calloc(1, sizeof(*d));
    if (d == NULL) {
        return NULL;
    }
    uint8_t *e = d->edid;
    memcpy(e, header, sizeof(header));
    e[8] = DDC_PNP_ID >> 8;
    e[9] = DDC_PNP_ID & 0xffu;
    e[10] = DDC_PRODUCT & 0xffu;
    e[11] = DDC_PRODUCT >> 8;
    e[16] = 1u;    /* week */
    e[17] = 36u;   /* 1990 + 36 */
    e[18] = 1u;    /* EDID 1.3 */
    e[19] = 3u;
    e[54] = DDC_PIXEL_CLOCK & 0xffu;
    e[55] = DDC_PIXEL_CLOCK >> 8;
    e[56] = (uint8_t)(width & 0xffu);
    e[58] = (uint8_t)((width >> 8) << 4);
    e[59] = (uint8_t)(height & 0xffu);
    e[61] = (uint8_t)((height >> 8) << 4);
    ddc_checksum(d);
    d->dev.write = ddc_write;
    d->dev.read = ddc_read;
    d->dev.ctx = d;
    return d;
}

void ddc_sim_free(struct ddc_sim *d) { free(d); }
int ddc_sim_attach(struct ddc_sim *d, struct piix4_sim *sim, unsigned addr)
{
    return piix4_sim_attach(sim, addr, &d->dev);
}
void ddc_sim_poke(struct ddc_sim *d, unsigned off, uint8_t value) { d->edid[off % EDID_BLOCK_SIZE] = value; }

/* ssif_io over the driver's I2C mapping, as the tool does with devctl(). */
struct sim_io {
    struct ssif_io io;
    struct smb_dev *dev;
    unsigned delays;
};

static int io_class(int rc)
{
    if (rc == SMB_OK) {
        return SSIF_IO_OK;
    }
    return smb_i2c_class(rc) == SMB_I2C_NACK ? SSIF_IO_NACK : SSIF_IO_FAIL;
}

static int io_block_write(void *ctx, unsigned addr, const uint8_t *buf, unsigned len)
{
    return io_class(smb_i2c_send(((struct sim_io *)ctx)->dev, addr, buf, len, 1));
}

static int io_read_byte_data(void *ctx, unsigned addr, uint8_t cmd, uint8_t *val)
{
    return io_class(smb_i2c_xfer(((struct sim_io *)ctx)->dev, addr, &cmd, 1u, val, 1u));
}

static int io_read_byte(void *ctx, unsigned addr, uint8_t *val)
{
    return io_class(smb_i2c_recv(((struct sim_io *)ctx)->dev, addr, val, 1u, 1));
}

static void io_delay(void *ctx, unsigned usec)
{
    (void)usec;
    ((struct sim_io *)ctx)->delays++;
}

struct ssif_io *ssif_sim_io_new(struct smb_dev *dev)
{
    struct sim_io *s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->dev = dev;
    s->io.block_write = io_block_write;
    s->io.read_byte_data = io_read_byte_data;
    s->io.read_byte = io_read_byte;
    s->io.delay_us = io_delay;
    s->io.ctx = s;
    return &s->io;
}

void ssif_sim_io_free(struct ssif_io *io) { free(io); }
unsigned ssif_sim_io_delays(const struct ssif_io *io) { return ((const struct sim_io *)io->ctx)->delays; }
