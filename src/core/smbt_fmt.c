/* SPDX-License-Identifier: Apache-2.0 */
/*
 * smbus-tool parsing and formatting helpers (see smbt_fmt.h).
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "smbt_fmt.h"

#define SMBT_SCAN_COLS 16u

int smbt_parse_uint(const char *s, unsigned max, unsigned *out)
{
    if (s == NULL || out == NULL || *s == '\0' || *s == '-' || *s == '+' || *s == ' ') {
        return -1;
    }
    char *end = NULL;
    errno = 0;
    unsigned long v = strtoul(s, &end, 0);
    if (errno != 0 || end == s || *end != '\0' || v > max) {
        return -1;
    }
    *out = (unsigned)v;
    return 0;
}

int smbt_parse_addr(const char *s, unsigned *out)
{
    unsigned v;
    if (smbt_parse_uint(s, 0x7fu, &v) != 0 || v < SMB_CFG_SCAN_FIRST || v > SMB_CFG_SCAN_LAST) {
        return -1;
    }
    *out = v;
    return 0;
}

int smbt_parse_bytes(int n, char *const vals[], uint8_t *buf, unsigned cap)
{
    if (n < 0 || (n > 0 && (vals == NULL || buf == NULL)) || (unsigned)n > cap) {
        return -1;
    }
    for (int i = 0; i < n; i++) {
        unsigned v;
        if (smbt_parse_uint(vals[i], 0xffu, &v) != 0) {
            return -1;
        }
        buf[i] = (uint8_t)v;
    }
    return n;
}

/* Append formatted text at *pos; -1 once the buffer is full. */
static int put(char *buf, size_t cap, size_t *pos, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *pos, cap - *pos, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= cap - *pos) {
        return -1;
    }
    *pos += (size_t)n;
    return 0;
}

static void trim_line(char *buf, size_t *pos, size_t line_start)
{
    while (*pos > line_start && buf[*pos - 1u] == ' ') {
        (*pos)--;
    }
    buf[*pos] = '\0';
}

int smbt_format_scan(char *buf, size_t cap, const uint8_t state[SMBT_ADDR_COUNT])
{
    size_t pos = 0;
    if (buf == NULL || state == NULL || cap == 0u) {
        return -1;
    }
    buf[0] = '\0';
    if (put(buf, cap, &pos, "    ") != 0) {
        return -1;
    }
    for (unsigned c = 0; c < SMBT_SCAN_COLS; c++) {
        if (put(buf, cap, &pos, "  %x", c) != 0) {
            return -1;
        }
    }
    if (put(buf, cap, &pos, "\n") != 0) {
        return -1;
    }
    for (unsigned row = 0; row < SMBT_ADDR_COUNT; row += SMBT_SCAN_COLS) {
        size_t start = pos;
        if (put(buf, cap, &pos, "%02x:", row) != 0) {
            return -1;
        }
        for (unsigned c = 0; c < SMBT_SCAN_COLS; c++) {
            unsigned a = row + c;
            int rc;
            switch (state[a]) {
            case SMBT_SCAN_PRESENT: rc = put(buf, cap, &pos, " %02x", a); break;
            case SMBT_SCAN_ABSENT:  rc = put(buf, cap, &pos, " --"); break;
            case SMBT_SCAN_ERROR:   rc = put(buf, cap, &pos, " EE"); break;
            default:                rc = put(buf, cap, &pos, "   "); break;
            }
            if (rc != 0) {
                return -1;
            }
        }
        trim_line(buf, &pos, start);
        if (put(buf, cap, &pos, "\n") != 0) {
            return -1;
        }
    }
    return (int)pos;
}

unsigned smbt_scan_count(const uint8_t state[SMBT_ADDR_COUNT])
{
    unsigned n = 0;
    for (unsigned a = 0; state != NULL && a < SMBT_ADDR_COUNT; a++) {
        n += (state[a] == SMBT_SCAN_PRESENT) ? 1u : 0u;
    }
    return n;
}

int smbt_format_dump_line(char *buf, size_t cap, unsigned offset, const uint8_t *data, unsigned n)
{
    size_t pos = 0;
    if (buf == NULL || data == NULL || n == 0u || n > SMB_CFG_DUMP_WIDTH || cap == 0u) {
        return -1;
    }
    if (put(buf, cap, &pos, "0x%02x:", offset) != 0) {
        return -1;
    }
    for (unsigned i = 0; i < SMB_CFG_DUMP_WIDTH; i++) {
        int rc = (i < n) ? put(buf, cap, &pos, " %02x", data[i]) : put(buf, cap, &pos, "   ");
        if (rc != 0) {
            return -1;
        }
    }
    if (put(buf, cap, &pos, "  |") != 0) {
        return -1;
    }
    for (unsigned i = 0; i < n; i++) {
        char ch = (data[i] >= 0x20u && data[i] < 0x7fu) ? (char)data[i] : '.';
        if (put(buf, cap, &pos, "%c", ch) != 0) {
            return -1;
        }
    }
    if (put(buf, cap, &pos, "|") != 0) {
        return -1;
    }
    return (int)pos;
}

int smbt_format_bytes(char *buf, size_t cap, const uint8_t *data, unsigned n)
{
    size_t pos = 0;
    if (buf == NULL || cap == 0u || (n > 0u && data == NULL)) {
        return -1;
    }
    buf[0] = '\0';
    for (unsigned i = 0; i < n; i++) {
        if (put(buf, cap, &pos, i ? " 0x%02x" : "0x%02x", data[i]) != 0) {
            return -1;
        }
    }
    return (int)pos;
}
