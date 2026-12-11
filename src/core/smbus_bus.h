/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Thread-safe front end of the protocol core: one mutex per controller, so
 * a transaction (including a combined write-then-read) is never interleaved
 * with another one, whichever thread issues it. The QNX glue calls only
 * these; the host tests drive them from several threads at once.
 */
#ifndef QNX_SMBUS_BUS_H
#define QNX_SMBUS_BUS_H

#include <pthread.h>
#include <stdint.h>

#include "smbus_core.h"

struct smb_bus {
    struct smb_dev dev;
    pthread_mutex_t lock;
};

/* smb_bind() plus mutex creation. SMB_ERR_ARG on bad arguments. */
int smb_bus_init(struct smb_bus *bus, const struct smb_hw *hw, unsigned base);
void smb_bus_destroy(struct smb_bus *bus);

int smb_bus_send(struct smb_bus *bus, unsigned addr, const uint8_t *buf, unsigned len, int stop);
int smb_bus_recv(struct smb_bus *bus, unsigned addr, uint8_t *buf, unsigned len, int stop);
/* Combined write-then-read as one locked operation (smb_i2c_xfer). */
int smb_bus_xfer(struct smb_bus *bus, unsigned addr, const uint8_t *sbuf, unsigned slen,
                 uint8_t *rbuf, unsigned rlen);
int smb_bus_reset_locked(struct smb_bus *bus);

#endif
