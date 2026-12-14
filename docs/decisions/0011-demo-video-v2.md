# 0011 — Demo video v2: a client that lives through the kill, and the second device on the host

Status: accepted

## Context

The first video (ADR 0007) killed the driver with no client running, so it showed the device node going
away but not what a program sees. It also had a long quiet stretch around the restart, and it did not show
the SSIF (IPMI) and EDID support at all. The QEMU target used for the take has only the eight EEPROMs on
the bus: no BMC and no display.

## Decisions

- A new take, recorded whole (not spliced onto the old one). Before `kill -9`, `smbus-tool loop 0x50 0x00
  14 0` runs in the background with its output in `loop.log`; after the kill, `cat loop.log` shows the
  client ended by an error, not blocked. After the restart a second client, `smbus-tool loop 0x50 0x00 14 20`,
  reads the same bytes 20 times and prints `0 mismatch(es)`. The rail beside the terminal follows the client
  (`reading`, `stopped: error`, `0 mismatches`) at the times `cast_events.py` finds in the take.
- `video/play.sh` wraps each typed line in braces before running it over SSH, so a trailing `&` puts only
  that command in the background and the SSH line returns.
- The second device is shown as a host clip, because the target has none: the lines after `@host` in
  `video/steps.txt` run `tests.test_ssif` on the build machine, after a `host` prompt, in a frame with a
  dashed border, and the rail says "Host test. Against the register model, not the QNX target." The
  narration says the same. `grep -v '^Ran'` drops unittest's summary line, which carries a duration.
- When a target with a BMC or display on the bus is available, the same scene can be recorded on QNX with
  `smbus-tool ipmi-id` / `smbus-tool edid` in the main take instead; the host clip then goes.
- Narration lines that did not change keep their cached voice files; only the new lines are voiced again.
  The end card is the same as in the first video.
- `video/TERBIT.json` still names the published video; it changes only when the new one is uploaded.

## Consequences

- No quiet stretch of four seconds or more: the kill, restart and second-client lines fill the old gap.
- The film stays under three minutes, and no spoken or shown text has a timing figure (`tests/test_video.py`).
