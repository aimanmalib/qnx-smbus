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
- Video (134 s, YouTube): https://youtu.be/PqjOhQdwVBw

## About the project

<!-- huraian mula -->
## Inspiration

Every QEMU `pc` machine, including the one behind the QNX 8.0 quick-start image, contains an Intel PIIX4
south bridge with an SMBus host controller (PCI `8086:7113`), and QEMU puts 8 small EEPROMs on that bus.
QNX ships no driver for it, so the stock image has no `/dev/i2c*`. Sensor readers, tools for EEPROMs and
board-identification code all need real hardware first. The QNX I2C Driver
Development Kit is the official way to write the missing driver, but its documentation shows only a stub
and a Raspberry Pi 4 example. I wanted a complete DDK driver for a controller every QEMU user already has.

## What it does

`smb-piix4` is a QNX I2C DDK driver for the PIIX4 SMBus controller. Start it and `/dev/i2c0` appears; any
QNX program can then use the standard `hw/i2c.h` devctl API. `smbus-tool` is the client: `scan`, `read`,
`write`, `dump`, `eeprom-write` with read-back, and `loop`, which counts any byte that changes.
`ipmi-id`, `ipmi` and `edid` (a BMC over SSIF, a display EDID) are tested on the host only.

PIIX4 speaks SMBus, not raw I2C. Every I2C request with an SMBus equivalent (quick, byte, byte-data,
word-data, block) is mapped onto it; anything else is refused with `I2C_STATUS_ERROR` and a log line
instead of being faked. No acknowledge becomes `I2C_STATUS_NACK`, a collision `I2C_STATUS_ARBL`, and a
controller busy past a bounded retry count is reset with the KILL bit, so a stuck bus is an error, not an
endless loop. After start-up, `-U uid:gid` keeps only three abilities and switches to an ordinary user.

Recorded runs on QNX 8.0 x86_64 in QEMU:

- First light: 0x50 to 0x57 read, and 0x30 gives a clean "no device acknowledged".
- End to end: the scan finds exactly 8 devices, files are written and read back, the data survives a
  driver restart, and every changed byte is put back. 14/14 steps passed.
- Robustness: the driver runs as uid 1000, 2 clients at once get no mixed data, a killed client does not
  disturb the driver, and a driver killed with `SIGKILL` makes the client stop with an error instead of
  hanging. 9/9 steps passed.

## How I built it

`src/core/` is portable C11 with no QNX headers: the SMBus protocol, the I2C to SMBus mapping, error
handling and option parsing. It reaches hardware only through three function pointers (`in8`, `out8`,
`delay_us`). On Linux the core runs against a register model of the controller, written from the Intel
82371AB datasheet and the SMBus 3.1 specification, and a Python `unittest` suite covers every transaction
type, every error path and 8 threads sharing one bus. GitHub Actions runs it on every push.

The QNX side, built on the target with its native clang against `libi2c-master.a` and the PCI server
library:

- `src/qnx/smb_piix4.c`: `libi2c-master` provides `main()` and the resource manager; the file implements
  `i2c_master_getfuncs()`, takes I/O privilege with `ThreadCtl(_NTO_TCTL_IO)`, maps the ports with
  `mmap_device_io()` and uses `in8()`, `out8()` and `nanospin_ns()`.
- `src/qnx/smb_qnx.c`: `pci_device_find()` and `pci_device_attach()` check that `8086:7113` is present
  before any port is touched.
- `src/qnx/smb_priv.c`: `procmgr_ability()` locks everything except `PROCMGR_AID_IO`,
  `PROCMGR_AID_PATHSPACE` and `PROCMGR_AID_PUBLIC_CHANNEL`.
- `results/qnx/`: every run starts with `target: qnx-target (QNX 8.0.0 x86pc)` and its commit; a host
  test fails when a README figure no longer matches its transcript.

## Challenges I ran into

The driver takes the port base as an option and uses the PCI server only to check that `8086:7113` is
present; reading the base from configuration space is not implemented, and `smb_probe()` refuses a wrong
base before start. Driver options go first and the parser is strict. Scripts stop the driver by its
recorded process id. The choices are in `docs/decisions/0003-qnx-glue-port-discovery.md`.

## Accomplishments, lessons and next steps

The protocol layer is tested on any Linux machine; on QNX every claim has a committed transcript, and the
scripts put back every byte they change. Lesson: most of a DDK driver is not QNX code. Next: Intel ICH and i801 controllers (QEMU `q35`), reading the port base from
PCI configuration space, and interrupt-driven completion.

## Limitations

- Tested only on QEMU `pc` (PIIX4) with the QNX 8.0 x86_64 quick-start image. ICH and i801 are not claimed.
- Polling with a bounded retry count, no interrupts.
- QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). This repository
  has no timing figures; any it adds will be for qnx-smbus's own code.
- I2C transfers with no SMBus equivalent are rejected, not emulated.
- QEMU's EEPROMs start filled with zeros, so there is no real memory-module data to decode.

## How it meets the judging criteria

**Technological Implementation.** A complete driver on the official QNX I2C DDK for a real Intel
controller, recorded on QNX 8.0: 14/14 end-to-end steps and 9/9 robustness steps passed, including a
driver killed with `SIGKILL` and restarted.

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
