/* SPDX-License-Identifier: Apache-2.0 */
/* QNX-side helpers shared by the driver glue: PCI presence, logging, pid file. */
#ifndef QNX_SMBUS_QNX_H
#define QNX_SMBUS_QNX_H

#include <pci/pci.h>

struct smb_pci {
    pci_devhdl_t hdl;   /* NULL when not attached */
    pci_bdf_t bdf;
};

/* Find PCI 8086:7113 through the PCI server and attach to it (marks the
 * function as in use). 0 on success, -1 if absent. Configuration space is
 * not read here: see docs/decisions/0003. */
int smb_pci_claim(struct smb_pci *pci, unsigned verbose);
void smb_pci_release(struct smb_pci *pci);

/* Errors always go to stderr and the system log; info only when verbose. */
void smb_err(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void smb_info(unsigned verbose, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* Write getpid() to path (created 0644). 0 or -1 with errno. */
int smb_write_pidfile(const char *path);

/* Become uid:gid, keeping only the abilities the driver needs (IO,
 * PATHSPACE, PUBLIC_CHANNEL); all others denied and locked. 0 or -1. */
int smb_drop_privileges(unsigned uid, unsigned gid, unsigned verbose);

#endif
