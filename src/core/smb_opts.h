/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Driver command-line options. Parsed here (no QNX headers) so the parser
 * is unit-tested on the host; src/qnx/ calls it from the DDK init().
 *
 * The DDK library consumes its own generic options (--u unit, --b speed)
 * before init() runs. Put driver options first: see docs/decisions/0003.
 */
#ifndef QNX_SMBUS_OPTS_H
#define QNX_SMBUS_OPTS_H

struct smb_opts {
    unsigned port;          /* SMBus I/O base (SMBBA), from -p */
    unsigned poll_max;      /* -n: status reads per transaction */
    unsigned poll_delay_us; /* -d: delay between status reads */
    unsigned busy_retries;  /* -r: status reads while waiting for idle */
    unsigned verbose;       /* -v, repeatable */
    int skip_pci;           /* -f: do not require PCI 8086:7113 */
    const char *pidfile;    /* -w: write the driver pid here */
    int drop;               /* -U given: run as uid:gid after start-up */
    unsigned uid, gid;      /* -U <uid>:<gid>, both non-zero */
};

/* Fill defaults from config.h. */
void smb_opts_defaults(struct smb_opts *o);

/* Parse argv[1..argc-1]. Returns 0, or SMB_ERR_ARG with a message in
 * err (always NUL-terminated when errlen > 0). -p is required. */
int smb_opts_parse(struct smb_opts *o, int argc, char *const argv[], char *err, unsigned errlen);

/* One-line-per-option usage text. */
const char *smb_opts_usage(void);

#endif
