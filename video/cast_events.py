#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Finds when each event of the terminal take appears and writes the film times into video/filem.json.

    python3 video/cast_events.py video/work/term.cast [--trimmed video/work/term-trim.cast] [--check]

Every pause in the take is first cut to at most filem.json take.idle seconds (waiting on SSH shows
no length on screen). An event is the n-th appearance of a text in the take's output (video/events.json). The take is
played `speed` times faster from `media_start` and placed at film second `t0` (all in filem.json
"take"), so film = t0 + (take / speed - media_start). The film times go to filem.json "teks" as
e_<name> (seconds, for index.tmpl) and the clip length as take_len. --check only verifies that
every event is found, in order.
"""
import argparse
import json
import os
import re

ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


def output_stream(cast_text):
    """asciinema v2 text -> [(t, text)] of output events, colour codes removed."""
    out = []
    for line in cast_text.splitlines()[1:]:
        t, kind, data = json.loads(line)
        if kind == "o":
            out.append((float(t), ANSI.sub("", data)))
    return out


def cap_idle(cast_text, idle):
    """asciinema v2 text -> same take with every pause between two events cut to at most ``idle`` seconds."""
    lines = cast_text.splitlines()
    out, prev, shift = [lines[0]], 0.0, 0.0
    for line in lines[1:]:
        t, kind, data = json.loads(line)
        shift += max(0.0, t - prev - idle)
        prev = t
        out.append(json.dumps([round(t - shift, 6), kind, data]))
    return "\n".join(out) + "\n"


def find_events(stream, events):
    """[(t, text)] + [{name, text, nth}] -> {name: take seconds}; each search starts after the previous event."""
    buf, times = "", []
    for t, data in stream:
        times.extend([t] * len(data))
        buf += data
    found, pos = {}, 0
    for ev in events:
        at = pos
        for _ in range(ev.get("nth", 1)):
            at = buf.find(ev["text"], at)
            if at < 0:
                raise SystemExit("cast_events: %r (#%d) not found after %r" % (ev["text"], ev.get("nth", 1), ev["name"]))
            at += 1
        end = at - 1 + len(ev["text"]) - 1
        found[ev["name"]] = times[end]
        pos = end + 1
    return found


def film_times(found, take):
    speed, start, t0 = float(take["speed"]), float(take["media_start"]), float(take["t0"])
    return {k: round(t0 + v / speed - start, 2) for k, v in found.items()}


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("cast")
    ap.add_argument("--filem", default=os.path.join(here, "filem.json"))
    ap.add_argument("--events", default=os.path.join(here, "events.json"))
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--trimmed", help="also write the idle-capped take here (the input of agg)")
    a = ap.parse_args(argv)
    with open(a.filem, encoding="utf-8") as f:
        filem = json.load(f)
    take = filem["take"]
    with open(a.cast, encoding="utf-8") as f:
        cast = cap_idle(f.read(), float(take["idle"]))
    if a.trimmed:
        with open(a.trimmed, "w", encoding="utf-8") as f:
            f.write(cast)
    stream = output_stream(cast)
    with open(a.events, encoding="utf-8") as f:
        events = json.load(f)["events"]
    found = find_events(stream, events)
    film = film_times(found, take)
    if a.check:
        print(json.dumps(film, indent=1))
        return 0
    teks = filem["teks"]
    for k, v in film.items():
        teks["e_" + k] = "%.2f" % v
    teks["media_start"] = "%g" % float(take["media_start"])
    teks["take_len"] = "%.2f" % (stream[-1][0] / float(take["speed"]) - float(take["media_start"]))
    with open(a.filem, "w", encoding="utf-8") as f:
        json.dump(filem, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print(json.dumps(film))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
