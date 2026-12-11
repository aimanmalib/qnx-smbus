/* SPDX-License-Identifier: Apache-2.0 */
#include "smb_qnx.h"

#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/slog.h>
#include <sys/slogcodes.h>
#include <unistd.h>

#include "config.h"

#define SMB_LOG_PREFIX "smb-piix4: "

static void vlog(int severity, const char *fmt, va_list ap)
{
    char msg[256];
    vsnprintf(msg, sizeof(msg), fmt, ap);
    fprintf(stderr, SMB_LOG_PREFIX "%s\n", msg);
    slogf(_SLOG_SETCODE(_SLOGC_CHAR, 0), severity, SMB_LOG_PREFIX "%s", msg);
}

void smb_err(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vlog(_SLOG_ERROR, fmt, ap);
    va_end(ap);
}

void smb_info(unsigned verbose, const char *fmt, ...)
{
    if (verbose == 0u) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    vlog(_SLOG_INFO, fmt, ap);
    va_end(ap);
}

int smb_pci_claim(struct smb_pci *pci, unsigned verbose)
{
    pci_err_t err = PCI_ERR_OK;
    memset(pci, 0, sizeof(*pci));
    pci->bdf = pci_device_find(0, SMB_CFG_PCI_VENDOR, SMB_CFG_PCI_DEVICE, PCI_CCODE_ANY);
    if (pci->bdf == PCI_BDF_NONE) {
        return -1;
    }
    pci->hdl = pci_device_attach(pci->bdf, pci_attachFlags_DEFAULT, &err);
    if (pci->hdl == NULL) {
        smb_err("pci_device_attach(B%u:D%02u:F%u): error %d", PCI_BUS(pci->bdf),
                PCI_DEV(pci->bdf), PCI_FUNC(pci->bdf), (int)err);
        return -1;
    }
    smb_info(verbose, "found %04x:%04x at B%u:D%02u:F%u", SMB_CFG_PCI_VENDOR, SMB_CFG_PCI_DEVICE,
             PCI_BUS(pci->bdf), PCI_DEV(pci->bdf), PCI_FUNC(pci->bdf));
    return 0;
}

void smb_pci_release(struct smb_pci *pci)
{
    if (pci->hdl != NULL) {
        pci_device_detach(pci->hdl);
        pci->hdl = NULL;
    }
}

int smb_write_pidfile(const char *path)
{
    char line[32];
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        return -1;
    }
    int n = snprintf(line, sizeof(line), "%d\n", (int)getpid());
    int ok = write(fd, line, (size_t)n) == n;
    return (close(fd) == 0 && ok) ? 0 : -1;
}
