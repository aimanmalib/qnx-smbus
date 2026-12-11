/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Run as a non-root user after start-up (-U uid:gid), keeping only the
 * process manager abilities the driver still needs. See
 * docs/decisions/0005-non-root-abilities.md.
 */
#include <errno.h>
#include <string.h>
#include <sys/procmgr.h>
#include <unistd.h>

#include "smb_qnx.h"

/* Kept for the non-root domain:
 *   IO             in8()/out8() on the mapped SMBus ports
 *   PATHSPACE      /dev/i2c<unit> is registered after init() returns
 *   PUBLIC_CHANNEL the resource manager's channel
 * Every other ability is denied and locked, for root and non-root alike,
 * so the process cannot regain them (not even with setuid(0)). */
#define KEEP(id) (PROCMGR_ADN_NONROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | (id))
#define DENY_REST (PROCMGR_ADN_ROOT | PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | \
                   PROCMGR_AID_EOL)

int smb_drop_privileges(unsigned uid, unsigned gid, unsigned verbose)
{
    int rc = procmgr_ability(0, KEEP(PROCMGR_AID_IO), KEEP(PROCMGR_AID_PATHSPACE),
                             KEEP(PROCMGR_AID_PUBLIC_CHANNEL), PROCMGR_AID_EOL);
    if (rc != EOK) {
        smb_err("procmgr_ability(keep): %s", strerror(rc));
        return -1;
    }
    if (setgroups(0, NULL) == -1 || setgid((gid_t)gid) == -1 || setuid((uid_t)uid) == -1) {
        smb_err("cannot switch to %u:%u: %s", uid, gid, strerror(errno));
        return -1;
    }
    rc = procmgr_ability(0, KEEP(PROCMGR_AID_IO), KEEP(PROCMGR_AID_PATHSPACE),
                         KEEP(PROCMGR_AID_PUBLIC_CHANNEL), DENY_REST);
    if (rc != EOK) {
        smb_err("procmgr_ability(lock): %s", strerror(rc));
        return -1;
    }
    if (setuid(0) == 0) {
        smb_err("still able to become root after dropping privileges");
        return -1;
    }
    smb_info(verbose, "running as uid %u gid %u; setuid(0) refused: %s", (unsigned)getuid(),
             (unsigned)getgid(), strerror(errno));
    return 0;
}
