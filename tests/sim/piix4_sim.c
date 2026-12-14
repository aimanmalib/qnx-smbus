/* SPDX-License-Identifier: Apache-2.0 */
#include "piix4_sim.h"

#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "piix4_regs.h"

#define SIM_EEPROM_FIRST 0x50u
#define SIM_EEPROM_COUNT 8u
#define SIM_EEPROM_SIZE  256u

struct piix4_sim {
    struct smb_hw hw;
    unsigned base;
    uint8_t reg[PIIX4_IO_SIZE];
    uint8_t blk[SMB_CFG_BLOCK_MAX];
    unsigned blk_idx;
    uint8_t mem[SIM_EEPROM_COUNT][SIM_EEPROM_SIZE];
    uint8_t ptr[SIM_EEPROM_COUNT];   /* EEPROM current-address pointer */
    int fault;
    unsigned latency;
    unsigned busy_left;              /* status reads until completion */
    uint8_t done_bits;               /* status bits latched at completion */
    unsigned kills, starts, status_reads, last_prot, last_addr;
    struct piix4_sim_dev devs[PIIX4_SIM_DEVS_MAX];
    unsigned dev_addr[PIIX4_SIM_DEVS_MAX];
    unsigned ndevs;
};

static int eeprom_index(unsigned addr)
{
    if (addr >= SIM_EEPROM_FIRST && addr < SIM_EEPROM_FIRST + SIM_EEPROM_COUNT) {
        return (int)(addr - SIM_EEPROM_FIRST);
    }
    return -1;
}

static const struct piix4_sim_dev *find_dev(const struct piix4_sim *s, unsigned addr)
{
    for (unsigned i = 0; i < s->ndevs; i++) {
        if (s->dev_addr[i] == addr) {
            return &s->devs[i];
        }
    }
    return NULL;
}

/* The same transaction against an attached device: write phase (address,
 * command, data), then for reads a repeated start and the read phase. */
static uint8_t execute_dev(struct piix4_sim *s, const struct piix4_sim_dev *d, unsigned prot, int rd)
{
    uint8_t w[2u + SMB_CFG_BLOCK_MAX];
    unsigned wn = 0u, rn = 0u;
    uint8_t *r[2] = { &s->reg[PIIX4_SMBHSTDAT0], &s->reg[PIIX4_SMBHSTDAT1] };
    w[wn++] = s->reg[PIIX4_SMBHSTCMD];
    switch (prot) {
    case PIIX4_PROT_QUICK:
        return (rd || d->write(d->ctx, w, 0u) == 0) ? PIIX4_STS_INTR : PIIX4_STS_DEV_ERR;
    case PIIX4_PROT_BYTE:
        if (rd) {
            return d->read(d->ctx, r[0]) == 0 ? PIIX4_STS_INTR : PIIX4_STS_DEV_ERR;
        }
        break;
    case PIIX4_PROT_BYTE_DATA:
    case PIIX4_PROT_WORD_DATA:
        rn = (prot == PIIX4_PROT_BYTE_DATA) ? 1u : 2u;
        for (unsigned i = 0; !rd && i < rn; i++) {
            w[wn++] = *r[i];
        }
        break;
    case PIIX4_PROT_BLOCK:
        if (!rd) {
            unsigned n = s->reg[PIIX4_SMBHSTDAT0];
            if (n == 0u || n > SMB_CFG_BLOCK_MAX) {
                return PIIX4_STS_DEV_ERR;
            }
            w[wn++] = (uint8_t)n;
            memcpy(w + wn, s->blk, n);
            wn += n;
        }
        break;
    default:
        return PIIX4_STS_DEV_ERR;
    }
    if (d->write(d->ctx, w, wn) != 0) {
        return PIIX4_STS_DEV_ERR;
    }
    if (!rd) {
        return PIIX4_STS_INTR;
    }
    if (prot == PIIX4_PROT_BLOCK) {
        uint8_t n = 0u;
        if (d->read(d->ctx, &n) != 0) {
            return PIIX4_STS_DEV_ERR;
        }
        *r[0] = n;
        for (unsigned i = 0; i < n && i < SMB_CFG_BLOCK_MAX; i++) {
            (void)d->read(d->ctx, &s->blk[i]);
        }
        return PIIX4_STS_INTR;
    }
    for (unsigned i = 0; i < rn; i++) {
        if (d->read(d->ctx, r[i]) != 0) {
            return PIIX4_STS_DEV_ERR;
        }
    }
    return PIIX4_STS_INTR;
}

/* Run the bus side of a transaction against the EEPROM model. Returns the
 * status bits to latch when the transaction completes. */
static uint8_t execute(struct piix4_sim *s, unsigned prot)
{
    uint8_t add = s->reg[PIIX4_SMBHSTADD];
    int rd = (add & PIIX4_ADD_READ) != 0;
    int e = eeprom_index(add >> 1);
    uint8_t cmd = s->reg[PIIX4_SMBHSTCMD];

    if (s->fault == PIIX4_SIM_BUS_ERR) {
        return PIIX4_STS_BUS_ERR;
    }
    if (s->fault == PIIX4_SIM_FAILED) {
        return PIIX4_STS_FAILED;
    }
    if (e < 0) {
        const struct piix4_sim_dev *d = find_dev(s, add >> 1);
        return d != NULL ? execute_dev(s, d, prot, rd) : PIIX4_STS_DEV_ERR;
    }
    uint8_t *m = s->mem[e];
    uint8_t *p = &s->ptr[e];
    switch (prot) {
    case PIIX4_PROT_QUICK:
        break;
    case PIIX4_PROT_BYTE:
        if (rd) {
            s->reg[PIIX4_SMBHSTDAT0] = m[(*p)++];
        } else {
            *p = cmd;   /* send byte = set the address pointer */
        }
        break;
    case PIIX4_PROT_BYTE_DATA:
        *p = cmd;
        if (rd) {
            s->reg[PIIX4_SMBHSTDAT0] = m[(*p)++];
        } else {
            m[(*p)++] = s->reg[PIIX4_SMBHSTDAT0];
        }
        break;
    case PIIX4_PROT_WORD_DATA:
        *p = cmd;
        if (rd) {
            s->reg[PIIX4_SMBHSTDAT0] = m[(*p)++];
            s->reg[PIIX4_SMBHSTDAT1] = m[(*p)++];
        } else {
            m[(*p)++] = s->reg[PIIX4_SMBHSTDAT0];
            m[(*p)++] = s->reg[PIIX4_SMBHSTDAT1];
        }
        break;
    case PIIX4_PROT_BLOCK: {
        *p = cmd;
        if (rd) {
            /* The device sends its byte count first, then the data. */
            unsigned n = m[(*p)++];
            if (s->fault == PIIX4_SIM_BAD_BLOCK) {
                n = 0u;
            }
            s->reg[PIIX4_SMBHSTDAT0] = (uint8_t)n;
            for (unsigned i = 0; i < n && i < SMB_CFG_BLOCK_MAX; i++) {
                s->blk[i] = m[(*p)++];
            }
        } else {
            /* On the wire: command, count, data. An EEPROM stores both. */
            unsigned n = s->reg[PIIX4_SMBHSTDAT0];
            if (n == 0u || n > SMB_CFG_BLOCK_MAX) {
                return PIIX4_STS_DEV_ERR;
            }
            m[(*p)++] = (uint8_t)n;
            for (unsigned i = 0; i < n; i++) {
                m[(*p)++] = s->blk[i];
            }
        }
        break;
    }
    default:
        return PIIX4_STS_DEV_ERR;   /* reserved protocol encoding */
    }
    return PIIX4_STS_INTR;
}

static void write_control(struct piix4_sim *s, uint8_t v)
{
    if (v & PIIX4_CNT_KILL) {
        s->kills++;
        if (s->busy_left > 0u || (s->reg[PIIX4_SMBHSTSTS] & PIIX4_STS_HOST_BUSY)) {
            s->busy_left = 0u;
            if (s->fault != PIIX4_SIM_STUCK_BUSY) {
                s->reg[PIIX4_SMBHSTSTS] = (uint8_t)((s->reg[PIIX4_SMBHSTSTS] & ~PIIX4_STS_HOST_BUSY) |
                                                    PIIX4_STS_FAILED);
            }
        }
    }
    s->reg[PIIX4_SMBHSTCNT] = (uint8_t)(v & ~PIIX4_CNT_START);   /* START reads back as 0 */
    if ((v & PIIX4_CNT_START) && !(v & PIIX4_CNT_KILL) &&
        !(s->reg[PIIX4_SMBHSTSTS] & PIIX4_STS_HOST_BUSY)) {
        unsigned prot = (v & PIIX4_CNT_PROT_MASK) >> PIIX4_CNT_PROT_SHIFT;
        s->starts++;
        s->last_prot = prot;
        s->last_addr = s->reg[PIIX4_SMBHSTADD];
        s->done_bits = execute(s, prot);
        s->reg[PIIX4_SMBHSTSTS] |= PIIX4_STS_HOST_BUSY;
        s->busy_left = (s->fault == PIIX4_SIM_HANG) ? (unsigned)-1 : s->latency;
        s->blk_idx = 0u;
    }
}

static uint8_t sim_in8(void *ctx, unsigned port)
{
    struct piix4_sim *s = ctx;
    if (port < s->base || port >= s->base + PIIX4_IO_SIZE) {
        return 0xffu;   /* nothing decodes outside the block */
    }
    unsigned r = port - s->base;
    switch (r) {
    case PIIX4_SMBHSTSTS:
        s->status_reads++;
        if ((s->reg[r] & PIIX4_STS_HOST_BUSY) && s->fault != PIIX4_SIM_STUCK_BUSY) {
            if (s->busy_left == 0u) {
                s->reg[r] = (uint8_t)((s->reg[r] & ~PIIX4_STS_HOST_BUSY) | s->done_bits);
            } else if (s->busy_left != (unsigned)-1) {
                s->busy_left--;
            }
        }
        return s->reg[r];
    case PIIX4_SMBHSTCNT:
        s->blk_idx = 0u;   /* reading HSTCNT resets the block data index */
        return s->reg[r];
    case PIIX4_SMBBLKDAT: {
        uint8_t v = s->blk[s->blk_idx];
        s->blk_idx = (s->blk_idx + 1u) % SMB_CFG_BLOCK_MAX;
        return v;
    }
    default:
        return s->reg[r];
    }
}

static void sim_out8(void *ctx, unsigned port, uint8_t v)
{
    struct piix4_sim *s = ctx;
    if (port < s->base || port >= s->base + PIIX4_IO_SIZE) {
        return;
    }
    unsigned r = port - s->base;
    switch (r) {
    case PIIX4_SMBHSTSTS:
        s->reg[r] = (uint8_t)(s->reg[r] & ~(v & PIIX4_STS_CLEAR_MASK));   /* write 1 to clear */
        break;
    case PIIX4_SMBHSTCNT:
        write_control(s, v);
        break;
    case PIIX4_SMBBLKDAT:
        s->blk[s->blk_idx] = v;
        s->blk_idx = (s->blk_idx + 1u) % SMB_CFG_BLOCK_MAX;
        break;
    default:
        s->reg[r] = v;
        break;
    }
}

static void sim_delay(void *ctx, unsigned usec)
{
    (void)ctx;
    (void)usec;
}

struct piix4_sim *piix4_sim_new(unsigned base)
{
    struct piix4_sim *s = calloc(1, sizeof(*s));
    if (s == NULL) {
        return NULL;
    }
    s->base = base;
    s->latency = 2u;
    s->hw.in8 = sim_in8;
    s->hw.out8 = sim_out8;
    s->hw.delay_us = sim_delay;
    s->hw.ctx = s;
    return s;
}

void piix4_sim_free(struct piix4_sim *sim) { free(sim); }

int piix4_sim_attach(struct piix4_sim *sim, unsigned addr, const struct piix4_sim_dev *dev)
{
    if (dev == NULL || dev->write == NULL || dev->read == NULL || addr > 0x7fu ||
        eeprom_index(addr) >= 0 || find_dev(sim, addr) != NULL || sim->ndevs >= PIIX4_SIM_DEVS_MAX) {
        return -1;
    }
    sim->devs[sim->ndevs] = *dev;
    sim->dev_addr[sim->ndevs++] = addr;
    return 0;
}
const struct smb_hw *piix4_sim_hw(struct piix4_sim *sim) { return &sim->hw; }
void piix4_sim_set_fault(struct piix4_sim *sim, int fault)
{
    sim->fault = fault;
    if (fault == PIIX4_SIM_STUCK_BUSY) {
        sim->reg[PIIX4_SMBHSTSTS] |= PIIX4_STS_HOST_BUSY;
    } else if (sim->busy_left == 0u) {
        sim->reg[PIIX4_SMBHSTSTS] &= (uint8_t)~PIIX4_STS_HOST_BUSY;
    }
}
void piix4_sim_set_latency(struct piix4_sim *sim, unsigned n) { sim->latency = n; }
unsigned piix4_sim_kills(const struct piix4_sim *sim) { return sim->kills; }
unsigned piix4_sim_starts(const struct piix4_sim *sim) { return sim->starts; }
unsigned piix4_sim_status_reads(const struct piix4_sim *sim) { return sim->status_reads; }
unsigned piix4_sim_last_prot(const struct piix4_sim *sim) { return sim->last_prot; }
unsigned piix4_sim_last_addr(const struct piix4_sim *sim) { return sim->last_addr; }
uint8_t piix4_sim_reg(const struct piix4_sim *sim, unsigned reg) { return sim->reg[reg % PIIX4_IO_SIZE]; }

uint8_t piix4_sim_peek(const struct piix4_sim *sim, unsigned addr, unsigned off)
{
    int e = eeprom_index(addr);
    return e < 0 ? 0xffu : sim->mem[e][off % SIM_EEPROM_SIZE];
}

void piix4_sim_poke(struct piix4_sim *sim, unsigned addr, unsigned off, uint8_t value)
{
    int e = eeprom_index(addr);
    if (e >= 0) {
        sim->mem[e][off % SIM_EEPROM_SIZE] = value;
    }
}
