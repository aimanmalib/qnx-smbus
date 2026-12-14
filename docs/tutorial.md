# Write an SMBus driver with the QNX I2C DDK

This codelab walks through qnx-smbus, a working QNX 8.0 driver for the Intel PIIX4 SMBus controller that
every QEMU `pc` machine has. By the end you will have built the driver on a QNX target, seen
`/dev/i2c0` appear, read and written EEPROMs from an ordinary user account, and know which parts of a DDK
driver you write yourself and which the DDK gives you.

Every "you should see" block below is copied from a recorded run in [`results/qnx/`](../results/qnx/).

**You need**

- A QNX 8.0 x86_64 target in QEMU with the default `pc` machine (the QNX quick-start image works), reachable
  over SSH. This page calls it `qnx-target`.
- QNX SDP 8.0, for 4 files: `usr/include/hw/i2c.h`, `usr/include/pci/`, `x86_64/lib/libi2c-master.a`,
  `x86_64/lib/libpci.so`.
- A Linux machine with `gcc`, `make` and Python 3 for the host tests (optional, step 7).

## 1. Look at the hardware first

Before writing a driver, confirm the device is there and that QNX has no driver for it.

```sh
sudo pci-tool -v | grep -i -A2 7113
ls /dev/i2c0
```

You should see (from [`s2-first-light.txt`](../results/qnx/s2-first-light.txt)):

```text
	vid/did: 8086/7113
		<vendor id - unknown>, <device id - unknown>
	class/subclass/reg: 06/80/00
ls: /dev/i2c0: No such file or directory
```

`8086:7113` is the PIIX4 power-management function, which contains the SMBus host controller. Its 16 SMBus
registers live in I/O space at the base held in PCI configuration register 0x90. On QEMU `pc` that base is
0x700.

## 2. Know what the DDK gives you

`libi2c-master.a` from the SDP is most of a driver already. It contains `main()`, parses the generic options
(`--u <unit>` for `/dev/i2c<unit>`, `--b <speed>`), runs the resource manager, and turns each client
`devctl()` into a call to your code. What it needs from you is one function:

```c
int i2c_master_getfuncs(i2c_master_funcs_t *funcs, int tabsize);
```

It fills a table of hardware functions. This is the whole table in
[`src/qnx/smb_piix4.c`](../src/qnx/smb_piix4.c):

```c
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, init, piix4_init, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, fini, piix4_fini, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, send, piix4_send, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, recv, piix4_recv, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, xfer, piix4_xfer, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, abort, piix4_abort, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_slave_addr, piix4_set_slave_addr, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, set_bus_speed, piix4_set_bus_speed, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, version_info, piix4_version_info, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, driver_info, piix4_driver_info, tabsize);
I2C_ADD_FUNC(i2c_master_funcs_t, funcs, bus_reset, piix4_bus_reset, tabsize);
```

`init()` returns a handle that the DDK passes back to every other function. Each data function returns an
`i2c_status_t` such as `I2C_STATUS_DONE`, `I2C_STATUS_NACK` or `I2C_STATUS_ERROR`, which the client sees
through `DCMD_I2C_STATUS` or as `EIO`.

## 3. Write `init()`: privilege, device, ports

`piix4_init()` does four QNX-specific things, in this order, and gives up cleanly if any fails:

1. **Parse its own options.** The DDK has already removed `--u` and `--b`. Put driver options before
   them on the command line (`-p 0x700 -v --u 0`); [ADR 0003](decisions/0003-qnx-glue-port-discovery.md)
   explains what went wrong the other way round.
2. **Ask for I/O privilege**: `ThreadCtl(_NTO_TCTL_IO, 0)`. Without it `in8()`/`out8()` fault.
3. **Check the device is present** through the PCI server: `pci_device_find()` for `8086:7113`, then
   `pci_device_attach()` ([`src/qnx/smb_qnx.c`](../src/qnx/smb_qnx.c)).
4. **Map the 16 ports**: `mmap_device_io(16, port)` returns a handle for `in8()` and `out8()`. Then
   `smb_probe()` reads the register block and refuses a floating bus that reads all 0xFF, so a wrong `-p`
   stops the driver before `/dev/i2c0` is created.

The hardware access itself is three small functions that the portable core calls:

```c
static uint8_t hw_in8(void *ctx, unsigned port)
{
    struct piix4 *p = ctx;
    return in8(p->io + (port - p->bus.dev.base));
}
```

Keeping the protocol behind `in8`/`out8`/`delay_us` pointers is what makes step 7 possible.

## 4. Map I2C requests onto SMBus

The DDK speaks I2C: "send these bytes" and "receive N bytes", with or without a stop condition. PIIX4 only
runs whole SMBus transactions. [`src/core/smbus_i2c.c`](../src/core/smbus_i2c.c) maps the shapes that have
an SMBus meaning and refuses the rest with `I2C_STATUS_ERROR`:

| `send` / `recv` from the DDK | SMBus transaction the core runs |
|---|---|
| send `[cmd, v]` | write byte data |
| send `[cmd, lo, hi]` | write word data |
| send `[cmd, data...]`, 4 to 33 bytes | block write |
| send `[cmd]` without stop, then recv 1 or 2 | read byte data, read word data |
| recv 1 | receive byte |

A client `DCMD_I2C_SENDRECV` arrives as `xfer()`, which runs the write-then-read as one locked transaction.
The full table, with quick commands and the error mapping, is
[ADR 0002](decisions/0002-i2c-to-smbus-mapping.md).

Completion is polled with a retry budget (`-n`, `-r`), never an open-ended loop. When the controller does
not finish, the core sets the KILL bit, clears the status register and reports an error, so the next
client still finds a working bus.

## 5. Build on the target

Copy the 4 SDP files into `~/qnx-smbus/sdk/` on the target with their paths kept, send the source and
build with the target's own `cc`:

```sh
git archive HEAD | ssh qnx-target 'mkdir -p qnx-smbus/src && tar -x -C qnx-smbus/src'
ssh qnx-target
cd qnx-smbus/src
QNX_SDK=$HOME/qnx-smbus/sdk sh scripts/build-qnx.sh
```

You should see:

```text
build-qnx: build/qnx/smb-piix4 build/qnx/i2c-probe build/qnx/smbus-tool
```

The driver links `libi2c-master.a`, `libsecpol` and `libpci`. `libsecpol` is there because the DDK's own
`libi2c-master.a` calls `secpol_open`, `secpol_resmgr_attach`, `secpol_transition_type` and `secpol_close`
([`results/qnx/s5-libsecpol.txt`](../results/qnx/s5-libsecpol.txt) has the `nm` output). The driver code does
not call secpol itself and no security policy ships with this repository. If you build from a host SDP instead, use
`make -f Makefile.qnx` after sourcing `qnxsdp-env.sh` (provided, not the tested path).

## 6. Run it and use the bus

```sh
sudo build/qnx/smb-piix4 -p 0x700 -w ./smb-piix4.pid --u 0 &
build/qnx/smbus-tool info
build/qnx/smbus-tool scan
```

You should see (from [`s3-e2e.txt`](../results/qnx/s3-e2e.txt)):

```text
/dev/i2c0: speed_mode 0x1 (standard), addr_mode 0x2 (7-bit), caps 0x1 (force-stop)
      0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f
00:          -- -- -- -- -- -- -- -- -- -- -- -- --
...
50: 50 51 52 53 54 55 56 57 -- -- -- -- -- -- -- --
...
found 8 device(s): 0x50 0x51 0x52 0x53 0x54 0x55 0x56 0x57
```

Write a string, read it back, and ask for an address with nothing on it:

```sh
build/qnx/smbus-tool write 0x50 0x00 -s 'qnx-smbus e2e'
build/qnx/smbus-tool read 0x50 0x00 16
build/qnx/smbus-tool read 0x30 0x00
```

```text
wrote 13 byte(s) to 0x50 at 0x00
0x00: 71 6e 78 2d 73 6d 62 75 73 20 65 32 65 00 00 00  |qnx-smbus e2e...|
smbus-tool: read 0x30: Input/output error; NACK (no device acknowledged)
```

Stop the driver by its process id, start it again, and the string is still on the EEPROM: the data lives
on the device, not in the driver.

```sh
sudo kill "$(cat smb-piix4.pid)"
```

### Drop root after start-up

Start the driver with `-U uid:gid` and it keeps only the abilities it still needs, then becomes that user
([`src/qnx/smb_priv.c`](../src/qnx/smb_priv.c), [ADR 0005](decisions/0005-non-root-abilities.md)):

```c
procmgr_ability(0, KEEP(PROCMGR_AID_IO), KEEP(PROCMGR_AID_PATHSPACE),
                KEEP(PROCMGR_AID_PUBLIC_CHANNEL), PROCMGR_AID_EOL);
/* setgroups, setgid, setuid, then lock: */
procmgr_ability(0, KEEP(PROCMGR_AID_IO), KEEP(PROCMGR_AID_PATHSPACE),
                KEEP(PROCMGR_AID_PUBLIC_CHANNEL), DENY_REST);
```

```sh
sudo build/qnx/smb-piix4 -p 0x700 -w ./smb-piix4.pid -U "$(id -u):$(id -g)" -v --u 0 &
pidin -p "$(cat smb-piix4.pid)" user
```

You should see (from [`s4-robust.txt`](../results/qnx/s4-robust.txt)):

```text
smb-piix4: running as uid 1000 gid 1000; setuid(0) refused: Operation not permitted
     pid name                                uid        gid       euid       egid       suid       sgid grouplist
294064166 build/qnx/smb-piix4                1000       1000       1000       1000       1000       1000
```

`/dev/i2c0` now belongs to that user, so `smbus-tool` runs without `sudo`. Stop the driver with
`sudo kill "$(cat smb-piix4.pid)"` when you are done.

## 7. Test the protocol without QNX

On a Linux host:

```sh
bash scripts/gerbang-ujian.sh
```

This builds `src/core/` together with a register model of the PIIX4 SMBus controller and 8 EEPROMs
([`tests/sim/piix4_sim.c`](../tests/sim/piix4_sim.c)) into one shared library, and runs Python `unittest`
against it with `ctypes`. The model can be told to stay busy, report a collision or fail a transaction,
which is how the KILL recovery and every error path are tested without hardware. A threaded test shares
one bus between 2 and 8 threads and checks that register accesses of different transactions never
interleave.

## What to change for your own controller

- Replace `src/core/` with your controller's protocol behind the same `in8`/`out8`/`delay_us` interface,
  and write a register model for the host tests first.
- Keep `src/qnx/` almost as it is: the function table, `ThreadCtl`, `mmap_device_io`, the PCI presence
  check (change the vendor and device id in [`src/core/config.h`](../src/core/config.h)) and the
  `procmgr_ability` set.
- Report honestly in `driver_info()`: this driver sets only `I2C_CAPS_FORCE_STOP`, because SMBus always
  ends a transaction with a stop.
