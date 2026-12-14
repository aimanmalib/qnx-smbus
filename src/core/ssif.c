/* SPDX-License-Identifier: Apache-2.0 */
/*
 * IPMI-over-SSIF messages and EDID decoding for smbus-tool. Written from
 * the IPMI 2.0 specification (chapter 12 SSIF, section 20.1 Get Device ID)
 * and VESA EDID 1.3. See ssif.h and docs/decisions/0009.
 */
#include "ssif.h"

#include <stdio.h>
#include <string.h>

static const uint8_t edid_header[8] = { 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00 };

const char *ssif_strerror(int status)
{
    switch (status) {
    case SSIF_OK:           return "ok";
    case SSIF_ERR_ARG:      return "invalid argument";
    case SSIF_ERR_SHORT:    return "response shorter than netfn, cmd and completion code";
    case SSIF_ERR_LEN:      return "response byte count invalid";
    case SSIF_ERR_MISMATCH: return "response does not match the request";
    case SSIF_ERR_IO:       return "bus transfer failed";
    case SSIF_ERR_BUSY:     return "no answer (NACK) or still busy";
    case SSIF_ERR_HEADER:   return "no EDID header";
    case SSIF_ERR_DATA:     return "response cannot be decoded";
    default:                return "unknown error";
    }
}

const char *ipmi_cc_name(unsigned cc)
{
    switch (cc) {
    case IPMI_CC_OK:          return "ok";
    case IPMI_CC_NODE_BUSY:   return "node busy";
    case IPMI_CC_INVALID_CMD: return "invalid command";
    case 0xc3u:               return "timeout";
    case IPMI_CC_REQ_LEN:     return "request data length invalid";
    case 0xc9u:               return "parameter out of range";
    case 0xccu:               return "invalid data field";
    case 0xd5u:               return "not supported in present state";
    case 0xffu:               return "unspecified error";
    default:                  return "other";
    }
}

int ssif_build_request(unsigned netfn, unsigned lun, unsigned cmd, const uint8_t *data, unsigned n,
                       uint8_t *out, unsigned cap)
{
    unsigned msg = 2u + n;   /* netfn/lun, cmd, data */
    if (msg < SSIF_REQ_DATA_MIN) {
        msg = SSIF_REQ_DATA_MIN;
    }
    if (netfn > IPMI_NETFN_MAX || lun > 3u || cmd > 0xffu || (n > 0u && data == NULL) ||
        out == NULL || msg > SSIF_MSG_MAX || cap < 1u + msg) {
        return SSIF_ERR_ARG;
    }
    out[0] = SSIF_SMB_WRITE;
    out[1] = (uint8_t)(netfn << 2 | lun);
    out[2] = (uint8_t)cmd;
    if (n > 0u) {
        memcpy(out + 3, data, n);
    }
    for (unsigned i = 2u + n; i < msg; i++) {
        out[1u + i] = SSIF_PAD_BYTE;
    }
    return (int)(1u + msg);
}

int ssif_parse_response(const uint8_t *msg, unsigned n, unsigned count, struct ssif_response *out)
{
    if (msg == NULL || out == NULL) {
        return SSIF_ERR_ARG;
    }
    if (count < SSIF_MSG_MIN || count > SSIF_MSG_MAX || n != count) {
        return n < SSIF_MSG_MIN && n == count ? SSIF_ERR_SHORT : SSIF_ERR_LEN;
    }
    memset(out, 0, sizeof(*out));
    out->netfn = msg[0] >> 2;
    out->lun = msg[0] & 3u;
    out->cmd = msg[1];
    out->cc = msg[2];
    out->len = n - SSIF_MSG_MIN;
    memcpy(out->data, msg + SSIF_MSG_MIN, out->len);
    return SSIF_OK;
}

static int read_response(const struct ssif_io *io, unsigned addr, struct ssif_response *rsp)
{
    uint8_t count = 0u, msg[SSIF_MSG_MAX];
    int rc = io->read_byte_data(io->ctx, addr, SSIF_SMB_READ, &count);
    if (rc != SSIF_IO_OK) {
        return rc == SSIF_IO_NACK ? SSIF_ERR_BUSY : SSIF_ERR_IO;
    }
    if (count < SSIF_MSG_MIN || count > SSIF_MSG_MAX) {
        return SSIF_ERR_LEN;
    }
    for (unsigned i = 0; i < count; i++) {
        if (io->read_byte(io->ctx, addr, &msg[i]) != SSIF_IO_OK) {
            return SSIF_ERR_IO;
        }
    }
    return ssif_parse_response(msg, count, count, rsp);
}

int ssif_transact(const struct ssif_io *io, unsigned addr, unsigned netfn, unsigned cmd,
                  const uint8_t *data, unsigned n, unsigned retries, struct ssif_response *rsp,
                  unsigned *attempts)
{
    uint8_t req[SSIF_REQ_MAX];
    int len = ssif_build_request(netfn, 0u, cmd, data, n, req, sizeof(req));
    if (io == NULL || io->block_write == NULL || io->read_byte_data == NULL ||
        io->read_byte == NULL || rsp == NULL || addr > 0x7fu || len < 0) {
        return SSIF_ERR_ARG;
    }
    int rc = SSIF_ERR_BUSY;
    unsigned tries = 0u;
    int sent = 0;
    while (tries <= retries) {
        if (tries > 0u && io->delay_us != NULL) {
            io->delay_us(io->ctx, SSIF_CFG_RETRY_DELAY_US);
        }
        tries++;
        if (!sent) {
            int w = io->block_write(io->ctx, addr, req, (unsigned)len);
            if (w == SSIF_IO_NACK) {
                continue;   /* BMC not accepting a request yet */
            }
            if (w != SSIF_IO_OK) {
                rc = SSIF_ERR_IO;
                break;
            }
            sent = 1;
        }
        rc = read_response(io, addr, rsp);
        if (rc == SSIF_ERR_BUSY) {
            continue;       /* response not ready: read again */
        }
        if (rc != SSIF_OK) {
            break;
        }
        if (rsp->netfn != (netfn | 1u) || rsp->cmd != cmd) {
            rc = SSIF_ERR_MISMATCH;
            break;
        }
        if (rsp->cc != IPMI_CC_NODE_BUSY) {
            break;
        }
        rc = SSIF_ERR_BUSY; /* node busy: send the request again */
        sent = 0;
    }
    if (attempts != NULL) {
        *attempts = tries;
    }
    return rc;
}

int ipmi_decode_device_id(const struct ssif_response *rsp, struct ipmi_device_id *out)
{
    if (rsp == NULL || out == NULL) {
        return SSIF_ERR_ARG;
    }
    if (rsp->cc != IPMI_CC_OK || rsp->len < IPMI_DEVICE_ID_LEN) {
        return SSIF_ERR_DATA;
    }
    const uint8_t *d = rsp->data;
    out->device_id = d[0];
    out->device_rev = d[1] & 0x0fu;
    out->provides_sdr = (d[1] >> 7) & 1u;
    out->fw_major = d[2] & 0x7fu;
    out->fw_minor = d[3];
    out->ipmi_major = d[4] & 0x0fu;
    out->ipmi_minor = d[4] >> 4;
    out->dev_support = d[5];
    out->mfg_id = ((unsigned long)d[6] | (unsigned long)d[7] << 8 | (unsigned long)(d[8] & 0x0fu) << 16);
    out->product_id = (unsigned)d[9] | (unsigned)d[10] << 8;
    return SSIF_OK;
}

static int fit(int n, size_t cap)
{
    return (n < 0 || (size_t)n >= cap) ? SSIF_ERR_ARG : n;
}

int ipmi_format_device_id(char *buf, size_t cap, const struct ipmi_device_id *id)
{
    if (buf == NULL || id == NULL) {
        return SSIF_ERR_ARG;
    }
    return fit(snprintf(buf, cap,
                        "device id 0x%02x, revision %u, firmware %u.%02x, IPMI %u.%u, "
                        "manufacturer 0x%05lx, product 0x%04x",
                        id->device_id, id->device_rev, id->fw_major, id->fw_minor, id->ipmi_major,
                        id->ipmi_minor, id->mfg_id, id->product_id),
               cap);
}

int ssif_format_response(char *buf, size_t cap, const struct ssif_response *rsp)
{
    if (buf == NULL || rsp == NULL) {
        return SSIF_ERR_ARG;
    }
    int n = fit(snprintf(buf, cap, "netfn 0x%02x cmd 0x%02x cc 0x%02x (%s):", rsp->netfn, rsp->cmd,
                         rsp->cc, ipmi_cc_name(rsp->cc)),
                cap);
    for (unsigned i = 0; n >= 0 && i < rsp->len; i++) {
        int k = fit(snprintf(buf + n, cap - (size_t)n, " %02x", rsp->data[i]), cap - (size_t)n);
        n = k < 0 ? k : n + k;
    }
    return n;
}

int edid_decode(const uint8_t *blk, unsigned n, struct edid_info *out)
{
    if (blk == NULL || out == NULL || n != EDID_BLOCK_SIZE) {
        return SSIF_ERR_ARG;
    }
    if (memcmp(blk, edid_header, sizeof(edid_header)) != 0) {
        return SSIF_ERR_HEADER;
    }
    memset(out, 0, sizeof(*out));
    unsigned pnp = (unsigned)blk[8] << 8 | blk[9];   /* big-endian, 5 bits per letter, 1 = 'A' */
    for (unsigned i = 0; i < 3u; i++) {
        unsigned c = (pnp >> (10u - 5u * i)) & 0x1fu;
        out->mfg[i] = (c >= 1u && c <= 26u) ? (char)('A' + c - 1u) : '?';
    }
    out->product = (unsigned)blk[10] | (unsigned)blk[11] << 8;
    out->serial = (unsigned long)blk[12] | (unsigned long)blk[13] << 8 |
                  (unsigned long)blk[14] << 16 | (unsigned long)blk[15] << 24;
    out->week = blk[16];
    out->year = 1990u + blk[17];
    out->version = blk[18];
    out->revision = blk[19];
    if (blk[54] != 0u || blk[55] != 0u) {             /* first detailed timing descriptor */
        out->width = blk[56] | (unsigned)(blk[58] & 0xf0u) << 4;
        out->height = blk[59] | (unsigned)(blk[61] & 0xf0u) << 4;
    }
    unsigned sum = 0u;
    for (unsigned i = 0; i < EDID_BLOCK_SIZE; i++) {
        sum += blk[i];
    }
    out->checksum_ok = (sum & 0xffu) == 0u;
    return SSIF_OK;
}

int edid_format(char *buf, size_t cap, const struct edid_info *info)
{
    if (buf == NULL || info == NULL) {
        return SSIF_ERR_ARG;
    }
    char mode[32] = "no preferred mode";
    if (info->width != 0u && info->height != 0u) {
        snprintf(mode, sizeof(mode), "preferred %ux%u", info->width, info->height);
    }
    return fit(snprintf(buf, cap, "EDID %u.%u, manufacturer %s, product 0x%04x, %s, checksum %s",
                        info->version, info->revision, info->mfg, info->product, mode,
                        info->checksum_ok ? "ok" : "BAD"),
               cap);
}
