/* SPDX-License-Identifier: Apache-2.0 */
#include "smb_opts.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "smbus_core.h"

static const char usage[] =
    "options (before the DDK's --u/--b):\n"
    "  -p <port>   SMBus I/O base, e.g. 0x700 (required; 16-byte aligned)\n"
    "  -n <count>  status reads per transaction (default 10000)\n"
    "  -d <usec>   delay between status reads (default 10)\n"
    "  -r <count>  status reads while waiting for an idle bus (default 100)\n"
    "  -f          start without the PCI 8086:7113 presence check\n"
    "  -w <file>   write the driver process id to <file>\n"
    "  -U <u>:<g>  after start-up run as user id u, group id g (non-root)\n"
    "  -v          more log output (repeatable)\n";

const char *smb_opts_usage(void)
{
    return usage;
}

void smb_opts_defaults(struct smb_opts *o)
{
    memset(o, 0, sizeof(*o));
    o->poll_max = SMB_CFG_POLL_MAX;
    o->poll_delay_us = SMB_CFG_POLL_DELAY_US;
    o->busy_retries = SMB_CFG_BUSY_RETRIES;
}

static int fail(char *err, unsigned errlen, const char *what, const char *arg)
{
    if (errlen > 0) {
        snprintf(err, errlen, "%s%s%s", what, arg ? ": " : "", arg ? arg : "");
    }
    return SMB_ERR_ARG;
}

/* Strict unsigned parse: whole string, base prefix allowed, within [lo, hi]. */
static int number(const char *s, unsigned long lo, unsigned long hi, unsigned *out)
{
    char *end = NULL;
    if (s == NULL || *s == '\0' || *s == '-' || *s == '+') {
        return -1;
    }
    errno = 0;
    unsigned long v = strtoul(s, &end, 0);
    if (errno != 0 || *end != '\0' || v < lo || v > hi) {
        return -1;
    }
    *out = (unsigned)v;
    return 0;
}

/* "<uid>:<gid>", both numeric and non-zero (root is what -U gives up). */
static int ids(const char *s, unsigned *uid, unsigned *gid)
{
    char buf[SMB_CFG_IDS_LEN];
    const char *colon = strchr(s, ':');
    size_t n = colon ? (size_t)(colon - s) : 0u;
    if (colon == NULL || n == 0u || n >= sizeof(buf)) {
        return -1;
    }
    memcpy(buf, s, n);
    buf[n] = '\0';
    return (number(buf, 1, SMB_CFG_ID_MAX, uid) == 0 &&
            number(colon + 1, 1, SMB_CFG_ID_MAX, gid) == 0) ? 0 : -1;
}

int smb_opts_parse(struct smb_opts *o, int argc, char *const argv[], char *err, unsigned errlen)
{
    int have_port = 0;
    if (errlen > 0) {
        err[0] = '\0';
    }
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a == NULL || a[0] != '-' || a[1] == '\0' || a[2] != '\0') {
            return fail(err, errlen, "unknown argument", a);
        }
        char flag = a[1];
        if (flag == 'v') { o->verbose++; continue; }
        if (flag == 'f') { o->skip_pci = 1; continue; }
        if (strchr("pndrwU", flag) == NULL) {
            return fail(err, errlen, "unknown option", a);
        }
        if (i + 1 >= argc) {
            return fail(err, errlen, "option needs a value", a);
        }
        const char *val = argv[++i];
        switch (flag) {
        case 'p':
            if (number(val, SMB_CFG_PORT_MIN, SMB_CFG_PORT_MAX, &o->port) != 0 ||
                (o->port % SMB_CFG_PORT_ALIGN) != 0) {
                return fail(err, errlen, "bad port (16-byte aligned I/O address)", val);
            }
            have_port = 1;
            break;
        case 'n':
            if (number(val, 1, SMB_CFG_POLL_MAX_LIMIT, &o->poll_max) != 0) {
                return fail(err, errlen, "bad poll count", val);
            }
            break;
        case 'd':
            if (number(val, 0, SMB_CFG_POLL_DELAY_LIMIT, &o->poll_delay_us) != 0) {
                return fail(err, errlen, "bad poll delay", val);
            }
            break;
        case 'r':
            if (number(val, 1, SMB_CFG_POLL_MAX_LIMIT, &o->busy_retries) != 0) {
                return fail(err, errlen, "bad busy retry count", val);
            }
            break;
        case 'U':
            if (ids(val, &o->uid, &o->gid) != 0) {
                return fail(err, errlen, "bad -U (numeric <uid>:<gid>, not root)", val);
            }
            o->drop = 1;
            break;
        default: /* 'w' */
            if (val[0] == '\0') {
                return fail(err, errlen, "empty pid file name", NULL);
            }
            o->pidfile = val;
            break;
        }
    }
    if (!have_port) {
        return fail(err, errlen, "missing -p <port>", NULL);
    }
    return 0;
}
