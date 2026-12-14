# 0007 — The demo video is built around one recorded take on QNX 8.0

Status: accepted

## Context

The submission needs a video under three minutes. A screen capture typed by hand would show whatever was
typed that day, and a mock-up would not be the driver. QNX also asks entries not to publish evaluations
of QNX's own software (forum topic 45882), so nothing on screen shows how long a step took.

## Decisions

- `video/steps.txt` lists the commands. `video/play.sh` types each one after a `qnx-target$` prompt and
  runs that same line on the target over SSH; `video/record.sh` records the take with asciinema and then
  writes zeros back to the EEPROM bytes and stops the driver by its pid file.
- `video/cast_events.py` cuts every pause in the take to at most `take.idle` seconds (`video/filem.json`),
  so waiting on SSH has no length on screen. It finds each event (`video/events.json`: the device node
  appearing, the scan result, the write, the non-root `pidin` line, the kill, the restart, the NACK) in
  the take's own output, and writes the film times into `filem.json`. The status rail beside the
  terminal changes at those times, so the graphics follow the run instead of guessed cues.
- The other scenes state only what the repository shows: the layer list from the README, the
  protocol core with its two register back ends (`in8`/`out8` on QNX, the register model in CI).
- Colours are those of `docs/media/*.svg`; text is IBM Plex Sans and Plex Mono (SIL OFL 1.1, licence in
  `video/fonts/`), mono only for commands, paths and addresses. No reading text is under 28 px.
- Narration lines and captions live in `video/skrip.json`. `tests/test_video.py` checks that every event
  is a typed command or an output the recorded runs show, that no spoken or shown text has a timing
  figure, that every line is placed in order, that the film stays under three minutes, and that the
  captions file has the same times as the video.
- The take, voice files, renders and the generated page are not committed (`.gitignore`); the composition
  is built and rendered with a private video tool. `video/JANA.json` records the sha256 of the final mp4.

## Consequences

- A new take changes the event times; rerunning `cast_events.py` updates them, and an event whose text
  no longer appears stops the build instead of drifting.
- Anyone can re-record against their own target with `video/record.sh <ssh-config>`, given a host
  alias `qnx-target` and the tools built in `qnx-smbus/src` (or `DEMO_DIR`).
