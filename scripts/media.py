#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Render the README figures from the committed QNX transcripts.

Every terminal picture in docs/media/ is cut from a file in results/qnx/,
so the README never shows output that a real run did not produce.
  python3 scripts/media.py          write docs/media/*.svg
  python3 scripts/media.py --check  exit 1 if a committed figure is stale
"""
import html
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MEDIA = ROOT / "docs" / "media"

# Palette: dark board, copper prompt, solder-mask green for PASS.
INK, BAR, TEXT, DIM = "#10151c", "#1a222c", "#d6dde4", "#7a8896"
COPPER, GREEN, RED = "#e39b5b", "#7cc49a", "#e07a6c"
MONO = "ui-monospace, SFMono-Regular, Menlo, Consolas, monospace"
FONT, LINE_H, CHAR_W, PAD = 13, 18, 7.85, 18
# Spaces are drawn as no-break spaces: renderers collapse plain ones in SVG text.
NBSP = "\u00a0"

# (output, transcript, first heading, title, elide pattern or None)
FIGURES = [
    ("scan.svg", "s3-e2e.txt", "## 2. scan",
     "smbus-tool scan on QNX 8.0 (QEMU pc, PIIX4 SMBus)", None),
    ("non-root.svg", "s4-robust.txt", "## 1. start as root",
     "smb-piix4 -U 1000:1000: driver runs without root", r"^\s*\S+\s+--L-$"),
    ("driver-kill.svg", "s4-robust.txt", "## 4. kill the driver",
     "SIGKILL the driver mid-loop, restart, same data", None),
]


def section(text, heading):
    """Lines of one '## ' section of a transcript, heading excluded."""
    out, inside = [], False
    for line in text.splitlines():
        if line.startswith("## "):
            if inside:
                break
            inside = line.startswith(heading)
            continue
        if inside:
            out.append(line.rstrip())
    while out and not out[-1]:
        out.pop()
    return out


def elide(lines, pattern):
    """Replace every line matching pattern with one counted line, placed
    where the first match was."""
    if pattern is None:
        return lines
    rx = re.compile(pattern)
    hits = [i for i, line in enumerate(lines) if rx.match(line)]
    if not hits:
        return lines
    note = f"     ... {len(hits)} more abilities not shown, each --L- (denied and locked)"
    keep = [line for i, line in enumerate(lines) if i not in set(hits)]
    keep.insert(hits[0], note)
    return keep


def colour(line):
    if line.startswith("$ "):
        return COPPER
    if line.startswith("PASS"):
        return GREEN
    if line.startswith("[") or line.startswith("---") or line.startswith("     ..."):
        return DIM
    if re.search(r"No such|error|NACK", line):
        return RED
    return TEXT


def terminal_svg(title, lines):
    cols = max([len(title)] + [len(s) for s in lines])
    width = int(PAD * 2 + cols * CHAR_W)
    height = 44 + LINE_H * len(lines) + PAD
    t = html.escape(title)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}" role="img" aria-label="{t}">',
        f"<title>{t}</title>",
        f'<rect width="{width}" height="{height}" rx="8" fill="{INK}"/>',
        f'<path d="M0 8a8 8 0 0 1 8-8h{width - 16}a8 8 0 0 1 8 8v22H0z" fill="{BAR}"/>',
        f'<rect x="{PAD}" y="11" width="22" height="8" rx="1" fill="none" stroke="{COPPER}"/>',
        f'<text x="{PAD + 32}" y="19" fill="{DIM}" font-family="{MONO}" font-size="12">{t}</text>',
        f'<g font-family="{MONO}" font-size="{FONT}" xml:space="preserve" style="white-space:pre">',
    ]
    y = 44 + FONT
    for line in lines:
        parts.append(f'<text x="{PAD}" y="{y}" fill="{colour(line)}">{html.escape(line).replace(" ", NBSP)}</text>')
        y += LINE_H
    parts += ["</g>", "</svg>", ""]
    return "\n".join(parts)


def render():
    """Map of output file name to SVG text."""
    out = {}
    for name, src, heading, title, pattern in FIGURES:
        text = (ROOT / "results" / "qnx" / src).read_text()
        lines = elide(section(text, heading), pattern)
        if not lines:
            raise SystemExit(f"media: section {heading!r} not found in {src}")
        out[name] = terminal_svg(title, lines)
    return out


def main(argv):
    figures = render()
    if "--check" in argv:
        stale = [n for n, svg in figures.items()
                 if not (MEDIA / n).exists() or (MEDIA / n).read_text() != svg]
        for n in stale:
            print(f"media: docs/media/{n} is stale; run python3 scripts/media.py", file=sys.stderr)
        return 1 if stale else 0
    MEDIA.mkdir(parents=True, exist_ok=True)
    for n, svg in figures.items():
        (MEDIA / n).write_text(svg)
        print(f"media: docs/media/{n}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
