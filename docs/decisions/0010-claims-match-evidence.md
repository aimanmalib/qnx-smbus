# 0010: Every sentence in the docs matches a committed file

Status: accepted

## Context

A review of the submission found sentences that the repository did not back up:

- The README said each run in `results/qnx/` starts with the target's `uname` line. The run files carry a
  `target:` line near the top that the scripts build from `uname -s`, `-r` and `-m`, which is not the same thing.
- The build links `libsecpol` with no word on why, while the driver never calls a secpol function.
- Several texts described how QNX software behaved, and the licence notes paraphrased the rules loosely.
- `smbus-tool ipmi-id`, `ipmi` and `edid` (ADR 0009) were not mentioned at all, so a reader could not tell
  where they had been tested.

## Decisions

1. **Run headers.** README describes the header as it is: a `target:` line from `uname -s/-r/-m` plus the
   commit. New evidence files that need the full line start with raw `uname -a` output.
2. **libsecpol stays linked and is explained.** `results/qnx/s5-libsecpol.txt` was recorded on the QNX 8.0
   target: its first line is raw `uname -a`, then `nm` shows that the DDK's own `libi2c-master.a` calls
   `secpol_open`, `secpol_resmgr_attach`, `secpol_transition_type` and `secpol_close`, and `readelf -d`
   shows `smb-piix4` needs `libsecpol.so.1`. `src/` has no secpol call and no policy ships here. Dropping
   the library would leave those symbols undefined, so the link command is unchanged; the comments in
   `scripts/build-qnx.sh`, `Makefile.qnx` and `docs/tutorial.md` say why it is there.
3. **Say what the driver does, not how other software behaves.** The port base is an option; the driver
   uses the PCI server only to check that `8086:7113` is present, and reading the base from configuration
   space is not implemented (README Limits, form text, ADR 0003).
4. **Timing.** QNX asks entries not to publish evaluations of QNX's own software (forum topic 45882). This
   repository has no timing figures; any it adds will be for qnx-smbus's own code (README, form text,
   ADR 0001, ADR 0007).
5. **IPMI and EDID are marked host-only** in README Limits and the form text until a recorded QNX run of
   `scripts/second-device-qnx.sh` passes; the stock QEMU `pc` line used for the runs has no BMC or display.

## Consequences

- A reviewer can check each claim against one file. Earlier wording stays in git history.
- When a QNX run with the extra devices passes, the README Limits line for IPMI and EDID changes with it.
