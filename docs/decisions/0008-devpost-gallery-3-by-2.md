# 0008 — A 3:2 gallery and a caption sheet for the submission form

Status: accepted

## Context

The Devpost form takes a thumbnail and a gallery of JPG, PNG or GIF images, at most 5 MB each, at 3:2.
The draft was created without either, because the repository only had SVG diagrams. Captions longer than
119 characters do not fit on the form.

## Decisions

- `scripts/gallery.py` renders eight 1500 x 1000 PNGs into `docs/gallery/devpost/` from
  `docs/gallery/devpost/gallery.json`. A terminal card shows lines picked by pattern from a committed file
  in `results/qnx/`; a figure card shows `docs/media/layers.svg`. Each page is self-contained (IBM Plex from
  `video/fonts/` as data URLs, no network) and rendered with Playwright Chromium. The tool fails when a
  pattern has no match, a caption is too long, a line shows a timing figure, text overflows the card, or
  a PNG is the wrong size. `--check` compares the regenerated pages with the hashes in `cards.json`.
- `docs/hantar/BORANG.md` lists steps 1 and 2 of the form field by field. Long texts stay in `HANTAR.md`
  and the sheet only points to them. The thumbnail is the first card. The gallery table has the images in
  upload order with their captions, copied from `gallery.json`.
- `tests/test_gallery.py` ties every card line to its source file and every number in a caption to its
  log. `tests/test_borang.py` checks that the caption table is `gallery.json` in the same order and with
  the same text, and that each PNG is listed once.

## Consequences

- A new recorded run or a caption change means editing `gallery.json`, rendering again, and updating the
  table in `BORANG.md`; the tests fail until all three agree.
- To undo: remove `docs/gallery/devpost/`, `scripts/gallery.py`, `docs/hantar/BORANG.md` and the two tests.
  No other file depends on them.
