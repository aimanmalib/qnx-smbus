# 0003 — QNX glue: port discovery, option order, combined transfers

Status: accepted (first light on QNX 8.0, see `results/qnx/s2-first-light.txt`)

## Context

The driver is a QNX I2C DDK driver: `libi2c-master.a` provides `main()` and
the resource manager for `/dev/i2c<unit>`; `src/qnx/smb_piix4.c` fills the
function table in `i2c_master_getfuncs()`. Three questions came up when the
glue first ran on a QNX 8.0 x86_64 target in QEMU (`pc` machine):

1. Where the SMBus I/O base comes from. On PIIX4 it is PCI configuration
   register 0x90 (SMBBA) of function `8086:7113`.
2. How driver options reach `init()`.
3. How a write-then-read (`DCMD_I2C_SENDRECV`) reaches an SMBus controller
   that always ends a transaction with a stop condition.

## Decisions

**Port base is an explicit option (`-p`), PCI is a presence check.**
`pci_device_find()` and `pci_device_attach()` through the PCI server work on
the target and are used: the driver refuses to start when `8086:7113` is not
present (override with `-f` for boards without a PCI server). Reading the
configuration space with `pci_device_cfg_rd32()` from a client program
crashed on the tested image (SIGSEGV inside the library, as root, with or
without `PCI_HW_MODULE` set), so the driver does not read SMBBA itself.
Instead `-p <port>` is required, must be 16-byte aligned, and the register
block is sanity-checked (`smb_probe()`: a floating bus that reads all 0xFF is
rejected) before `/dev/i2c<unit>` is created. On QEMU `pc` the base is 0x700;
on real boards `pci-tool -v` shows it. Reading SMBBA through the PCI API is
the first thing to retry on a newer SDP.

**Driver options go first.** The DDK consumes its generic options (`--u`,
`--b`) before calling `init()`. When a generic option came first on the
command line, the argument vector handed to `init()` was not compacted
correctly (`--u 3 -p 0x700` reached `init()` as `-p 3`). With driver options
first (`-p 0x700 -v --u 0`) `init()` receives exactly its own options. The
parser (`src/core/smb_opts.c`) is strict, so a mangled vector fails loudly
instead of starting on a wrong port.

**Combined transfers through `xfer`.** The driver reports
`I2C_CAPS_FORCE_STOP` and implements `xfer()`, which turns a one-byte write
followed by a read into one SMBus read-byte-data or read-word-data
transaction (mapping in ADR 0002). `send(stop=0)` + `recv()` keeps working for
frameworks that do not use `xfer()`.

**One transaction at a time.** A mutex in the glue serialises every
send/recv/xfer/bus_reset, because the core keeps the pending command byte of a
split write-then-read in the device handle.

**Stopping.** The driver writes its pid with `-w <file>`; scripts stop it by
that pid. The DDK does not call `fini()` on SIGTERM, so the script removes
the pid file.

## Consequences

- One extra step for users (`-p`), documented with the QEMU default.
- `-f` exists for non-PCI boards; with it, `smb_probe()` is the only guard.
