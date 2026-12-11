# 0006 — README and tutorial are cut from the recorded runs

Status: accepted

## Context

The README and the codelab show terminal output from QNX 8.0. No QNX target exists in CI, so a hand-typed
excerpt could drift from what the driver really printed, and nothing would notice.

## Decisions

- The terminal pictures in `docs/media/` (`scan.svg`, `non-root.svg`, `driver-kill.svg`) are rendered by
  `scripts/media.py` from named sections of `results/qnx/*.txt`. The only change is that the long
  `pidin abilities` list is reduced to the allowed abilities plus one counted line for the locked ones.
  Spaces are drawn as no-break spaces, because SVG renderers collapse ordinary ones.
- `tests/test_docs.py` fails when a picture differs from what the script renders now, when a line in a
  tutorial output block is not in a recorded run, when a README step count differs from the `RESULT:` line
  of its transcript, when a local link is broken, or when a timing figure appears in the docs.
- The layer diagram (`docs/media/layers.svg`) and the logo are drawn by hand; they show structure, not output.

## Consequences

- A new recorded run means: commit the transcript, run `python3 scripts/media.py`, commit the pictures.
- Excerpts may drop lines (marked `...`) but never change them.
