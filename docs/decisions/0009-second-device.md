# 0009 — A second device on the bus: an IPMI BMC over SSIF, an EDID display as fallback

Status: accepted

## Context

Every recorded run so far talks to the eight SPD EEPROMs that QEMU's `pc` machine puts at 0x50-0x57.
They all speak the same register-pointer protocol, so the runs show one kind of device only. A driver for
an SMBus controller is worth more when a device with a different protocol works through it unchanged.

QEMU decides which devices sit on the PIIX4 bus:

- `tmp105`, the usual temperature sensor for such a demo, is not built into Ubuntu's QEMU 10.2.1 package:
  `-device tmp105,address=0x48` stops with `'tmp105' is not a valid device model name`. Its `-device help`
  lists three devices for an `i2c-bus`: `i2c-ddc`, `i2c-echo` and `smbus-ipmi`.
- `i2c-echo` needs to become bus master, which a PIIX4 cannot let a slave do.
- `smbus-ipmi` (with `ipmi-bmc-sim`) and `i2c-ddc` are accepted and appear under the `8086:7113` bus next
  to the EEPROMs.
- Neither can be hot-plugged (`does not support hotplugging`): they must be on the QEMU command line, so
  the guest has to boot with them.

## Decisions

- **Main device: a BMC on SSIF at 0x10.** SSIF is the SMBus System Interface of IPMI 2.0 (chapter 12): a
  request is an SMBus block write to command 0x02 holding `netfn << 2 | lun`, `cmd` and data; the response
  is read on command 0x03. `smbus-tool ipmi-id` sends Get Device ID (IPMI 2.0 section 20.1) and decodes
  device ID, firmware and IPMI version, manufacturer and product ID. The manufacturer and product ID are
  set on the QEMU command line, so the output proves the round trip.
  QEMU flags: `-device ipmi-bmc-sim,id=bmc0,mfg_id=0x1234,product_id=0x5678,fwrev1=1,fwrev2=0x10`
  `-device smbus-ipmi,bmc=bmc0,address=0x10`.
- **Fallback: an EDID display at 0x58** (`-device i2c-ddc,address=0x58`; its default 0x50 is taken by an
  EEPROM). `smbus-tool edid` reads the 128-byte block with read-byte-data and decodes the VESA EDID 1.3
  header, manufacturer letters, product code, preferred mode and checksum.
- **The driver is not changed.** The tool uses the driver's existing I2C-to-SMBus mapping (ADR 0002):
  a send of 4..33 bytes becomes a block write, a one-byte command followed by a one-byte receive becomes
  read-byte-data, and a one-byte receive becomes read-byte. So:
  - the request is padded to three message bytes when it has fewer (Get Device ID has no data: `0x18 0x01`
    plus one `0x00`). A BMC may refuse the extra byte with completion code 0xC7; `smbus-tool ipmi` then
    sends any request with data, which needs no pad, and `scripts/second-device-qnx.sh` falls back to
    Get Channel Info;
  - the response is read as read-byte-data on 0x03 (the byte count) followed by that many read-bytes,
    because the DDK's I2C interface has no SMBus block read. Whether QEMU's BMC continues the response on
    plain read-bytes is the one assumption only a run on QNX can confirm; the EDID display is the fallback
    if it does not;
  - a NACK on the request or on the response means "not ready": retried `SSIF_CFG_RETRIES` times with
    `SSIF_CFG_RETRY_DELAY_US` between tries (`src/core/ssif.h`). Completion code 0xC0 (node busy) sends
    the request again within the same budget. Any other completion code is printed, not hidden.
- `src/core/ssif.c` builds and parses the messages and decodes Get Device ID and EDID with no I/O. The
  tool supplies the four bus operations through `struct ssif_io` (devctl on the target). It is a tool-only
  module: `scripts/build-qnx.sh` and `Makefile.qnx` build the driver without it, from the same files as
  before.
- Host tests (`tests/test_ssif.py`) run the same code against a BMC and a display added to the PIIX4
  simulator (`tests/sim/bus_devs.c`), written from the IPMI 2.0 and VESA EDID 1.3 specifications. The
  SSIF exchange goes through `smb_i2c_*`, the mapping the QNX driver uses.
- `scripts/e2e-qnx.sh` now checks that 0x50-0x57 all answer the scan, instead of exactly eight devices,
  and lists any others. The earlier record `results/qnx/s3-e2e.txt` stays as it was recorded.
- `scripts/second-device-qnx.sh` records the run on QNX. With neither device on the bus it prints
  `SKIP second-device: not on the QEMU command line` and exits 3, so a missing device is never reported as
  a pass.

## Consequences

- The README claims a second device only after a recorded run on QNX 8.0 in `results/qnx/`.
- A board with a real BMC on SSIF can use `smbus-tool ipmi` as is; its address may differ from 0x10.
- To undo: remove `src/core/ssif.*`, `tools/smbt_ipmi.*`, `tests/sim/bus_devs.*`, `tests/test_ssif.py`,
  `scripts/second-device-qnx.sh`, the three commands in `tools/smbus-tool.c`, the attach hook in
  `tests/sim/piix4_sim.c` and the build lines; the driver needs no change.
