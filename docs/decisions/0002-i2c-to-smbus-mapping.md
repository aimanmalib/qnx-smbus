# 0002 — Mapping I2C requests onto SMBus, and polling instead of interrupts

Status: accepted

## Context

The QNX I2C Driver Development Kit (`libi2c-master`) hands a master driver generic I2C requests:
"send these bytes to address A (with or without a stop condition)" and "receive N bytes from
address A". The PIIX4 is not a general I2C master. Its host controller can only run the fixed
SMBus transaction types (quick command, send/receive byte, read/write byte data, read/write word
data, block read/write; Intel 82371AB datasheet, SMBus host control register bits 4:2).

## Decision

1. **Exact mapping, no emulation.** `src/core/smbus_i2c.c` translates request shapes that have an
   SMBus equivalent and refuses the rest with `SMB_ERR_UNSUPP` (reported to the client as
   `I2C_STATUS_ERROR`). Faking a raw multi-byte I2C read out of several SMBus transactions would
   change what appears on the wire and could corrupt devices with auto-incrementing registers.

   | I2C request | SMBus transaction |
   |---|---|
   | send 0 bytes | quick command (write) |
   | send 1 byte, stop | send byte |
   | send 2 bytes `[cmd, v]` | write byte data |
   | send 3 bytes `[cmd, lo, hi]` | write word data |
   | send 4–33 bytes `[cmd, data…]` | block write (count byte added by the controller) |
   | send 1 byte `[cmd]` without stop, then receive 1 byte | read byte data |
   | send 1 byte `[cmd]` without stop, then receive 2 bytes | read word data (little-endian) |
   | receive 0 bytes | quick command (read) |
   | receive 1 byte | receive byte |
   | anything else | refused (`SMB_ERR_UNSUPP`) |

   The command byte of a send-without-stop is held in the handle and only used by the next receive
   from the same address; a receive from another address or a second send drops it and is refused.
   The DDK's combined send-receive call is served by the same pair.
2. **Block transfers keep SMBus semantics.** A block write puts the byte count on the wire before
   the data. An EEPROM stores that count, so `smbus-tool` writes EEPROM contents with write byte
   data, one byte at a time. A block read whose device-reported count is 0 or above 32 is rejected
   with `SMB_ERR_PROTO`.
3. **Polling, not interrupts.** The driver starts a transaction and reads the host status register
   until the controller reports completion or an error, with a bounded number of status reads
   (`SMB_CFG_POLL_MAX`, overridable per handle). A transaction that never completes is killed
   (`KILL` bit), the latched status is cleared and `SMB_ERR_TIMEOUT` is returned; a host that is
   still busy before a transaction starts is waited for a bounded number of reads, then reset, and
   reported as `SMB_ERR_BUSY` if the reset does not clear it. SMBus transactions are short, the
   PIIX4 SMBus interrupt is routed through SCI/IRQ9 configuration that differs between boards, and
   polling keeps the driver free of interrupt attachment on a shared virtual machine.
4. **Error mapping.** `DEV_ERR` → `I2C_STATUS_NACK`; `BUS_ERR` → `I2C_STATUS_ARBL`; `FAILED`,
   time-out, busy and protocol errors → `I2C_STATUS_ERROR`. The core returns an outcome class
   (`smb_i2c_class`); only the QNX glue knows the `I2C_STATUS_*` values.

## Consequences

- Clients written for SMBus devices (EEPROMs, sensors, SPD) work unchanged through `/dev/i2c<n>`.
- Clients that need raw I2C reads longer than two bytes get a clear error instead of wrong data.
- The behaviour is verified on the host against a register-level PIIX4 model
  (`tests/sim/piix4_sim.c`), including injected faults: stuck busy, hung transaction, bus
  collision, killed transaction and invalid block length.
