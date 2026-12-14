/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Register-level model of the PIIX4 SMBus host controller for host tests,
 * written from the Intel 82371AB datasheet. Bus devices: 256-byte EEPROMs
 * at 0x50-0x57 (all zero after reset, writable), as on QEMU's "pc" machine,
 * plus up to PIIX4_SIM_DEVS_MAX other devices attached at run time (a BMC on
 * SSIF, an EDID display: tests/sim/bus_devs.h). Any other address does not
 * acknowledge.
 */
#ifndef QNX_SMBUS_PIIX4_SIM_H
#define QNX_SMBUS_PIIX4_SIM_H

#include <stdint.h>

#include "smbus_core.h"

enum piix4_sim_fault {
    PIIX4_SIM_OK = 0,
    PIIX4_SIM_STUCK_BUSY,   /* HOST_BUSY never clears, not even after KILL */
    PIIX4_SIM_HANG,         /* started transaction never completes until KILL */
    PIIX4_SIM_BUS_ERR,      /* transactions end with BUS_ERR */
    PIIX4_SIM_FAILED,       /* transactions end with FAILED */
    PIIX4_SIM_BAD_BLOCK     /* block reads report a count of 0 */
};

struct piix4_sim;

/* A device other than the EEPROMs, seen at the wire level. write() gets the
 * bytes after the address byte of a write phase (command, data; n = 0 for a
 * quick write); read() returns one byte of a read phase. Non-zero = NACK. */
struct piix4_sim_dev {
    int (*write)(void *ctx, const uint8_t *buf, unsigned n);
    int (*read)(void *ctx, uint8_t *val);
    void *ctx;
};
#define PIIX4_SIM_DEVS_MAX 4u

struct piix4_sim *piix4_sim_new(unsigned base);
void piix4_sim_free(struct piix4_sim *sim);
const struct smb_hw *piix4_sim_hw(struct piix4_sim *sim);
void piix4_sim_set_fault(struct piix4_sim *sim, int fault);
/* Status reads that report HOST_BUSY before a transaction completes. */
void piix4_sim_set_latency(struct piix4_sim *sim, unsigned status_reads);
uint8_t piix4_sim_peek(const struct piix4_sim *sim, unsigned addr, unsigned off);
void piix4_sim_poke(struct piix4_sim *sim, unsigned addr, unsigned off, uint8_t value);
/* Attach dev at addr (not 0x50-0x57); 0 on success, -1 when full or taken. */
int piix4_sim_attach(struct piix4_sim *sim, unsigned addr, const struct piix4_sim_dev *dev);
unsigned piix4_sim_kills(const struct piix4_sim *sim);
unsigned piix4_sim_starts(const struct piix4_sim *sim);
unsigned piix4_sim_status_reads(const struct piix4_sim *sim);
/* Last protocol started (PIIX4_PROT_*) and its address byte, for assertions. */
unsigned piix4_sim_last_prot(const struct piix4_sim *sim);
unsigned piix4_sim_last_addr(const struct piix4_sim *sim);
/* Raw register value at offset reg from the base, without side effects. */
uint8_t piix4_sim_reg(const struct piix4_sim *sim, unsigned reg);

#endif
