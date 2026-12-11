/* SPDX-License-Identifier: Apache-2.0 */
/* Multi-threaded check of struct smb_bus on the simulator (host only). */
#ifndef QNX_SMBUS_SIM_STRESS_H
#define QNX_SMBUS_SIM_STRESS_H

struct sim_stress_result {
    unsigned ops;        /* transactions completed */
    unsigned errors;     /* transactions that returned an error */
    unsigned mismatches; /* reads that returned another thread's data */
    unsigned overlaps;   /* register accesses while another thread was inside */
};

/* threads (1..8) each own EEPROM 0x50+t, filled with a pattern unique to
 * that thread, and alternately read it back (write-then-read through
 * smb_bus_xfer) and rewrite one byte (smb_bus_send), iters times.
 * Returns 0, or -1 on bad arguments / thread creation failure. */
int sim_stress(unsigned threads, unsigned iters, struct sim_stress_result *out);

#endif
