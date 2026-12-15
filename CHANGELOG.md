# Changelog

## 1.0.0 - 2026-12-15

- Slides: `docs/deck.pdf` (8 slides, built from `deck/kandungan.json`), linked from the README header.
- `smb-piix4`: QNX 8.0 I2C DDK driver for the Intel PIIX4 SMBus controller (`8086:7113`), creating
  `/dev/i2c<unit>`; PCI presence check, port sanity check, bounded polling with KILL recovery.
- `-U uid:gid`: run without root after start-up, keeping only the `io`, `pathspace` and `public_channel`
  abilities.
- `smbus-tool`: `info`, `scan`, `read`, `write`, `dump`, `eeprom-write`, `loop`, `bus-reset`.
- `smbus-tool ipmi-id`, `ipmi` and `edid`: a second kind of device through the unchanged driver - IPMI over
  SSIF to a BMC and an EDID display (`src/core/ssif.c`, ADR 0009), host-tested against both devices added to
  the simulator; `scripts/second-device-qnx.sh` records the run on QNX, and `scripts/e2e-qnx.sh` accepts other
  devices next to the EEPROMs.
- Host tests: portable protocol core against a PIIX4 register simulator, including a threaded test.
- Submission gallery: eight 3:2 PNGs from the recorded runs (`docs/gallery/devpost/`) and the form sheet
  `docs/hantar/BORANG.md` with their captions.
- Recorded runs on QNX 8.0 in `results/qnx/`; README, tutorial and layer diagram.
- README header and the form text link the demo video (`https://youtu.be/PqjOhQdwVBw`); the form's video
  length and the README "2 min 14 s" are tested against `video/JANA.json`; the header keeps its "Terminal demo" link,
  and every other time figure in the form text still fails the test.
- Form text "About the project" cut to under 900 words: overlapping sections merged, every recorded step count,
  QNX call, credit, limitation and judging-criteria paragraph kept; signal names written as code.
- Docs say only what the repository shows: run headers described as the `target:` line they are, why
  `libsecpol` is linked (`results/qnx/s5-libsecpol.txt`, `nm` on the target), the PCI and timing notes reworded
  to what the driver does (forum topic 45882), and `ipmi-id` / `ipmi` / `edid` marked host-tested (ADR 0010).
- Run headers described file by file (`s2`-`s4` have a `target:` line, `s5` starts with `uname -a`, all
  have `source:`); ADR 0003 says what the stop script does.
- Form sheets hold only form text (owner-answer notes and internal-check mentions removed); the README video
  link is tested against `video/TERBIT.json`, the published video; the form says `s2`-`s4` have a `target:` line
  near the top and `s5` starts with `uname -a`.
- README header, form text and `video/TERBIT.json` now name the second demo video (`https://youtu.be/-9LnjrhOtAY`,
  2 min 34 s): a client reads in a loop through `kill -9` and the restart, then a labelled host clip for SSIF and EDID.
- `s3-e2e.txt` (14/14) and `s4-robust.txt` (9/9) recorded again on QNX 8.0 from `891a151`, so their `source:` line names
  the commit the README describes; the figures, gallery cards and tutorial excerpt follow the new runs.
- README `## Why` and the form's Potential Impact say who uses the driver (SPD and board-ID EEPROMs,
  IPMI over SSIF, CI without a board) and why QNX, citing the non-root and driver-kill steps in `s4-robust.txt`.
- Demo video sources v2 (ADR 0011): a new take where a looping client is running when the driver is killed
  with `kill -9`, ends with an error, and a second client reads the same bytes 20 times with no mismatch
  after the restart; a labelled host clip runs the SSIF and EDID tests against the register model. `play.sh`
  braces each typed line so a trailing `&` returns. The published video link is unchanged until the upload.
