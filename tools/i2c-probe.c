/* SPDX-License-Identifier: Apache-2.0 */
/*
 * i2c-probe: minimal client for any QNX I2C DDK driver. Prints the driver
 * info and reads one register from one device through devctl(), using only
 * the public <hw/i2c.h> interface.
 *
 *   i2c-probe [-d /dev/i2c0] [-a 0x50] [-r 0x00]
 */
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hw/i2c.h>

struct sendrecv_msg {
    i2c_sendrecv_t hdr;
    uint8_t data[4];
};

static unsigned parse(const char *s, unsigned max)
{
    char *end = NULL;
    unsigned long v = strtoul(s, &end, 0);
    if (*s == '\0' || *end != '\0' || v > max) {
        fprintf(stderr, "i2c-probe: bad number '%s'\n", s);
        exit(2);
    }
    return (unsigned)v;
}

int main(int argc, char *argv[])
{
    const char *dev = "/dev/i2c0";
    unsigned addr = 0x50u, reg = 0x00u;
    int c;
    while ((c = getopt(argc, argv, "d:a:r:")) != -1) {
        switch (c) {
        case 'd': dev = optarg; break;
        case 'a': addr = parse(optarg, 0x7fu); break;
        case 'r': reg = parse(optarg, 0xffu); break;
        default:
            fprintf(stderr, "usage: i2c-probe [-d /dev/i2cN] [-a addr] [-r register]\n");
            return 2;
        }
    }
    int fd = open(dev, O_RDWR);
    if (fd < 0) {
        fprintf(stderr, "i2c-probe: open %s: %s\n", dev, strerror(errno));
        return 1;
    }
    i2c_driver_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = devctl(fd, DCMD_I2C_DRIVER_INFO, &info, sizeof(info), NULL);
    if (rc != EOK) {
        fprintf(stderr, "i2c-probe: DCMD_I2C_DRIVER_INFO: %s\n", strerror(rc));
        close(fd);
        return 1;
    }
    printf("%s: DCMD_I2C_DRIVER_INFO speed_mode=0x%x addr_mode=0x%x caps=0x%x\n", dev,
           (unsigned)info.speed_mode, (unsigned)info.addr_mode, (unsigned)info.caps);

    struct sendrecv_msg m;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.send_len = 1;
    m.hdr.recv_len = 1;
    m.hdr.stop = 1;
    m.data[0] = (uint8_t)reg;
    rc = devctl(fd, DCMD_I2C_SENDRECV, &m, sizeof(m), NULL);
    if (rc != EOK) {
        i2c_status_t st = 0;
        int src = devctl(fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL);
        close(fd);
        printf("%s: DCMD_I2C_SENDRECV addr 0x%02x reg 0x%02x: %s; DCMD_I2C_STATUS ", dev, addr, reg,
               strerror(rc));
        if (src != EOK) {
            printf("unavailable (%s)\n", strerror(src));
        } else {
            printf("0x%x%s\n", (unsigned)st, (st & I2C_STATUS_NACK) ? " (NACK: no device)" : "");
        }
        return 1;
    }
    close(fd);
    printf("%s: DCMD_I2C_SENDRECV addr 0x%02x reg 0x%02x -> 0x%02x\n", dev, addr, reg, m.data[0]);
    return 0;
}
