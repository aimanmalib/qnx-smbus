"""Demo video scripts: the take's event times, the idle cap, the captions file, and the spoken and
on-screen words (traceable to the recorded runs, no timing figures)."""
import importlib.util
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VIDEO = ROOT / "video"


def load(name):
    spec = importlib.util.spec_from_file_location(name, VIDEO / (name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def cast(*events):
    head = json.dumps({"version": 2, "width": 80, "height": 24})
    return "\n".join([head] + [json.dumps([t, "o", d]) for t, d in events]) + "\n"


class CastEvents(unittest.TestCase):
    def setUp(self):
        self.ce = load("cast_events")

    def test_idle_cap_shortens_only_long_pauses(self):
        text = self.ce.cap_idle(cast((0.5, "a"), (0.9, "b"), (10.9, "c"), (11.0, "d")), 1.2)
        times = [json.loads(line)[0] for line in text.splitlines()[1:]]
        self.assertEqual(times, [0.5, 0.9, 2.1, 2.2])

    def test_events_in_order_and_nth(self):
        stream = self.ce.output_stream(cast((1.0, "\x1b[31mNo such\x1b[0m\n"), (2.0, "up\n"), (3.0, "No such\n")))
        found = self.ce.find_events(stream, [{"name": "a", "text": "No such"}, {"name": "b", "text": "up"},
                                             {"name": "c", "text": "No such"}])
        self.assertEqual(found, {"a": 1.0, "b": 2.0, "c": 3.0})
        with self.assertRaises(SystemExit):
            self.ce.find_events(stream, [{"name": "a", "text": "No such", "nth": 3}])

    def test_film_times(self):
        film = self.ce.film_times({"x": 14.0}, {"speed": 1.0, "media_start": 4.0, "t0": 28.6})
        self.assertEqual(film, {"x": 38.6})

    def test_steps_match_events(self):
        # every event text is typed from video/steps.txt (a dump shows text between bars) or is output
        # the recorded runs show
        steps = (VIDEO / "steps.txt").read_text()
        runs = "".join(p.read_text() for p in sorted((ROOT / "results" / "qnx").glob("*.txt")))
        for ev in json.loads((VIDEO / "events.json").read_text())["events"]:
            with self.subTest(event=ev["name"]):
                self.assertTrue(ev["text"].strip("|") in steps or ev["text"] in runs)


class Captions(unittest.TestCase):
    def test_srt_from_page(self):
        srt = load("srt")
        page = ('<div id="cap-b-0" class="clip cap" data-start="61.50" data-duration="2.00"><span>b &amp; c</span></div>'
                '<div id="cap-a-0" class="clip cap" data-start="0.60" data-duration="1.25"><span>a</span></div>')
        self.assertEqual(srt.to_srt(page), "1\n00:00:00,600 --> 00:00:01,850\na\n\n"
                                           "2\n00:01:01,500 --> 00:01:03,500\nb & c\n\n")


    def test_committed_srt_follows_the_script(self):
        srt = (VIDEO / "demo.srt").read_text()
        spoken = " ".join(b["sari"] for b in json.loads((VIDEO / "skrip.json").read_text())["baris"])
        tempoh = json.loads((VIDEO / "filem.json").read_text())["tempoh"]
        cues = re.findall(r"\d+\n(\d\d):(\d\d):(\d\d),(\d{3}) --> (\d\d):(\d\d):(\d\d),(\d{3})\n(.+)\n", srt)
        self.assertTrue(cues)
        for c in cues:
            end = int(c[4]) * 3600 + int(c[5]) * 60 + int(c[6]) + int(c[7]) / 1000
            with self.subTest(cue=c[8]):
                self.assertIn(c[8], spoken)
                self.assertLessEqual(end, tempoh)


class Words(unittest.TestCase):
    def words(self):
        lines = json.loads((VIDEO / "skrip.json").read_text())["baris"]
        teks = json.loads((VIDEO / "filem.json").read_text())["teks"]
        return [(b["id"], b[k]) for b in lines for k in ("sari", "baca") if k in b] + \
               [(k, v) for k, v in teks.items() if not re.fullmatch(r"e_\w+|\w+_(len|at)|media_start", k)]

    def test_no_timing_figures(self):
        unit = re.compile(r"\b\d+(\.\d+)?\s?(ms|us|µs|ns|msec|usec|secs?|seconds?|minutes?)\b", re.I)
        for key, text in self.words():
            with self.subTest(key=key):
                self.assertIsNone(unit.search(text))

    def test_every_line_is_placed(self):
        lines = {b["id"] for b in json.loads((VIDEO / "skrip.json").read_text())["baris"]}
        filem = json.loads((VIDEO / "filem.json").read_text())
        self.assertEqual(lines, {s["id"] for s in filem["suara"]})
        starts = [s["mula"] for s in filem["suara"]]
        self.assertEqual(starts, sorted(starts))
        self.assertLess(filem["tempoh"], 180)

    def test_template_keys_exist(self):
        teks = json.loads((VIDEO / "filem.json").read_text())["teks"]
        for key in set(re.findall(r"\{\{(\w+)\}\}", (VIDEO / "index.tmpl").read_text())) - {"tempoh"}:
            with self.subTest(key=key):
                self.assertIn(key, teks)


if __name__ == "__main__":
    unittest.main()
