/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Bus devices for the PIIX4 simulator besides the EEPROMs, written from
 * their specifications (no emulator code):
 *  - a BMC on SSIF (IPMI 2.0 chapter 12): request = SMBus block write to
 *    command 0x02; response on command 0x03, first the byte count, then
 *    netfn/lun, cmd, completion code and data, one byte per read;
 *  - a DDC display: a 128-byte EDID 1.3 block, read from an offset pointer
 *    that a one-byte write sets and every read advances.
 * Plus struct ssif_io over the driver's I2C mapping (smb_i2c_*), so the
 * host tests run ssif_transact() through the same rules as the target.
 */
#ifndef QNX_SMBUS_BUS_DEVS_H
#define QNX_SMBUS_BUS_DEVS_H

#include <stdint.h>

#include "piix4_sim.h"
#include "smbus_core.h"
#include "ssif.h"

enum bmc_sim_knob {
    BMC_SIM_DEVICE_ID, BMC_SIM_DEVICE_REV, BMC_SIM_FW1, BMC_SIM_FW2, BMC_SIM_MFG_ID,
    BMC_SIM_PRODUCT_ID,
    BMC_SIM_BUSY_READS,   /* NACK this many response reads first */
    BMC_SIM_BUSY_CC,      /* answer this many requests with cc 0xC0 first */
    BMC_SIM_STRICT_LEN,   /* Get Device ID with request data -> cc 0xC7 */
    BMC_SIM_BAD_COUNT     /* byte count to announce instead of the true one */
};

struct bmc_sim;
struct bmc_sim *bmc_sim_new(void);
void bmc_sim_free(struct bmc_sim *b);
int bmc_sim_attach(struct bmc_sim *b, struct piix4_sim *sim, unsigned addr);
void bmc_sim_set(struct bmc_sim *b, int knob, unsigned long value);
unsigned bmc_sim_requests(const struct bmc_sim *b);
/* Last request message (netfn/lun, cmd, data) into buf; returns its length. */
unsigned bmc_sim_last_request(const struct bmc_sim *b, uint8_t *buf, unsigned cap);

struct ddc_sim;
struct ddc_sim *ddc_sim_new(unsigned width, unsigned height);
void ddc_sim_free(struct ddc_sim *d);
int ddc_sim_attach(struct ddc_sim *d, struct piix4_sim *sim, unsigned addr);
void ddc_sim_poke(struct ddc_sim *d, unsigned off, uint8_t value);

/* struct ssif_io over smb_i2c_send / smb_i2c_xfer / smb_i2c_recv. */
struct ssif_io *ssif_sim_io_new(struct smb_dev *dev);
void ssif_sim_io_free(struct ssif_io *io);
unsigned ssif_sim_io_delays(const struct ssif_io *io);

#endif
