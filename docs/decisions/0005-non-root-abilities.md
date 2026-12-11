# 0005 — Run without root after start-up; one transaction at a time

Status: accepted

## Context

Port I/O (`ThreadCtl(_NTO_TCTL_IO)`), `mmap_device_io()` and attaching to
the PCI function need root at start-up. A driver that keeps root for its
whole life turns any bug in its message handling into a root compromise.
QNX lets a process keep chosen *abilities* while running as an ordinary
user (`procmgr_ability()`).

Several clients may open `/dev/i2c0` at once, and an SMBus transaction is a
sequence of register accesses that must not interleave with another one.

## Decision

- New option `-U <uid>:<gid>` (numeric, both non-zero; parsed in
  `src/core/smb_opts.c`, unit-tested on the host). At the end of `init()`,
  after the ports are mapped and the PCI function attached,
  `src/qnx/smb_priv.c`:
  1. allows and locks, for the non-root domain, only `PROCMGR_AID_IO`
     (port I/O), `PROCMGR_AID_PATHSPACE` (the DDK registers `/dev/i2c<unit>`
     after `init()` returns) and `PROCMGR_AID_PUBLIC_CHANNEL` (the resource
     manager channel);
  2. `setgroups(0)`, `setgid()`, `setuid()`;
  3. denies and locks every other ability for root and non-root
     (`PROCMGR_AID_EOL` with `PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK`);
  4. checks that `setuid(0)` now fails, and refuses to run otherwise.
- The `/dev/i2c0` node then belongs to that user (mode 0660), so clients
  run as the same user without sudo.
- The transaction mutex moved from the QNX glue into the portable core
  (`src/core/smbus_bus.c`): send, receive, combined write-then-read
  (`smb_i2c_xfer`, also moved to the core) and bus reset each hold it for the
  whole transaction. Host test `tests/test_bus_threads.py` runs 2 and 8 C
  threads on the register simulator behind a wrapper that counts register
  accesses starting while another thread is inside one; with the mutex the
  count and the number of wrong reads are zero. Control run with the mutex
  calls removed (not committed): 2 threads x 2000 transactions gave 30590
  overlapping accesses and 1191 wrong reads.
- `smbus-tool loop <addr> <off> <n> <count>` re-reads the same bytes on one
  descriptor and compares each read with the first; it ends with an error
  message (not a hang) when the driver goes away.

## Measured on QNX 8.0 (`results/qnx/s4-robust.txt`)

- `pidin user`: uid/euid/suid 1000; `pidin abilities`: `io`, `pathspace`,
  `public_channel` allowed and locked, all others locked off.
- The libi2c-master resource manager runs one thread (`pidin`), so DDK
  callbacks are already serialised; the core mutex keeps the guarantee if a
  future DDK version uses a thread pool.
- Two clients looping on different EEPROMs saw only their own data; a
  client killed mid-loop left the driver serving others; a driver killed
  with SIGKILL ended the looping client with `No such process`, the node
  disappeared, and a restarted driver served the same data.

## Consequences

- A split write (no stop) followed by a separate receive is two devctls; another
  client can run in between. Clients that need write-then-read use
  `DCMD_I2C_SENDRECV`, which is one locked transaction (as `smbus-tool`
  does). The DDK header has no client lock devctl.
- `-U` takes numeric ids only (no user database lookup in the driver).
- SIGKILL skips the DDK `fini()`, so the pid file stays; the scripts remove
  it. The next start resets a controller left busy mid-transaction.
