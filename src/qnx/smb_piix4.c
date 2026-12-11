/* SPDX-License-Identifier: Apache-2.0 */
/*
 * QNX I2C DDK glue for the Intel PIIX4 SMBus host controller.
 *
 * libi2c-master (QNX I2C DDK) provides main() and the resource manager that
 * creates /dev/i2c<unit>; this file provides the hardware table returned by
 * i2c_master_getfuncs(). The SMBus protocol itself lives in src/core/.
 */
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>
#include <hw/inout.h>
#include <sys/mman.h>
#include <sys/neutrino.h>

#include "config.h"
#include "smb_opts.h"
#include "smb_qnx.h"
#include "smbus_core.h"

struct piix4 {
    struct smb_dev dev;
    struct smb_hw hw;
    struct smb_opts opts;
    struct smb_pci pci;
    uintptr_t io;           /* handle from mmap_device_io() */
    unsigned addr;          /* current slave address (7-bit) */
    pthread_mutex_t lock;   /* one SMBus transaction at a time */
};

static uint8_t hw_in8(void *ctx, unsigned port)
{
    struct piix4 *p = ctx;
    return in8(p->io + (port - p->dev.base));
}

static void hw_out8(void *ctx, unsigned port, uint8_t value)
{
    struct piix4 *p = ctx;
    out8(p->io + (port - p->dev.base), value);
}

static void hw_delay_us(void *ctx, unsigned usec)
{
    (void)ctx;
    if (usec > 0u) {
        nanospin_ns((unsigned long)usec * 1000ul);
    }
}

static i2c_status_t to_i2c_status(int rc)
{
    switch (smb_i2c_class(rc)) {
    case SMB_I2C_DONE: return I2C_STATUS_DONE;
    case SMB_I2C_NACK: return I2C_STATUS_DONE | I2C_STATUS_NACK | I2C_STATUS_ADDR_NACK;
    case SMB_I2C_ARBL: return I2C_STATUS_DONE | I2C_STATUS_ARBL;
    default:           return I2C_STATUS_DONE | I2C_STATUS_ERROR;
    }
}

static void log_rc(const struct piix4 *p, const char *op, unsigned len, int rc)
{
    if (rc != SMB_OK && p->opts.verbose > 0u) {
        smb_info(p->opts.verbose, "%s addr 0x%02x len %u: %s", op, p->addr, len, smb_strerror(rc));
    }
}

static i2c_status_t piix4_send(void *hdl, void *buf, unsigned int len, unsigned int stop)
{
    struct piix4 *p = hdl;
    pthread_mutex_lock(&p->lock);
    int rc = smb_i2c_send(&p->dev, p->addr, buf, len, stop != 0u);
    pthread_mutex_unlock(&p->lock);
    log_rc(p, "send", len, rc);
    return to_i2c_status(rc);
}

static i2c_status_t piix4_recv(void *hdl, void *buf, unsigned int len, unsigned int stop)
{
    struct piix4 *p = hdl;
    pthread_mutex_lock(&p->lock);
    int rc = smb_i2c_recv(&p->dev, p->addr, buf, len, stop != 0u);
    pthread_mutex_unlock(&p->lock);
    log_rc(p, "recv", len, rc);
    return to_i2c_status(rc);
}

/* Combined write-then-read: the controller cannot hold the bus between
 * messages, so the pair is turned into one SMBus transaction here. */
static i2c_status_t piix4_xfer(void *const hdl, void *const send_buf, const uint32_t send_len,
                               void *const recv_buf, const uint32_t recv_len)
{
    struct piix4 *p = hdl;
    int rc = SMB_OK;
    pthread_mutex_lock(&p->lock);
    if (send_len > 0u) {
        rc = smb_i2c_send(&p->dev, p->addr, send_buf, send_len, recv_len == 0u);
    }
    if (rc == SMB_OK && (recv_len > 0u || send_len == 0u)) {
        rc = smb_i2c_recv(&p->dev, p->addr, recv_buf, recv_len, 1);
    }
    pthread_mutex_unlock(&p->lock);
    log_rc(p, "xfer", send_len + recv_len, rc);
    return to_i2c_status(rc);
}

static int piix4_set_slave_addr(void *hdl, unsigned int addr, i2c_addrfmt_t fmt)
{
    struct piix4 *p = hdl;
    if (fmt != I2C_ADDRFMT_7BIT || addr > 0x7fu) {
        return -1;      /* SMBus has 7-bit addresses only */
    }
    p->addr = addr;
    return 0;
}

static int piix4_set_bus_speed(void *hdl, unsigned int speed, unsigned int *ospeed)
{
    (void)hdl;
    /* The PIIX4 SMBus clock is fixed by hardware (SMBus standard mode). */
    if (speed == 0u || speed > SMB_CFG_BUS_SPEED_HZ) {
        return -1;
    }
    if (ospeed != NULL) {
        *ospeed = SMB_CFG_BUS_SPEED_HZ;
    }
    return 0;
}

static int piix4_version_info(i2c_libversion_t *version)
{
    version->major = I2CLIB_VERSION_MAJOR;
    version->minor = I2CLIB_VERSION_MINOR;
    version->revision = I2CLIB_REVISION;
    return 0;
}

static int piix4_driver_info(void *hdl, i2c_driver_info_t *info)
{
    struct piix4 *p = hdl;
    memset(info, 0, sizeof(*info));
    info->speed_mode = I2C_SPEED_STANDARD;
    info->addr_mode = I2C_ADDRFMT_7BIT;
    info->verbosity = p->opts.verbose;
    info->caps = I2C_CAPS_FORCE_STOP;
    return 0;
}

static int piix4_bus_reset(void *hdl)
{
    struct piix4 *p = hdl;
    pthread_mutex_lock(&p->lock);
    int rc = smb_bus_reset(&p->dev);
    pthread_mutex_unlock(&p->lock);
    return rc == SMB_OK ? EOK : EIO;
}

static int piix4_abort(void *hdl, int rcvid)
{
    (void)rcvid;
    return piix4_bus_reset(hdl) == EOK ? 0 : -1;
}

static void piix4_fini(void *hdl)
{
    struct piix4 *p = hdl;
    if (p == NULL) {
        return;
    }
    if (p->io != 0u && p->io != (uintptr_t)MAP_DEVICE_FAILED) {
        munmap_device_io(p->io, SMB_CFG_PORT_SPAN);
    }
    smb_pci_release(&p->pci);
    if (p->opts.pidfile != NULL) {
        unlink(p->opts.pidfile);
    }
    pthread_mutex_destroy(&p->lock);
    free(p);
}

static void *piix4_init(int argc, char *argv[])
{
    char err[SMB_CFG_ERRMSG_LEN];
    struct piix4 *p = calloc(1, sizeof(*p));
    if (p == NULL) {
        return NULL;
    }
    pthread_mutex_init(&p->lock, NULL);
    smb_opts_defaults(&p->opts);
    if (smb_opts_parse(&p->opts, argc, argv, err, sizeof(err)) != 0) {
        smb_err("%s\n%s", err, smb_opts_usage());
        goto fail;
    }
    if (ThreadCtl(_NTO_TCTL_IO, 0) == -1) {
        smb_err("ThreadCtl(_NTO_TCTL_IO): %s (run as root)", strerror(errno));
        goto fail;
    }
    if (!p->opts.skip_pci && smb_pci_claim(&p->pci, p->opts.verbose) != 0) {
        smb_err("PCI %04x:%04x not found; use -f to skip this check", SMB_CFG_PCI_VENDOR,
                SMB_CFG_PCI_DEVICE);
        goto fail;
    }
    p->io = mmap_device_io(SMB_CFG_PORT_SPAN, p->opts.port);
    if (p->io == (uintptr_t)MAP_DEVICE_FAILED) {
        smb_err("mmap_device_io(0x%x): %s", p->opts.port, strerror(errno));
        goto fail;
    }
    p->hw.in8 = hw_in8;
    p->hw.out8 = hw_out8;
    p->hw.delay_us = hw_delay_us;
    p->hw.ctx = p;
    smb_bind(&p->dev, &p->hw, p->opts.port);
    p->dev.poll_max = p->opts.poll_max;
    p->dev.poll_delay_us = p->opts.poll_delay_us;
    p->dev.busy_retries = p->opts.busy_retries;
    int rc = smb_probe(&p->dev);
    if (rc != SMB_OK) {
        smb_err("no PIIX4 SMBus at port 0x%x: %s", p->opts.port, smb_strerror(rc));
        goto fail;
    }
    if (p->opts.pidfile != NULL && smb_write_pidfile(p->opts.pidfile) != 0) {
        smb_err("cannot write pid file %s: %s", p->opts.pidfile, strerror(errno));
        p->opts.pidfile = NULL;
        goto fail;
    }
    smb_info(p->opts.verbose, "PIIX4 SMBus at port 0x%x ready", p->opts.port);
    return p;
fail:
    p->opts.pidfile = NULL;
    piix4_fini(p);
    return NULL;
}

int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize)
{
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, init, piix4_init, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, fini, piix4_fini, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, send, piix4_send, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, recv, piix4_recv, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, xfer, piix4_xfer, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, abort, piix4_abort, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_slave_addr, piix4_set_slave_addr, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_bus_speed, piix4_set_bus_speed, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, version_info, piix4_version_info, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, driver_info, piix4_driver_info, tabsize);
    I2C_ADD_FUNC(i2c_master_funcs_t, funcs, bus_reset, piix4_bus_reset, tabsize);
    return 0;
}
