# Submission text: qnx-smbus

## How to use this file

This is the text for the QNX Global Hackathon form on Devpost, one section per form field, for the
Low-level Software category. Copy each field as it is. The description is the part between the two comment
markers in "About the project". Every step count in it comes from the recorded runs in `results/qnx/`, and
`tests/test_hantar.py` recomputes them, so a stale number fails the host tests.

## Project name

qnx-smbus

## Tagline

An SMBus driver for QNX 8.0, built with the QNX I2C Driver Development Kit: the stock QEMU image gets a working /dev/i2c0.

## Category

Low-level Software. Bonus prizes this entry fits: Best Codelab / Tutorial, Best use of QNX-specific Technologies.

## Links

- Repository: https://github.com/aimanmalib/qnx-smbus
- Tutorial (codelab): https://github.com/aimanmalib/qnx-smbus/blob/main/docs/tutorial.md
- Recorded runs on QNX 8.0: https://github.com/aimanmalib/qnx-smbus/tree/main/results/qnx
- Video (YouTube): the link is added here when the video is uploaded.

## About the project

<!-- huraian mula -->
## Inspiration

Every QEMU `pc` machine, including the one behind the QNX 8.0 quick-start image, contains an Intel PIIX4
south bridge with an SMBus host controller (PCI `8086:7113`), and QEMU puts 8 small EEPROMs on that bus.
QNX ships no driver for it, so the stock image has no `/dev/i2c*` at all. Anyone writing a sensor reader,
an EEPROM tool or board-identification code for QNX needs real hardware on the desk before the first line
can run. The QNX I2C Driver Development Kit is the official way to write the missing driver, but its
documentation shows a stub driver and a Raspberry Pi 4 example. I wanted a complete DDK driver for a real
Intel controller that everyone running QNX in QEMU already has.

## What it does

`smb-piix4` is a QNX I2C DDK driver for the PIIX4 SMBus controller. Start it once and `/dev/i2c0` appears.
Any QNX program can then use the standard `hw/i2c.h` devctl API (`DCMD_I2C_SEND`, `DCMD_I2C_RECV`,
`DCMD_I2C_SENDRECV`, `DCMD_I2C_DRIVER_INFO`, `DCMD_I2C_BUS_RESET`) on it.

`smbus-tool` is the client: `scan` prints an address table, `read`, `write` and `dump` work on single
devices, `eeprom-write` writes a file and reads it back to verify it, and `loop` reads the same bytes over
and over and counts any byte that changes.

PIIX4 speaks SMBus, not raw I2C. Every I2C request that has an SMBus equivalent (quick, byte, byte-data,
word-data, block) is mapped onto it. Anything else is refused with `I2C_STATUS_ERROR` and a log line
instead of being faked. Controller errors become named statuses: no acknowledge is `I2C_STATUS_NACK`, a bus
collision is `I2C_STATUS_ARBL`, and a controller that stays busy past a bounded retry count is reset with
the KILL bit, so a stuck bus becomes an error and never an endless loop.

After start-up the driver gives up root. With `-U uid:gid` it keeps only the `io`, `pathspace` and
`public_channel` abilities, locks every other one and switches to an ordinary user, so clients use the bus
without `sudo`.

Recorded runs on QNX 8.0 x86_64 in QEMU:

- First light: `/dev/i2c0` appears, `DCMD_I2C_DRIVER_INFO` answers, each of 0x50 to 0x57 reads, and 0x30
  gives a clean "no device acknowledged".
- End to end: the scan finds exactly 8 devices, a string and a binary file are written and read back, the
  data survives a driver restart, and every changed byte is put back. 14/14 steps passed.
- Robustness: the driver runs as uid 1000, 2 clients at once get no mixed data, a client killed in the
  middle of a loop does not disturb the driver, and a driver killed with SIGKILL makes the client stop with
  an error instead of hanging; after a restart the same bytes come back. 9/9 steps passed.

## How I built it

The project has three layers. `src/core/` is portable C11 with no QNX headers: the SMBus protocol, the I2C
to SMBus mapping, the error handling and the option parser. It reaches hardware only through three
function pointers (`in8`, `out8`, `delay_us`). `src/qnx/` is the DDK glue: it fills the function table in
`i2c_master_getfuncs()` and connects those pointers to the real I/O ports. `tools/` holds `smbus-tool`.

On a Linux host the same core runs against a register model of the PIIX4 SMBus controller with 8 EEPROMs,
which I wrote from the Intel 82371AB datasheet and the SMBus 3.1 specification. A Python `unittest` suite
drives it through `ctypes`: every transaction type, every error path, a device that lies about a block
length, and a threaded test where 2 and 8 threads share one bus and register accesses of different
transactions must never interleave. GitHub Actions runs it on every push.

On QNX the driver is built on the target itself with its native clang, linked against `libi2c-master.a`
and the PCI server library from the SDP. Scripts on the target start and stop the driver by its recorded
process id and write the transcripts in `results/qnx/`. The figures in the README and the tutorial are
rendered from those transcripts, and a host test fails when a figure no longer matches its transcript.

## QNX connection

- `src/qnx/smb_piix4.c`: the driver is built on the QNX I2C DDK. `libi2c-master` provides `main()` and the
  resource manager for `/dev/i2c<unit>`; the file implements `i2c_master_getfuncs()` (`init`, `fini`,
  `send`, `recv`, `xfer`, `abort`, `set_slave_addr`, `set_bus_speed`, `version_info`, `driver_info`, `bus_reset`).
  It takes I/O privilege with `ThreadCtl(_NTO_TCTL_IO)`, maps the 16 SMBus ports with `mmap_device_io()`
  and uses `in8()`, `out8()` and `nanospin_ns()`.
- `src/qnx/smb_qnx.c`: the QNX PCI server API (`pci/pci.h`, `pci_device_find()`, `pci_device_attach()`)
  checks that `8086:7113` is present before the driver touches any port.
- `src/qnx/smb_priv.c`: `procmgr_ability()` locks every ability except `PROCMGR_AID_IO`,
  `PROCMGR_AID_PATHSPACE` and `PROCMGR_AID_PUBLIC_CHANNEL`, then the driver switches to the uid given with `-U`.
- `tools/smbt_io.c`: `smbus-tool` uses only the `hw/i2c.h` devctl API, like any other QNX I2C client.
- `results/qnx/`: every recorded run starts with `target: qnx-target (QNX 8.0.0 x86pc)` and the commit it
  was built from, and `pidin` shows the driver's user and abilities.

## Challenges I ran into

Reading the SMBus base address from PCI configuration space with `pci_device_cfg_rd32()` crashed inside the
PCI library on the tested image. The driver now takes the port base as an option, uses the PCI server only
to check that the device is present, and refuses to start when the register block looks absent.

When a DDK option such as `--u` came first on the command line, the arguments handed to the driver's
`init()` were not compacted correctly, so `--u 3 -p 0x700` arrived as `-p 3`. Driver options now go first,
and the option parser is strict, so a mangled command line fails loudly instead of starting on a wrong port.

The DDK does not call `fini()` on SIGTERM, so the scripts stop the driver by the process id it writes and
clean up after it. Both findings are written down in `docs/decisions/0003-qnx-glue-port-discovery.md`.

## Accomplishments that I'm proud of

The whole protocol layer, including every error path, is tested on any Linux machine without QNX. On QNX
every claim is backed by a committed transcript that anyone can read, and the scripts that produce them
put back every EEPROM byte they change. The driver runs as an ordinary user with three abilities left.

## What I learned

Most of a DDK driver is not QNX code. Keeping the hardware behind three function pointers made the QNX glue
one small file, and the part that is hard to get right, the protocol and its error paths, could be tested
on any Linux machine.

## What's next

Intel ICH and i801 controllers (QEMU `q35` and many x86 boards) use a very similar register block. Support
for them, reading the port base from the PCI API again on a newer SDP, and interrupt-driven completion are
the next steps.

## Limitations

- Tested only on QEMU `pc` (PIIX4) with the QNX 8.0 x86_64 quick-start image. ICH and i801 are not claimed.
- Polling with a bounded retry count, no interrupts.
- No timing figures, because the QNX license does not allow publishing benchmark results.
- I2C transfers with no SMBus equivalent are rejected, not emulated.
- QEMU's EEPROMs start filled with zeros, so there is no real memory-module data to decode.

## How it meets the judging criteria

**Technological Implementation.** A complete driver on the official QNX I2C DDK for a real Intel
controller, recorded on QNX 8.0: 14/14 end-to-end steps and 9/9 robustness steps passed, including a
driver killed with SIGKILL and restarted.

**Design.** A portable protocol core behind three function pointers, one glue file for the DDK, named
errors for every controller status, and design decisions written down in `docs/decisions/`.

**Potential Impact.** Everyone running QNX 8.0 in QEMU gets an I2C bus with 8 devices on it, so I2C and
SMBus client code can be written and tested before any board arrives. The tutorial shows how to write the
next DDK driver.

**Innovation.** The stock QNX image cannot reach a device that is already in every QEMU `pc` machine. This
driver makes it usable as an ordinary `/dev/i2c0` and drops root after start-up.
<!-- huraian akhir -->

## Built with

qnx, qnx-sdp-8.0, qnx-i2c-ddk, qemu, c, clang, python, github-actions

## Build and run (form field: QNX version, target, toolchain)

```text
QNX SDP 8.0. Target: the QNX quick-start target image (QSTI) for x86_64, QNX 8.0.0, running in QEMU pc.
Toolchain: the target's native clang, built on the target with scripts/build-qnx.sh; Makefile.qnx builds the
same programs with qcc -Vgcc_ntox86_64 from a host SDP (provided, not the tested path). Needs 4 files from
your own SDP 8.0 on the target: usr/include/hw/i2c.h, usr/include/pci/, x86_64/lib/libi2c-master.a,
x86_64/lib/libpci.so. Steps: git clone https://github.com/aimanmalib/qnx-smbus, send the source to the
target with git archive, run QNX_SDK=<sdk folder> sh scripts/build-qnx.sh, start
sudo build/qnx/smb-piix4 -p 0x700 -U <uid>:<gid> --u 0, then build/qnx/smbus-tool scan.
The README section "Build and run" and docs/tutorial.md list every command.
```

## How it meets the main technology requirement (form field, with files)

```text
It is a QNX 8.0 driver built with the QNX I2C Driver Development Kit (libi2c-master) and run on QNX SDP 8.0
(QSTI x86_64 in QEMU pc), built on the target with its native clang. QNX-specific files: src/qnx/smb_piix4.c
(i2c_master_getfuncs, ThreadCtl, mmap_device_io, in8/out8), src/qnx/smb_qnx.c (PCI server API),
src/qnx/smb_priv.c (procmgr_ability, non-root driver), tools/smbt_io.c (hw/i2c.h devctl client).
Recorded runs on the target are in results/qnx/, each starting with "target: qnx-target (QNX 8.0.0 x86pc)".
```

## Questions on the form that only I answer

- Financial or Preferential Support from the sponsor: my own answer, in my own words.
- The survey questions and eligibility checkboxes: my own answers.
- Submit: I press it myself.
