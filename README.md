<p align="center"><img src="docs/media/logo.svg" width="112" height="112" alt="qnx-smbus logo: a chip hanging off a two-wire bus, labelled 0x50"></p>

<h1 align="center">qnx-smbus</h1>

<p align="center"><img src="https://img.shields.io/badge/licence-Apache--2.0-10151c" alt="Licence: Apache-2.0"> <img src="https://img.shields.io/badge/target-QNX%208.0-e39b5b" alt="Target: QNX 8.0"> <img src="https://img.shields.io/badge/built%20with-QNX%20I2C%20DDK-7cc49a" alt="Built with the QNX I2C Driver Development Kit"></p>

<p align="center"><b>An SMBus driver for QNX 8.0, built with the QNX I2C Driver Development Kit</b> · <i>pemacu SMBus untuk QNX 8.0, dibina dengan DDK I2C</i>
<br>▶︎ <a href="https://youtu.be/-9LnjrhOtAY"><b>Demo video, 2 min 34 s</b></a> · <a href="#see-it-run">Terminal demo</a> · <a href="#build-and-run">Build and run</a> · <a href="docs/tutorial.md">Tutorial</a> · <a href="docs/deck.pdf">Slides (PDF)</a> · <a href="#qnx-connection">QNX connection</a> · <a href="#results-on-qnx-80">Results</a> · <a href="#limits">Limits</a> · <a href="#bahasa-melayu">Bahasa Melayu</a><br>
Built in Malaysia by <a href="https://aimanmalib.com">Aiman Malib</a> · <a href="https://sasateguh.com">Sasa Teguh</a> for the QNX Global Hackathon 2026</p>

Start one driver and the stock QNX 8.0 QEMU image gets a working `/dev/i2c0`: 8 EEPROMs answer at
0x50 to 0x57, data written to them survives a driver restart, and the driver gives up root after start-up.

<p align="center"><img src="docs/media/scan.svg" width="720" alt="Terminal output of smbus-tool scan on QNX 8.0: a 0x03 to 0x77 address table with devices at 0x50 to 0x57, and a PASS line"></p>

## Judges in 2 minutes

1. **See it on QNX.** Open [`results/qnx/s3-e2e.txt`](results/qnx/s3-e2e.txt) and
   [`results/qnx/s4-robust.txt`](results/qnx/s4-robust.txt): recorded runs on QNX 8.0, each with a
   `target:` line near the top built from the target's `uname -s`, `-r` and `-m`, a `source:` line naming the
   commit it was built from, and each step ending in a `PASS` line.
2. **Run the tests without QNX** on any Linux machine with `gcc`, `make` and Python 3:
   `git clone https://github.com/aimanmalib/qnx-smbus && cd qnx-smbus && bash scripts/gerbang-ujian.sh`
3. **Read the driver.** The whole DDK glue is one file, [`src/qnx/smb_piix4.c`](src/qnx/smb_piix4.c); the
   [tutorial](docs/tutorial.md) walks through it.
4. **Run it yourself** on the QNX quick-start QEMU image: [Build and run](#build-and-run).

## Why

Every QEMU `pc` machine, including the one behind the QNX 8.0 quick-start image, contains an Intel PIIX4
south bridge, and that chip has an SMBus host controller (PCI `8086:7113`). QEMU even puts 8 small EEPROMs
on that bus. QNX ships no driver for it, so the stock image has no `/dev/i2c*` at all. Code that talks to
I2C or SMBus parts on QNX, such as sensor readers, memory-chip tools or board-identification code, therefore
cannot be run or tested without real hardware on the desk.

The QNX I2C Driver Development Kit is the official way to write such a driver: its library
`libi2c-master` brings the `main()` function and the resource manager, and a driver only has to fill in a
table of hardware functions. The DDK documentation shows a stub driver and a Raspberry Pi 4 example.
qnx-smbus is a complete DDK driver for a real Intel controller that everyone running QNX in QEMU already
has, with a client tool, host tests and recorded runs on QNX 8.0.

Who would use it: tools that read the SPD data of memory modules (Serial Presence Detect EEPROMs at 0x50
to 0x57) or board-identification EEPROMs; code that talks to a board management controller over SSIF, the
SMBus transport in the IPMI v2.0 specification (`smbus-tool ipmi-id` sends Get Device ID, tested on the
host against a register model); and CI jobs that test I2C client code with no board farm, using the host
tests and the stock QEMU image. Why QNX: the driver is an ordinary process. It runs without root, keeping
three abilities; when it is killed with `SIGKILL` the client stops with an error instead of hanging, and
the driver is restarted ([`results/qnx/s4-robust.txt`](results/qnx/s4-robust.txt): non-root,
driver-kill, driver restarted).

## How it works

1. **The DDK does the QNX side of the device file.** `libi2c-master` creates `/dev/i2c<unit>`, parses the
   generic options and turns each client `devctl()` (`DCMD_I2C_SEND`, `DCMD_I2C_RECV`,
   `DCMD_I2C_SENDRECV`, `DCMD_I2C_DRIVER_INFO`, `DCMD_I2C_BUS_RESET`) into a call into the driver.
2. **The glue fills the function table.** [`src/qnx/smb_piix4.c`](src/qnx/smb_piix4.c) implements
   `i2c_master_getfuncs()`. Its `init()` asks for I/O privilege with `ThreadCtl(_NTO_TCTL_IO)`, checks
   through the PCI server that a `8086:7113` function exists, maps the 16 SMBus ports with
   `mmap_device_io()`, and refuses to start if the register block looks absent.
3. **The core speaks SMBus.** [`src/core/`](src/core/) is portable C11 with no QNX headers. It maps I2C-style
   requests onto SMBus transactions (quick, byte, byte-data, word-data, block), polls the status register
   with a bounded retry count, recovers a stuck controller with the KILL bit and turns hardware status into
   named errors. A mutex keeps one transaction on the bus at a time.
4. **Then it drops root.** With `-U uid:gid` the driver keeps only the three process-manager abilities it
   still needs, locks every other one and switches to an ordinary user. Clients then open `/dev/i2c0`
   without `sudo`.

<p align="center"><img src="docs/media/layers.svg" width="720" alt="Layer diagram: clients call devctl on /dev/i2c0; libi2c-master from the QNX SDP runs the resource manager; src/qnx glue fills i2c_master_getfuncs; src/core speaks SMBus through an in8/out8 interface that reaches either the PIIX4 ports on QNX or a register simulator on the host"></p>

The core reaches hardware only through three function pointers (`in8`, `out8`, `delay_us`). On QNX they
are `in8()`/`out8()` on the mapped ports. On a Linux host they are a register model of the PIIX4
SMBus controller with 8 EEPROMs, written from the Intel datasheet, so the whole protocol layer is tested
without QNX.

### How I2C requests become SMBus transactions

PIIX4 cannot send arbitrary I2C. Every request shape that has an SMBus equivalent is mapped; anything else
fails with `I2C_STATUS_ERROR` and a log line instead of being faked
([ADR 0002](docs/decisions/0002-i2c-to-smbus-mapping.md)).

| Client request | SMBus transaction |
|---|---|
| send 0 bytes, receive 0 bytes | quick command (write, read) |
| send 1 byte | send byte |
| send 2 bytes | write byte data |
| send 3 bytes | write word data |
| send 4 to 33 bytes | block write |
| send 1 byte + receive 1 or 2 bytes (`SENDRECV`) | read byte data, read word data |
| receive 1 byte | receive byte |

| Controller status | Status returned to the client |
|---|---|
| device error (no acknowledge) | `I2C_STATUS_NACK` |
| bus collision | `I2C_STATUS_ARBL` |
| failed, or no completion within the retry budget | KILL, clear status, `I2C_STATUS_ERROR` |

## See it run

These are cut from the recorded runs in [`results/qnx/`](results/qnx/). Each file names the commit it
was built from on a `source:` line; `s2`, `s3` and `s4` also have a `target:` line near the top, built from
the target's `uname -s`, `-r` and `-m`, and `s5-libsecpol.txt` starts with the target's `uname -a`.

A client loops over 0x50 while the driver gets `SIGKILL`. The client stops with an error instead of
hanging; the restarted driver serves the same bytes.

<p align="center"><img src="docs/media/driver-kill.svg" width="720" alt="Terminal output: kill -9 of the driver, the looping client ends with No such process, /dev/i2c0 disappears, the driver is restarted and reads return the same data"></p>

Started with `-U 1000:1000`, the driver runs as uid 1000, `setuid(0)` is refused, and only `io`,
`pathspace` and `public_channel` stay allowed.

<p align="center"><img src="docs/media/non-root.svg" width="720" alt="Terminal output of pidin user and pidin abilities for the driver: uid 1000, only pathspace, io and public_channel allowed, every other ability locked"></p>

The pictures are rendered from the transcripts by `python3 scripts/media.py`; a host test fails when a
picture no longer matches its transcript.

## QNX connection

| QNX part | Where it is used |
|---|---|
| I2C DDK `libi2c-master`, `i2c_master_getfuncs()`, `I2C_ADD_FUNC` | [`src/qnx/smb_piix4.c`](src/qnx/smb_piix4.c) |
| `hw/i2c.h` devctl API (`DCMD_I2C_*`, `i2c_send_t`, `i2c_recv_t`, `i2c_sendrecv_t`) | [`tools/smbt_io.c`](tools/smbt_io.c), [`tools/i2c-probe.c`](tools/i2c-probe.c) |
| `ThreadCtl(_NTO_TCTL_IO)`, `mmap_device_io()`, `in8()`, `out8()`, `nanospin_ns()` | [`src/qnx/smb_piix4.c`](src/qnx/smb_piix4.c) |
| PCI server API `pci/pci.h` (`pci_device_find`, `pci_device_attach`) | [`src/qnx/smb_qnx.c`](src/qnx/smb_qnx.c) |
| `procmgr_ability()` with `PROCMGR_AID_IO`, `PATHSPACE`, `PUBLIC_CHANNEL` locked in | [`src/qnx/smb_priv.c`](src/qnx/smb_priv.c) |
| `pidin`, `pci-tool` on the target | [`scripts/s2-first-light.sh`](scripts/s2-first-light.sh), [`scripts/robust-qnx.sh`](scripts/robust-qnx.sh) |

Design decisions, including what did not work on QNX and why, are in [`docs/decisions/`](docs/decisions/):
[0003](docs/decisions/0003-qnx-glue-port-discovery.md) covers port discovery and the DDK option order,
[0005](docs/decisions/0005-non-root-abilities.md) the ability set.

## Results on QNX 8.0

All runs: QNX 8.0.0 x86_64 in QEMU `pc`, native build on the target. Functional results only.

| Run | File | Result |
|---|---|---|
| First light: `/dev/i2c0` appears, `DCMD_I2C_DRIVER_INFO`, a read from each of 0x50 to 0x57, NACK at 0x30 | [`s2-first-light.txt`](results/qnx/s2-first-light.txt) | driver stopped, node removed |
| End to end: info, scan finds exactly 8 devices, write a string and read it back, `eeprom-write` a binary file with verify, restart the driver and read the data again, NACK at 0x30, reserved address refused, restore | [`s3-e2e.txt`](results/qnx/s3-e2e.txt) | 14/14 steps passed |
| Robustness: non-root driver, 2 clients at once with no mixed data, a client killed mid-loop, the driver killed mid-loop and restarted, restore | [`s4-robust.txt`](results/qnx/s4-robust.txt) | 9/9 steps passed |

## Build and run

You need QNX SDP 8.0 (for 4 files from it) and a QNX 8.0 x86_64 target in QEMU, such as the QNX
quick-start image. The examples use `qnx-target` as the SSH name of that target.

### Quick start

1. Copy these files from your SDP 8.0 installation into one folder on the target, keeping the paths, for
   example `~/qnx-smbus/sdk/`:
   `usr/include/hw/i2c.h`, `usr/include/pci/` (the whole folder), `x86_64/lib/libi2c-master.a`,
   `x86_64/lib/libpci.so`. They are not in this repository because they belong to the QNX SDP.
2. Send the source and build it on the target with its own `cc` (clang on the quick-start image):

   ```sh
   git archive HEAD | ssh qnx-target 'mkdir -p qnx-smbus/src && tar -x -C qnx-smbus/src'
   ssh qnx-target
   cd qnx-smbus/src
   QNX_SDK=$HOME/qnx-smbus/sdk sh scripts/build-qnx.sh
   ```

3. Start the driver (root is needed only for start-up), then use the bus as your own user:

   ```sh
   ls /dev/i2c0                      # No such file or directory
   sudo build/qnx/smb-piix4 -p 0x700 -w ./smb-piix4.pid -U "$(id -u):$(id -g)" --u 0 &
   build/qnx/smbus-tool scan
   build/qnx/smbus-tool write 0x50 0x00 -s hello
   build/qnx/smbus-tool read 0x50 0x00 16
   sudo kill "$(cat smb-piix4.pid)"
   ```

Driver options go before the DDK option `--u` ([ADR 0003](docs/decisions/0003-qnx-glue-port-discovery.md)).
`-p` is the SMBus I/O base: 0x700 on QEMU `pc`; on other boards it is PCI configuration register 0x90 of
the `8086:7113` function. An unknown or missing option makes `smb-piix4` print its option list and exit.

### smbus-tool

| Command | What it does |
|---|---|
| `info` | `DCMD_I2C_DRIVER_INFO`: speed mode, address mode, capabilities |
| `scan` | read-byte at every address 0x03 to 0x77, printed as a table |
| `read <addr> <off> [n]` | read `n` bytes from offset `off` (`-x` prints plain hex) |
| `write <addr> <off> <byte>...` or `-s <text>` | write bytes or a string |
| `dump <addr>` | all 256 bytes of a device, for example one of the EEPROMs |
| `eeprom-write <addr> <file> [off]` | write a file byte by byte, then read it back and compare |
| `loop <addr> <off> <n> <count>` | read the same bytes repeatedly and count any that change |
| `bus-reset` | `DCMD_I2C_BUS_RESET` |

Exit status is 0 on success, 1 on a transfer or I/O error and 2 on a usage error. `-d /dev/i2cN` selects
another unit.

### Reproduce the recorded runs

`scripts/e2e-qnx.sh` and `scripts/robust-qnx.sh` run on the target, start and stop the driver by its
recorded process id, put back every byte they change on the EEPROMs, and write the transcripts in `results/qnx/`.

### Build with qcc from a host SDP

[`Makefile.qnx`](Makefile.qnx) builds the same three programs with `qcc -Vgcc_ntox86_64` after you source
`qnxsdp-env.sh`. It is provided for convenience; the tested path is the native build above.

## Tests

```sh
bash scripts/gerbang-ujian.sh
```

The gate checks shell syntax, refuses any tracked QNX SDP file, builds the core and the register simulator
with `-Wall -Wextra -Werror` into one shared library, and runs the Python `unittest` suite against it
through `ctypes`. The tests cover every transaction type, the I2C to SMBus mapping, each error path
(no acknowledge, collision, a controller that stays busy, a block length the device lies about), option
parsing, the `smbus-tool` formatting code, the README figures, and a threaded test that makes 2 and 8
threads share one bus and checks that register accesses of different transactions never interleave.
GitHub Actions runs the same gate on Ubuntu. No QNX target is used in CI.

## Limits

- Tested only on QEMU `pc` (PIIX4). Intel ICH and i801 controllers (QEMU `q35`, many x86 boards) use a very
  similar register block, but the driver does not claim them and they are untested.
- Polling, no interrupts. SMBus runs at 100 kHz standard mode, and the controller is polled with a bounded
  retry count, so a stuck bus becomes an error, never an endless loop.
- QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). This repository
  has no timing figures; any it adds will be for qnx-smbus's own code.
- I2C transfers with no SMBus equivalent (for example a 3-byte read without a command byte) are rejected,
  not emulated.
- The port base is a required option (`-p`). The driver uses the PCI server only to check that `8086:7113`
  is present; reading the base from configuration space is not implemented.
- `smbus-tool ipmi-id`, `ipmi` and `edid` (a BMC over SSIF, a display EDID) are tested on the host only,
  against the register model; the stock QEMU `pc` line used here has no such devices.
- QEMU's EEPROMs start filled with zeros, so there is no real memory-module data to decode.

## Third-party code

None. The QNX SDP files the build needs are not included (see [`NOTICE`](NOTICE)). The PIIX4 register
model and the driver were written from the Intel 82371AB datasheet and the SMBus 3.1 specification;
no code from other drivers or emulators was copied.

## Bahasa Melayu

qnx-smbus ialah pemacu SMBus untuk QNX 8.0 yang dibina dengan DDK I2C rasmi QNX. Ia memacu pengawal
SMBus Intel PIIX4 yang ada dalam setiap mesin QEMU `pc`, jadi imej QEMU QNX biasa mendapat `/dev/i2c0`.
Alat `smbus-tool` mengimbas bas, membaca dan menulis 8 cip memori (EEPROMs) di alamat 0x50 hingga 0x57. Pemacu
melepaskan hak root selepas bermula. Dokumentasi penuh dalam bahasa Inggeris.

## Work with Sasa Teguh

I built this project. I run [Sasa Teguh](https://sasateguh.com), a studio in Malaysia that builds websites found on Google and in AI answers, and sets up systems like this one for businesses.

[Book a call](https://sasateguh.com/book) · hello@sasateguh.com · [More from Sasa Teguh](https://github.com/sasateguh)

## License

Apache License 2.0. See [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE).
