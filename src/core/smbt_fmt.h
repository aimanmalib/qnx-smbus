/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Argument parsing and text formatting for smbus-tool. Kept in the portable
 * core (no QNX headers) so the host unit tests cover exactly the code the
 * tool runs on the target.
 */
#ifndef QNX_SMBUS_SMBT_FMT_H
#define QNX_SMBUS_SMBT_FMT_H

#include <stddef.h>
#include <stdint.h>

/* Per-address scan result, indexed by 7-bit address (128 entries). */
enum smbt_scan_state {
    SMBT_SCAN_SKIP    = 0,   /* not probed (outside the scan range) */
    SMBT_SCAN_ABSENT  = 1,   /* probed, no acknowledge */
    SMBT_SCAN_PRESENT = 2,   /* probed, device answered */
    SMBT_SCAN_ERROR   = 3    /* probed, bus error other than NACK */
};
#define SMBT_ADDR_COUNT 128u

/* Parse a decimal, 0x-hex or 0-octal number in [0, max]. 0 on success,
 * -1 on empty input, trailing characters, sign or overflow. */
int smbt_parse_uint(const char *s, unsigned max, unsigned *out);

/* Parse a 7-bit device address in the range smbus-tool may address
 * (SMB_CFG_SCAN_FIRST..SMB_CFG_SCAN_LAST; reserved addresses refused). */
int smbt_parse_addr(const char *s, unsigned *out);

/* Parse n byte values into buf (capacity cap). Returns the count, or -1
 * when a value is invalid or there are more than cap values. */
int smbt_parse_bytes(int n, char *const vals[], uint8_t *buf, unsigned cap);

/* i2cdetect-style table of a scan. Returns the text length, or -1 if cap
 * is too small (SMBT_SCAN_TEXT_MAX always suffices). */
#define SMBT_SCAN_TEXT_MAX 1024u
int smbt_format_scan(char *buf, size_t cap, const uint8_t state[SMBT_ADDR_COUNT]);

/* Number of SMBT_SCAN_PRESENT entries. */
unsigned smbt_scan_count(const uint8_t state[SMBT_ADDR_COUNT]);

/* One hex-dump line, "0x10: 41 42 ...  |AB..|", n in 1..SMB_CFG_DUMP_WIDTH.
 * Returns the text length, or -1 on a bad argument or small buffer. */
#define SMBT_DUMP_LINE_MAX 96u
int smbt_format_dump_line(char *buf, size_t cap, unsigned offset, const uint8_t *data, unsigned n);

/* Bytes as "0x41 0x42 ...", re-readable by smbt_parse_bytes. Returns the
 * text length, or -1 if cap is too small (5 bytes per value suffice). */
int smbt_format_bytes(char *buf, size_t cap, const uint8_t *data, unsigned n);

#endif
