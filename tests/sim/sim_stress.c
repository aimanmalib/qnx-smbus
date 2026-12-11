/* SPDX-License-Identifier: Apache-2.0 */
#include "sim_stress.h"

#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <string.h>

#include "piix4_sim.h"
#include "smbus_bus.h"

#define STRESS_MAX_THREADS 8u
#define STRESS_FIRST_ADDR  0x50u
#define STRESS_SPAN        16u     /* bytes of each EEPROM the threads use */

/* Wraps the simulator's register access and counts any access that starts
 * while another thread is still inside one: the bus mutex must make that
 * impossible, since a transaction is a sequence of such accesses. */
struct guard {
    const struct smb_hw *sim;
    struct smb_hw hw;
    atomic_uint inside;
    atomic_uint overlaps;
};

static void enter(struct guard *g)
{
    if (atomic_fetch_add(&g->inside, 1u) != 0u) {
        atomic_fetch_add(&g->overlaps, 1u);
    }
}

static uint8_t g_in8(void *ctx, unsigned port)
{
    struct guard *g = ctx;
    enter(g);
    uint8_t v = g->sim->in8(g->sim->ctx, port);
    sched_yield();     /* invite another thread in, to expose a missing lock */
    atomic_fetch_sub(&g->inside, 1u);
    return v;
}

static void g_out8(void *ctx, unsigned port, uint8_t value)
{
    struct guard *g = ctx;
    enter(g);
    g->sim->out8(g->sim->ctx, port, value);
    sched_yield();
    atomic_fetch_sub(&g->inside, 1u);
}

static void g_delay(void *ctx, unsigned usec)
{
    struct guard *g = ctx;
    g->sim->delay_us(g->sim->ctx, usec);
}

struct worker {
    struct smb_bus *bus;
    unsigned addr, iters;
    unsigned ops, errors, mismatches;
};

static uint8_t pattern(unsigned addr, unsigned off, unsigned gen)
{
    return (uint8_t)(addr * 7u + off * 13u + gen);
}

static void *work(void *arg)
{
    struct worker *w = arg;
    uint8_t gen[STRESS_SPAN] = {0};
    for (unsigned i = 0; i < w->iters; i++) {
        uint8_t off = (uint8_t)(i % STRESS_SPAN);
        uint8_t got = 0u;
        int rc;
        if ((i / STRESS_SPAN) % 2u == 0u) {
            rc = smb_bus_xfer(w->bus, w->addr, &off, 1u, &got, 1u);
            if (rc == SMB_OK && got != pattern(w->addr, off, gen[off])) {
                w->mismatches++;
            }
        } else {
            uint8_t msg[2] = {off, pattern(w->addr, off, (uint8_t)(gen[off] + 1u))};
            rc = smb_bus_send(w->bus, w->addr, msg, 2u, 1);
            if (rc == SMB_OK) {
                gen[off]++;
            }
        }
        w->ops++;
        w->errors += rc != SMB_OK;
    }
    return NULL;
}

int sim_stress(unsigned threads, unsigned iters, struct sim_stress_result *out)
{
    struct worker w[STRESS_MAX_THREADS];
    pthread_t tid[STRESS_MAX_THREADS];
    struct guard g;
    struct smb_bus bus;
    unsigned started = 0;
    if (out == NULL || threads == 0u || threads > STRESS_MAX_THREADS) {
        return -1;
    }
    memset(out, 0, sizeof(*out));
    struct piix4_sim *sim = piix4_sim_new(0x700u);
    if (sim == NULL) {
        return -1;
    }
    memset(&g, 0, sizeof(g));
    g.sim = piix4_sim_hw(sim);
    g.hw = (struct smb_hw){g_in8, g_out8, g_delay, &g};
    piix4_sim_set_latency(sim, 3u);
    if (smb_bus_init(&bus, &g.hw, 0x700u) != SMB_OK) {
        piix4_sim_free(sim);
        return -1;
    }
    for (unsigned t = 0; t < threads; t++) {
        w[t] = (struct worker){&bus, STRESS_FIRST_ADDR + t, iters, 0u, 0u, 0u};
        for (unsigned off = 0; off < STRESS_SPAN; off++) {
            piix4_sim_poke(sim, w[t].addr, off, pattern(w[t].addr, off, 0u));
        }
    }
    for (; started < threads; started++) {
        if (pthread_create(&tid[started], NULL, work, &w[started]) != 0) {
            break;
        }
    }
    for (unsigned t = 0; t < started; t++) {
        pthread_join(tid[t], NULL);
        out->ops += w[t].ops;
        out->errors += w[t].errors;
        out->mismatches += w[t].mismatches;
    }
    out->overlaps = atomic_load(&g.overlaps);
    smb_bus_destroy(&bus);
    piix4_sim_free(sim);
    return started == threads ? 0 : -1;
}
