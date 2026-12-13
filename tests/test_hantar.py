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


HANTAR = ROOT / "docs" / "hantar" / "HANTAR.md"
VIDEO_LINE = re.compile(r"^- Video \((\d+) s, YouTube\): https://youtu\.be/[\w-]{11}$", re.M)
FIELDS = ("## Project name", "## Tagline", "## Category", "## Links", "## About the project",
          "## Built with", "## Build and run", "## How it meets the main technology requirement")


def runs_text():
    return "".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "results" / "qnx").glob("*.txt")))


class SubmissionText(unittest.TestCase):
    def setUp(self):
        self.text = HANTAR.read_text(encoding="utf-8")

    def test_has_every_form_field_and_the_category(self):
        for field in FIELDS:
            self.assertIn(field, self.text)
        self.assertIn("Low-level Software", self.text)
        self.assertEqual(self.text.count("<!-- huraian mula -->"), 1)
        self.assertEqual(self.text.count("<!-- huraian akhir -->"), 1)

    def test_step_counts_match_result_files(self):
        for name in ("s3-e2e.txt", "s4-robust.txt"):
            run = (ROOT / "results" / "qnx" / name).read_text(encoding="utf-8")
            passed = len(re.findall(r"^PASS ", run, re.M))
            self.assertIn(f"RESULT: {passed}/{passed} steps passed", run)
            self.assertIn(f"{passed}/{passed} steps passed", self.text)
        claimed = set(re.findall(r"(\d+)/\1 (?:end-to-end |robustness )?steps passed", self.text))
        actual = {str(len(re.findall(r"^PASS ", (ROOT / "results" / "qnx" / n).read_text(encoding="utf-8"), re.M)))
                  for n in ("s3-e2e.txt", "s4-robust.txt")}
        self.assertEqual(claimed, actual)

    def test_repo_links_and_named_files_exist(self):
        for rel in re.findall(re.escape(REPO) + r"/(?:blob|tree)/main/(\S+)", self.text):
            self.assertTrue((ROOT / rel).exists(), rel)
        named = set(re.findall(r"\b((?:src|tools|scripts|docs|results)/[\w./-]+\w)", self.text))
        self.assertTrue(named)
        for rel in named:
            self.assertTrue((ROOT / rel).exists(), rel)

    def test_qnx_calls_named_are_in_the_source(self):
        src = "".join(p.read_text(encoding="utf-8") for p in sorted((ROOT / "src" / "qnx").glob("*.c")))
        for call in ("i2c_master_getfuncs", "ThreadCtl(_NTO_TCTL_IO", "mmap_device_io", "nanospin_ns",
                     "pci_device_find", "pci_device_attach", "procmgr_ability", "PROCMGR_AID_PUBLIC_CHANNEL"):
            self.assertIn(call, self.text)
            self.assertIn(call, src)

    def test_claims_trace_to_recorded_runs(self):
        runs = runs_text()
        for fact in ("target: qnx-target (QNX 8.0.0 x86pc)", "uid 1000", "no device acknowledged", "/dev/i2c0"):
            self.assertIn(fact, self.text)
            self.assertIn(fact, runs)

    def test_no_timing_figures_or_private_names(self):
        self.assertIsNone(TIMING.search(VIDEO_LINE.sub("", self.text)))
        self.assertNotRegex(self.text, r"(?i)/home/|makmal|claude|anthropic|\bAI\b|\bLLM\b|\bGPT")

    def test_video_line_matches_recorded_video(self):
        lines = VIDEO_LINE.findall(self.text)
        self.assertEqual(len(lines), 1)
        rec = json.loads((ROOT / "video" / "JANA.json").read_text(encoding="utf-8"))
        self.assertEqual(int(lines[0]), round(rec["ukur"]["tempoh_video"]))


class ReadmeVideoLink(unittest.TestCase):
    def test_header_video_link_matches_recorded_video(self):
        head = "\n".join((ROOT / "README.md").read_text(encoding="utf-8").splitlines()[:25])
        found = re.findall(r'▶︎ <a href="https://youtu\.be/[\w-]{11}"><b>Demo video, (\d+) min (\d+) s</b></a>', head)
        self.assertEqual(len(found), 1)
        rec = json.loads((ROOT / "video" / "JANA.json").read_text(encoding="utf-8"))
        minutes, seconds = divmod(round(rec["ukur"]["tempoh_video"]), 60)
        self.assertEqual(found[0], (str(minutes), str(seconds)))
        self.assertIn('<a href="#see-it-run">Terminal demo</a>', head)


if __name__ == "__main__":
    unittest.main()
