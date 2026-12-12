#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Writes the burnt-in captions of the generated video/index.html as a SubRip file.

    python3 video/srt.py [video/index.html] [video/demo.srt]

Same caption groups and the same film times as the video, so the file can be uploaded with it.
"""
import html
import os
import re
import sys

CAPTION = re.compile(r'class="clip cap" data-start="([\d.]+)" data-duration="([\d.]+)"[^>]*><span>(.*?)</span>')


def timestamp(seconds):
    ms = round(seconds * 1000)
    return "%02d:%02d:%02d,%03d" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60, ms % 1000)


def to_srt(page):
    """index.html text -> SubRip text (cues in film order)."""
    cues = sorted((float(a), float(a) + float(d), html.unescape(t)) for a, d, t in CAPTION.findall(page))
    return "".join("%d\n%s --> %s\n%s\n\n" % (i, timestamp(a), timestamp(b), t) for i, (a, b, t) in enumerate(cues, 1))


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    src = argv[0] if argv else os.path.join(here, "index.html")
    dst = argv[1] if len(argv) > 1 else os.path.join(here, "demo.srt")
    with open(src, encoding="utf-8") as f:
        text = to_srt(f.read())
    if not text:
        print("srt.py: no captions in %s" % src, file=sys.stderr)
        return 1
    with open(dst, "w", encoding="utf-8") as f:
        f.write(text)
    print("srt.py: %d cues -> %s" % (text.count(" --> "), dst))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
