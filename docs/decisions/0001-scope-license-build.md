# 0001 — Scope, licence and build model

Status: accepted

## Context

QNX 8.0 running in QEMU's default `pc` machine sees an Intel PIIX4 power-management / SMBus
function (PCI `8086:7113`), but no QNX driver for it ships with the SDP or the QNX quick-start
image, so there is no `/dev/i2c*` to talk to the SMBus devices QEMU provides (eight EEPROMs at
`0x50`–`0x57`).

## Decision

1. **Scope.** One SMBus host-controller driver for the PIIX4, built with the QNX I2C Driver
   Development Kit (`libi2c-master`, `i2c_master_getfuncs`), plus a small client tool. The
   protocol logic lives in `src/core/` with no QNX headers so it can be unit-tested on any host
   against a register simulator; the QNX-specific glue lives in `src/qnx/` and `tools/`.
   Intel ICH/i801 controllers share the register layout but are out of scope and untested.
2. **Licence.** Apache-2.0 for everything in this repository.
3. **No QNX SDP files in the repository.** Headers and libraries from the QNX SDP (`hw/i2c.h`,
   `pci/*.h`, `libi2c-master.a`, `libpci.so`, …) are proprietary. They are never committed;
   builders point the build at their own SDP installation.
4. **No GPL code.** Existing open-source PIIX4 drivers and emulators are GPL-licensed. They were
   not copied; the register model and the driver were written from the Intel 82371AB datasheet
   and the SMBus specification.
5. **No timing figures.** QNX asks entries not to publish evaluations of QNX's own software
   (forum topic 45882). This repository has no timing figures; any it adds will be for qnx-smbus's
   own code. The project reports functional results only (devices found, data read back, error codes), never
   measured durations or bus speeds.
6. **Two build paths.** The verified path compiles natively on a QNX 8.0 x86_64 target with the
   on-board `cc` against a copy of the SDP headers and libraries. A `qcc` makefile for building
   from a host SDP installation is provided and documented as untested. Host CI runs only the
   portable core tests.

## Consequences

- Anyone can run the core tests without QNX; reproducing the driver needs a QNX SDP 8.0 licence.
- Completion is detected by polling with a bounded retry count (see `src/core/config.h`).
