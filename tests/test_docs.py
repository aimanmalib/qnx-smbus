# SPDX-License-Identifier: Apache-2.0
"""README, tutorial and figures must match the recorded QNX runs."""
import importlib.util
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RESULTS = ROOT / "results" / "qnx"
DOCS = [ROOT / "README.md", ROOT / "docs" / "tutorial.md"]


def load_media():
    spec = importlib.util.spec_from_file_location("media", ROOT / "scripts" / "media.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def transcript_lines():
    lines = set()
    for f in RESULTS.glob("*.txt"):
        lines.update(line.rstrip() for line in f.read_text().splitlines())
    return lines


class DocsTest(unittest.TestCase):
    def test_figures_match_transcripts(self):
        media = load_media()
        for name, svg in media.render().items():
            with self.subTest(figure=name):
                self.assertEqual((ROOT / "docs" / "media" / name).read_text(), svg,
                                 "stale figure: run python3 scripts/media.py")

    def test_elided_abilities_are_counted(self):
        media = load_media()
        lines = ["a", "  x  --L-", "b", "  y  --L-"]
        out = media.elide(lines, r"^\s*\S+\s+--L-$")
        self.assertEqual(out[0], "a")
        self.assertIn("2 more abilities", out[1])
        self.assertEqual(out[2:], ["b"])

    def test_tutorial_output_blocks_come_from_runs(self):
        known = transcript_lines()
        echoes = re.findall(r'echo "(build-qnx: \$OUT[^"]+)"', (ROOT / "scripts" / "build-qnx.sh").read_text())
        known.add(echoes[-1].replace("$OUT", "build/qnx"))
        text = (ROOT / "docs" / "tutorial.md").read_text()
        blocks = re.findall(r"```text\n(.*?)```", text, re.S)
        self.assertGreaterEqual(len(blocks), 4)
        for block in blocks:
            for line in block.splitlines():
                if line.strip() and line.strip() != "...":
                    with self.subTest(line=line):
                        self.assertTrue(line.rstrip() in known, "not in results/qnx/")

    def test_readme_step_counts_match_result_files(self):
        readme = (ROOT / "README.md").read_text()
        rows = re.findall(r"\[`([\w-]+\.txt)`\]\(results/qnx/[\w-]+\.txt\) \| (\d+/\d+) steps passed", readme)
        self.assertGreaterEqual(len(rows), 2)
        for name, count in rows:
            with self.subTest(file=name):
                self.assertIn(f"RESULT: {count} steps passed", (RESULTS / name).read_text())

    def test_local_links_exist(self):
        for doc in DOCS:
            for target in re.findall(r"\]\(([^)#:]+)(?:#[^)]*)?\)|src=\"([^\":]+)\"", doc.read_text()):
                path = next(t for t in target if t)
                with self.subTest(doc=doc.name, link=path):
                    self.assertTrue((doc.parent / path).exists())

    def test_no_timing_figures(self):
        unit = re.compile(r"\b\d+(\.\d+)?\s?(ms|us|µs|ns|msec|usec|secs?|seconds?)\b")
        for doc in DOCS + sorted((ROOT / "docs" / "media").glob("*.svg")):
            with self.subTest(doc=doc.name):
                self.assertIsNone(unit.search(doc.read_text()))


class ReadmeVideoLink(unittest.TestCase):
    """The header link names the published video (video/TERBIT.json) and its length."""

    def test_header_video_link_matches_published_video(self):
        head = "\n".join((ROOT / "README.md").read_text(encoding="utf-8").splitlines()[:25])
        found = re.findall(r'▶︎ <a href="https://youtu\.be/([\w-]{11})"><b>Demo video, (\d+) min (\d+) s</b></a>', head)
        self.assertEqual(len(found), 1)
        rec = json.loads((ROOT / "video" / "TERBIT.json").read_text(encoding="utf-8"))
        minutes, seconds = divmod(round(rec["tempoh"]), 60)
        self.assertEqual(found[0], (rec["id"], str(minutes), str(seconds)))
        self.assertIn('<a href="#see-it-run">Terminal demo</a>', head)


if __name__ == "__main__":
    unittest.main()
