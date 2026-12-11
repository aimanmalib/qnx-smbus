/* SPDX-License-Identifier: Apache-2.0 */
/*
 * smbus-tool: command-line client for any QNX I2C DDK master driver
 * (written for smb-piix4). Uses only the public <hw/i2c.h> devctl()s.
 *
 *   smbus-tool [-d /dev/i2c0] [-x] <command> ...
 *     info                              driver capabilities
 *     scan                              read-byte probe of 0x03-0x77
 *     read <addr> <off> [n]             read-byte-data, n bytes from off
 *     write <addr> <off> <byte>...      write-byte-data, one byte at a time
 *     write <addr> <off> -s <text>      same, bytes of <text>
 *     dump <addr>                       all 256 offsets
 *     eeprom-write <addr> <file> [off]  write a file, then read it back
 *     bus-reset                         DCMD_I2C_BUS_RESET
 *   -x  print read data as "0x.. 0x.." (accepted back by write)
 *
 * Exit status: 0 success, 1 transfer or I/O error, 2 usage error.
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

#include "config.h"
#include "smbt_fmt.h"

#define EXIT_XFER  1
#define EXIT_USAGE 2

/* Each devctl takes its header immediately followed by the data bytes. */
struct send_msg {
    i2c_send_t hdr;
    uint8_t data[2];
};
struct recv_msg {
    i2c_recv_t hdr;
    uint8_t data[1];
};
struct sendrecv_msg {
    i2c_sendrecv_t hdr;
    uint8_t data[1];
};

static int g_fd = -1;
static const char *g_dev = SMB_CFG_TOOL_DEVICE;
static int g_hex;

static int usage(void)
{
    fprintf(stderr,
            "usage: smbus-tool [-d /dev/i2cN] [-x] <command>\n"
            "  info | scan | bus-reset\n"
            "  read <addr> <off> [n]       write <addr> <off> <byte>... | -s <text>\n"
            "  dump <addr>                 eeprom-write <addr> <file> [off]\n");
    return EXIT_USAGE;
}

/* After a failed devctl: name the I2C status the driver recorded. */
static int report(const char *what, unsigned addr, int rc)
{
    i2c_status_t st = 0;
    int src = devctl(g_fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL);
    fprintf(stderr, "smbus-tool: %s 0x%02x: %s", what, addr, strerror(rc));
    if (src == EOK && (st & I2C_STATUS_NACK)) {
        fprintf(stderr, "; NACK (no device acknowledged)\n");
    } else if (src == EOK && (st & I2C_STATUS_ARBL)) {
        fprintf(stderr, "; bus collision (arbitration lost)\n");
    } else if (src == EOK) {
        fprintf(stderr, "; status 0x%x\n", (unsigned)st);
    } else {
        fprintf(stderr, "\n");
    }
    return rc;
}

static int status_is_nack(void)
{
    i2c_status_t st = 0;
    return devctl(g_fd, DCMD_I2C_STATUS, &st, sizeof(st), NULL) == EOK && (st & I2C_STATUS_NACK);
}

/* SMBus read-byte (receive only); silent, the caller classifies errors. */
static int read_byte(unsigned addr, uint8_t *val)
{
    struct recv_msg m;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.len = 1;
    m.hdr.stop = 1;
    int rc = devctl(g_fd, DCMD_I2C_RECV, &m, sizeof(m), NULL);
    if (rc == EOK) {
        *val = m.data[0];
    }
    return rc;
}

/* SMBus read-byte-data: command byte out, one byte back. */
static int read_byte_data(unsigned addr, unsigned off, uint8_t *val)
{
    struct sendrecv_msg m;
    memset(&m, 0, sizeof(m));
    m.hdr.slave.addr = addr;
    m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
    m.hdr.send_len = 1;
    m.hdr.recv_len = 1;
    m.hdr.stop = 1;
    m.data[0] = (uint8_t)off;
    int rc = devctl(g_fd, DCMD_I2C_SENDRECV, &m, sizeof(m), NULL);
    if (rc != EOK) {
        return report("read", addr, rc);
    }
    *val = m.data[0];
    return EOK;
}

/* SMBus write-byte-data. A device busy programming a previous byte NACKs:
 * retry a bounded number of times before reporting the error. */
static int write_byte_data(unsigned addr, unsigned off, uint8_t val)
{
    struct send_msg m;
    int rc = EIO;
    for (unsigned attempt = 0; attempt <= SMB_CFG_TOOL_WRITE_RETRIES; attempt++) {
        memset(&m, 0, sizeof(m));
        m.hdr.slave.addr = addr;
        m.hdr.slave.fmt = I2C_ADDRFMT_7BIT;
        m.hdr.len = 2;
        m.hdr.stop = 1;
        m.data[0] = (uint8_t)off;
        m.data[1] = val;
        rc = devctl(g_fd, DCMD_I2C_SEND, &m, sizeof(m), NULL);
        if (rc == EOK || !status_is_nack()) {
            break;
        }
        usleep(SMB_CFG_TOOL_RETRY_DELAY_US);
    }
    return rc == EOK ? EOK : report("write", addr, rc);
}

static int read_range(unsigned addr, unsigned off, unsigned n, uint8_t *buf)
{
    for (unsigned i = 0; i < n; i++) {
        if (read_byte_data(addr, off + i, &buf[i]) != EOK) {
            return EXIT_XFER;
        }
    }
    return 0;
}

static int write_range(unsigned addr, unsigned off, const uint8_t *buf, unsigned n)
{
    for (unsigned i = 0; i < n; i++) {
        if (write_byte_data(addr, off + i, buf[i]) != EOK) {
            return EXIT_XFER;
        }
    }
    return 0;
}

static void print_data(unsigned off, const uint8_t *buf, unsigned n)
{
    char line[SMBT_DUMP_LINE_MAX];
    if (g_hex) {
        char text[SMB_CFG_EEPROM_SIZE * 5u + 1u];
        if (smbt_format_bytes(text, sizeof(text), buf, n) >= 0) {
            printf("%s\n", text);
        }
        return;
    }
    for (unsigned i = 0; i < n; i += SMB_CFG_DUMP_WIDTH) {
        unsigned k = (n - i < SMB_CFG_DUMP_WIDTH) ? n - i : SMB_CFG_DUMP_WIDTH;
        if (smbt_format_dump_line(line, sizeof(line), off + i, buf + i, k) >= 0) {
            printf("%s\n", line);
        }
    }
}

static int cmd_info(void)
{
    i2c_driver_info_t info;
    memset(&info, 0, sizeof(info));
    int rc = devctl(g_fd, DCMD_I2C_DRIVER_INFO, &info, sizeof(info), NULL);
    if (rc != EOK) {
        fprintf(stderr, "smbus-tool: DCMD_I2C_DRIVER_INFO: %s\n", strerror(rc));
        return EXIT_XFER;
    }
    printf("%s: speed_mode 0x%x%s, addr_mode 0x%x%s, caps 0x%x%s\n", g_dev,
           (unsigned)info.speed_mode, (info.speed_mode & I2C_SPEED_STANDARD) ? " (standard)" : "",
           (unsigned)info.addr_mode, (info.addr_mode & I2C_ADDRFMT_7BIT) ? " (7-bit)" : "",
           (unsigned)info.caps, (info.caps & I2C_CAPS_FORCE_STOP) ? " (force-stop)" : "");
    return 0;
}

static int cmd_scan(void)
{
    uint8_t state[SMBT_ADDR_COUNT];
    char text[SMBT_SCAN_TEXT_MAX];
    memset(state, SMBT_SCAN_SKIP, sizeof(state));
    for (unsigned a = SMB_CFG_SCAN_FIRST; a <= SMB_CFG_SCAN_LAST; a++) {
        uint8_t v;
        int rc = read_byte(a, &v);
        state[a] = (rc == EOK) ? SMBT_SCAN_PRESENT : status_is_nack() ? SMBT_SCAN_ABSENT : SMBT_SCAN_ERROR;
    }
    if (smbt_format_scan(text, sizeof(text), state) < 0) {
        return EXIT_XFER;
    }
    fputs(text, stdout);
    printf("found %u device(s):", smbt_scan_count(state));
    for (unsigned a = 0; a < SMBT_ADDR_COUNT; a++) {
        if (state[a] == SMBT_SCAN_PRESENT) {
            printf(" 0x%02x", a);
        }
    }
    printf("\n");
    return 0;
}

/* Parse "<addr> <off>" and check that off + n stays inside the device. */
static int parse_target(char *argv[], unsigned n, unsigned *addr, unsigned *off)
{
    if (smbt_parse_addr(argv[0], addr) != 0) {
        fprintf(stderr, "smbus-tool: bad address '%s' (0x%02x-0x%02x)\n", argv[0],
                SMB_CFG_SCAN_FIRST, SMB_CFG_SCAN_LAST);
        return -1;
    }
    if (smbt_parse_uint(argv[1], SMB_CFG_EEPROM_SIZE - 1u, off) != 0 || n == 0u ||
        *off + n > SMB_CFG_EEPROM_SIZE) {
        fprintf(stderr, "smbus-tool: offset/length outside 0..%u\n", SMB_CFG_EEPROM_SIZE - 1u);
        return -1;
    }
    return 0;
}

static int cmd_read(int argc, char *argv[])
{
    unsigned addr, off, n = 1;
    uint8_t buf[SMB_CFG_EEPROM_SIZE];
    if (argc < 2 || argc > 3 || (argc == 3 && smbt_parse_uint(argv[2], SMB_CFG_EEPROM_SIZE, &n) != 0)) {
        return usage();
    }
    if (parse_target(argv, n, &addr, &off) != 0) {
        return EXIT_USAGE;
    }
    if (read_range(addr, off, n, buf) != 0) {
        return EXIT_XFER;
    }
    print_data(off, buf, n);
    return 0;
}

static int cmd_write(int argc, char *argv[])
{
    unsigned addr, off;
    uint8_t buf[SMB_CFG_EEPROM_SIZE];
    int n;
    if (argc < 3) {
        return usage();
    }
    if (strcmp(argv[2], "-s") == 0) {
        size_t len = (argc == 4) ? strlen(argv[3]) : 0u;
        if (argc != 4 || len > SMB_CFG_EEPROM_SIZE) {
            return usage();
        }
        memcpy(buf, argv[3], len);
        n = (int)len;
    } else {
        n = smbt_parse_bytes(argc - 2, argv + 2, buf, SMB_CFG_EEPROM_SIZE);
        if (n < 0) {
            fprintf(stderr, "smbus-tool: bad byte value (0-255)\n");
            return EXIT_USAGE;
        }
    }
    if (parse_target(argv, (unsigned)n, &addr, &off) != 0) {
        return EXIT_USAGE;
    }
    if (write_range(addr, off, buf, (unsigned)n) != 0) {
        return EXIT_XFER;
    }
    printf("wrote %d byte(s) to 0x%02x at 0x%02x\n", n, addr, off);
    return 0;
}

static int cmd_dump(int argc, char *argv[])
{
    char *args[3] = { argv[0], "0", NULL };
    char count[8];
    if (argc != 1) {
        return usage();
    }
    snprintf(count, sizeof(count), "%u", SMB_CFG_EEPROM_SIZE);
    args[2] = count;
    return cmd_read(3, args);
}

static int cmd_eeprom_write(int argc, char *argv[])
{
    unsigned addr, off = 0;
    uint8_t buf[SMB_CFG_EEPROM_SIZE + 1u], back[SMB_CFG_EEPROM_SIZE];
    if (argc < 2 || argc > 3) {
        return usage();
    }
    FILE *f = fopen(argv[1], "rb");
    if (f == NULL) {
        fprintf(stderr, "smbus-tool: %s: %s\n", argv[1], strerror(errno));
        return EXIT_XFER;
    }
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    char *target[2] = { argv[0], (argc == 3) ? argv[2] : "0" };
    if (n == 0u || n > SMB_CFG_EEPROM_SIZE || parse_target(target, (unsigned)n, &addr, &off) != 0) {
        fprintf(stderr, "smbus-tool: %s: needs 1..%u bytes that fit from the offset\n", argv[1],
                SMB_CFG_EEPROM_SIZE);
        return EXIT_USAGE;
    }
    if (write_range(addr, off, buf, (unsigned)n) != 0 || read_range(addr, off, (unsigned)n, back) != 0) {
        return EXIT_XFER;
    }
    for (size_t i = 0; i < n; i++) {
        if (back[i] != buf[i]) {
            fprintf(stderr, "smbus-tool: verify failed at 0x%02zx: wrote 0x%02x, read 0x%02x\n",
                    off + i, buf[i], back[i]);
            return EXIT_XFER;
        }
    }
    printf("eeprom-write 0x%02x: %zu byte(s) at 0x%02x written and verified\n", addr, n, off);
    return 0;
}

static int cmd_bus_reset(void)
{
    int rc = devctl(g_fd, DCMD_I2C_BUS_RESET, NULL, 0, NULL);
    if (rc != EOK) {
        fprintf(stderr, "smbus-tool: DCMD_I2C_BUS_RESET: %s\n", strerror(rc));
        return EXIT_XFER;
    }
    printf("%s: bus reset\n", g_dev);
    return 0;
}

int main(int argc, char *argv[])
{
    int c;
    while ((c = getopt(argc, argv, "+d:x")) != -1) {
        switch (c) {
        case 'd': g_dev = optarg; break;
        case 'x': g_hex = 1; break;
        default: return usage();
        }
    }
    if (optind >= argc) {
        return usage();
    }
    const char *cmd = argv[optind];
    int nargs = argc - optind - 1;
    char **args = argv + optind + 1;
    g_fd = open(g_dev, O_RDWR);
    if (g_fd < 0) {
        fprintf(stderr, "smbus-tool: open %s: %s\n", g_dev, strerror(errno));
        return EXIT_XFER;
    }
    int rc;
    if (strcmp(cmd, "info") == 0 && nargs == 0) {
        rc = cmd_info();
    } else if (strcmp(cmd, "scan") == 0 && nargs == 0) {
        rc = cmd_scan();
    } else if (strcmp(cmd, "read") == 0) {
        rc = cmd_read(nargs, args);
    } else if (strcmp(cmd, "write") == 0) {
        rc = cmd_write(nargs, args);
    } else if (strcmp(cmd, "dump") == 0) {
        rc = cmd_dump(nargs, args);
    } else if (strcmp(cmd, "eeprom-write") == 0) {
        rc = cmd_eeprom_write(nargs, args);
    } else if (strcmp(cmd, "bus-reset") == 0 && nargs == 0) {
        rc = cmd_bus_reset();
    } else {
        rc = usage();
    }
    close(g_fd);
    return rc;
}
