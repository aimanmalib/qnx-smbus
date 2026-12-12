"""Submission texts and the files a public repo carries about the demo video: the video description
exists, its repo links point at committed paths, it states no timing figures, and the tracked video
record names no narration tool or voice."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DESC = ROOT / "docs" / "hantar" / "youtube-description.txt"
REPO = "https://github.com/aimanmalib/qnx-smbus"
TIMING = re.compile(r"\b\d+(\.\d+)?\s*(ms|us|µs|ns|s|sec|seconds|kHz|Hz)\b")


class VideoDescription(unittest.TestCase):
    def setUp(self):
        self.text = DESC.read_text(encoding="utf-8")

    def test_links_to_repo_and_tutorial(self):
        self.assertIn(REPO, self.text)
        self.assertIn(REPO + "/blob/main/docs/tutorial.md", self.text)

    def test_repo_links_point_at_committed_paths(self):
        paths = re.findall(re.escape(REPO) + r"/(?:blob|tree)/main/(\S+)", self.text)
        self.assertTrue(paths)
        for rel in paths:
            self.assertTrue((ROOT / rel).exists(), rel)

    def test_no_timing_figures(self):
        self.assertIsNone(TIMING.search(self.text))

    def test_claims_trace_to_recorded_runs(self):
        runs = "".join(p.read_text(encoding="utf-8") for p in (ROOT / "results" / "qnx").glob("*.txt"))
        for fact in ("8086:7113", "uid 1000", "no device acknowledged", "/dev/i2c0"):
            self.assertIn(fact, self.text)
            self.assertIn(fact, runs)


class VideoRecord(unittest.TestCase):
    def test_record_keeps_checksum_but_no_generator_details(self):
        rec = json.loads((ROOT / "video" / "JANA.json").read_text(encoding="utf-8"))
        self.assertRegex(rec["sha256_mp4"], r"^[0-9a-f]{64}$")
        for key in ("suara", "enjin", "versi"):
            self.assertNotIn(key, rec)
        self.assertNotRegex(json.dumps(rec), r"(?i)eleven|voice|clone")

    def test_narration_settings_are_ignored(self):
        lines = (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines()
        self.assertIn("/video/garis.json", lines)


if __name__ == "__main__":
    unittest.main()
