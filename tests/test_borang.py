# SPDX-License-Identifier: Apache-2.0
"""docs/hantar/BORANG.md, the field-by-field sheet for steps 1 and 2 of the submission form: the gallery
table is gallery.json (same order, same caption text), every PNG in docs/gallery/devpost/ is listed once,
the thumbnail is the first card, captions fit the form, and the HANTAR.md sections it points to exist."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BORANG = ROOT / "docs" / "hantar" / "BORANG.md"
HANTAR = ROOT / "docs" / "hantar" / "HANTAR.md"
GAL = ROOT / "docs" / "gallery" / "devpost"
TIMING = re.compile(r"[0-9] ?(ms|µs|us|ns)\b|[0-9]+(\.[0-9]+)? ?(seconds|secs)\b")
ROW = re.compile(r"^\| (\S+\.png) \| (.+) \|$", re.M)


class Borang(unittest.TestCase):
    def setUp(self):
        self.text = BORANG.read_text(encoding="utf-8")
        self.cfg = json.loads((GAL / "gallery.json").read_text(encoding="utf-8"))
        self.rows = ROW.findall(self.text)

    def test_caption_table_is_gallery_json(self):
        want = [(c["id"] + ".png", c["caption"]) for c in self.cfg["cards"]]
        self.assertEqual(self.rows, want)

    def test_every_png_listed_once(self):
        names = [r[0] for r in self.rows]
        self.assertEqual(len(names), len(set(names)))
        self.assertEqual(sorted(names), sorted(p.name for p in GAL.glob("*.png")))
        self.assertIn(f"The {len(names)} PNG files in `docs/gallery/devpost/`", self.text)

    def test_thumbnail_is_first_card(self):
        first = self.cfg["cards"][0]["id"] + ".png"
        self.assertRegex(self.text, r"\| Thumbnail \|[^\n]*`docs/gallery/devpost/" + re.escape(first) + "`")

    def test_captions_fit_and_have_no_timing(self):
        limit = self.cfg["caption_max"]
        self.assertLessEqual(limit, 119)
        for name, cap in self.rows:
            self.assertLessEqual(len(cap), limit, name)
        self.assertIsNone(TIMING.search(self.text))

    def test_pointed_sections_exist(self):
        hantar = HANTAR.read_text(encoding="utf-8")
        secs = re.findall(r'`HANTAR\.md`, (?:the text between [^"]*)?"([^"]+)"', self.text)
        self.assertEqual(len(secs), 5)
        for sec in secs:
            self.assertIn("## " + sec + "\n", hantar, sec)

    def test_no_owner_answers(self):
        self.assertNotIn("Owner answers", self.text)


if __name__ == "__main__":
    unittest.main()
