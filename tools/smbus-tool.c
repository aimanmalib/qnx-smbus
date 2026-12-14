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
 *     ipmi-id [addr]                    IPMI Get Device ID over SSIF (0x10)
 *     ipmi <addr> <netfn> <cmd> [byte...]   any IPMI request over SSIF
 *     edid <addr>                       read and decode an EDID block
 *     loop <addr> <off> <n> <count>     re-read n bytes count times (0 = until
 *                                       an error); every read must match the first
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
#include "smbt_io.h"
#include "smbt_ipmi.h"

#define EXIT_XFER  SMBT_EXIT_XFER
#define EXIT_USAGE SMBT_EXIT_USAGE

static const char *g_dev = SMB_CFG_TOOL_DEVICE;
static int g_hex;

static int usage(void)
{
    fprintf(stderr,
            "usage: smbus-tool [-d /dev/i2cN] [-x] <command>\n"
            "  info | scan | bus-reset\n"
            "  read <addr> <off> [n]       write <addr> <off> <byte>... | -s <text>\n"
            "  dump <addr>                 eeprom-write <addr> <file> [off]\n"
            "  loop <addr> <off> <n> <count>   (count 0 = until an error)\n"
            "  ipmi-id [addr]              ipmi <addr> <netfn> <cmd> [byte...]\n"
            "  edid <addr>\n");
    return EXIT_USAGE;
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
    int rc = devctl(smbt_fd, DCMD_I2C_DRIVER_INFO, &info, sizeof(info), NULL);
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
        int rc = smbt_read_byte(a, &v);
        state[a] = (rc == EOK) ? SMBT_SCAN_PRESENT : smbt_status_is_nack() ? SMBT_SCAN_ABSENT : SMBT_SCAN_ERROR;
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
    if (smbt_read_range(addr, off, n, buf) != 0) {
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
    if (smbt_write_range(addr, off, buf, (unsigned)n) != 0) {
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
    if (smbt_write_range(addr, off, buf, (unsigned)n) != 0 || smbt_read_range(addr, off, (unsigned)n, back) != 0) {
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

/* Re-read the same bytes on one open descriptor; every read must equal the
 * first. The robustness checks use it: other clients and a driver restart
 * must never make it return wrong data, and a killed driver must end it
 * with an error rather than leave it blocked. */
static int cmd_loop(int argc, char *argv[])
{
    unsigned addr, off, n, count, done = 0, bad = 0;
    uint8_t ref[SMB_CFG_EEPROM_SIZE], cur[SMB_CFG_EEPROM_SIZE];
    if (argc != 4 || smbt_parse_uint(argv[2], SMB_CFG_EEPROM_SIZE, &n) != 0 ||
        smbt_parse_uint(argv[3], SMB_CFG_TOOL_LOOP_MAX, &count) != 0) {
        return usage();
    }
    if (parse_target(argv, n, &addr, &off) != 0) {
        return EXIT_USAGE;
    }
    int rc = smbt_read_range(addr, off, n, ref);
    if (rc == 0) {
        done = 1;
        printf("loop 0x%02x at 0x%02x: %u byte(s) per read, reference taken\n", addr, off, n);
        fflush(stdout);
    }
    while (rc == 0 && (count == 0u || done < count)) {
        rc = smbt_read_range(addr, off, n, cur);
        if (rc == 0) {
            done++;
            bad += memcmp(ref, cur, n) != 0;
        }
    }
    printf("loop 0x%02x: %s after %u read(s), %u mismatch(es)\n", addr,
           rc == 0 ? "finished" : "stopped by an error", done, bad);
    return (rc == 0 && bad == 0u) ? 0 : EXIT_XFER;
}

static int cmd_bus_reset(void)
{
    int rc = devctl(smbt_fd, DCMD_I2C_BUS_RESET, NULL, 0, NULL);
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
    smbt_fd = open(g_dev, O_RDWR);
    if (smbt_fd < 0) {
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
    } else if (strcmp(cmd, "loop") == 0) {
        rc = cmd_loop(nargs, args);
    } else if (strcmp(cmd, "ipmi-id") == 0) {
        rc = smbt_cmd_ipmi_id(nargs, args);
    } else if (strcmp(cmd, "ipmi") == 0) {
        rc = smbt_cmd_ipmi(nargs, args);
    } else if (strcmp(cmd, "edid") == 0) {
        rc = smbt_cmd_edid(nargs, args);
    } else if (strcmp(cmd, "bus-reset") == 0 && nargs == 0) {
        rc = cmd_bus_reset();
    } else {
        rc = usage();
    }
    close(smbt_fd);
    return rc;
}
