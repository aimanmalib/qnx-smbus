# 0004 — smbus-tool and the on-target end-to-end check

Status: accepted

## Context

The driver exposes the standard QNX I2C DDK devctl interface (`hw/i2c.h`).
Users need a client to exercise it, and the project needs a repeatable test
on a real QNX 8.0 target that proves the driver works end to end.

## Decision

- `tools/smbus-tool.c` uses only public devctls: `DCMD_I2C_DRIVER_INFO`,
  `DCMD_I2C_SEND`, `DCMD_I2C_RECV`, `DCMD_I2C_SENDRECV`, `DCMD_I2C_STATUS`,
  `DCMD_I2C_BUS_RESET`. It works with any DDK master driver, not only ours.
- Each devctl message is its own struct (header immediately followed by the
  data bytes); a union of headers would misplace the data for SEND/RECV.
- `scan` probes 0x03-0x77 with SMBus read-byte (receive only). A failure is
  classified through `DCMD_I2C_STATUS`: NACK = no device (`--`), anything
  else = `EE`, so bus faults are never shown as empty addresses.
- `read`/`write` use read-byte-data / write-byte-data one offset at a time:
  the PIIX4 has no I2C-level multi-byte reads (ADR 0002), and byte-data is
  what 24C02-class EEPROMs and SPD devices accept.
- A real EEPROM NACKs while it programs a byte, so writes retry on NACK a
  bounded number of times (`SMB_CFG_TOOL_WRITE_RETRIES`). Other errors fail
  at once.
- Argument parsing and all text formatting live in `src/core/smbt_fmt.c`
  (no QNX headers) and are covered by host unit tests; reserved addresses
  (0x00-0x02, 0x78-0x7f) are refused as usage errors.
- `scripts/e2e-qnx.sh` runs on the target, prints one PASS/FAIL line per
  step, saves the EEPROM bytes it overwrites and restores them before
  stopping the driver by its recorded pid. Start/stop live in
  `scripts/qnx-driver.sh`, shared with the first-light script.

## Consequences

- Results: `results/qnx/s3-e2e.txt` (QNX 8.0.0, QEMU `pc`).
- Data written to the QEMU SPD EEPROMs survives a driver restart because it
  lives in the device, which is what the persistence step shows.
