/* SPDX-License-Identifier: Apache-2.0 */
#include "smbus_bus.h"

#include <stddef.h>

int smb_bus_init(struct smb_bus *bus, const struct smb_hw *hw, unsigned base)
{
    if (bus == NULL) {
        return SMB_ERR_ARG;
    }
    int rc = smb_bind(&bus->dev, hw, base);
    if (rc != SMB_OK) {
        return rc;
    }
    return pthread_mutex_init(&bus->lock, NULL) == 0 ? SMB_OK : SMB_ERR_ARG;
}

void smb_bus_destroy(struct smb_bus *bus)
{
    if (bus != NULL) {
        pthread_mutex_destroy(&bus->lock);
    }
}

int smb_bus_send(struct smb_bus *bus, unsigned addr, const uint8_t *buf, unsigned len, int stop)
{
    pthread_mutex_lock(&bus->lock);
    int rc = smb_i2c_send(&bus->dev, addr, buf, len, stop);
    pthread_mutex_unlock(&bus->lock);
    return rc;
}

int smb_bus_recv(struct smb_bus *bus, unsigned addr, uint8_t *buf, unsigned len, int stop)
{
    pthread_mutex_lock(&bus->lock);
    int rc = smb_i2c_recv(&bus->dev, addr, buf, len, stop);
    pthread_mutex_unlock(&bus->lock);
    return rc;
}

int smb_bus_xfer(struct smb_bus *bus, unsigned addr, const uint8_t *sbuf, unsigned slen,
                 uint8_t *rbuf, unsigned rlen)
{
    pthread_mutex_lock(&bus->lock);
    int rc = smb_i2c_xfer(&bus->dev, addr, sbuf, slen, rbuf, rlen);
    pthread_mutex_unlock(&bus->lock);
    return rc;
}

int smb_bus_reset_locked(struct smb_bus *bus)
{
    pthread_mutex_lock(&bus->lock);
    int rc = smb_bus_reset(&bus->dev);
    pthread_mutex_unlock(&bus->lock);
    return rc;
}
