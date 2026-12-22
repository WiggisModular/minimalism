#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Terry Riley's In C (1964), as the web app holds it (web/minimalism.html, the <script id="in-c-score"> block: the
only copy in this repository; the firmware has none), read the way the firmware's tests need it.

The fragments follow the transcription in teropa/in-c, src/score.json (ISC licence, (c) Tero Parviainen), in its own
units: 1 = an eighth note. Grace notes (fragments 1, 2) take 2 ticks from the note they lead into. The tied notes of
the printed score (6: C tied over two bars, 8 and 48: the long F, 48: the long G) are one note here, as Riley wrote
them; teropa's file strikes them twice.

    python3 tools/inc_score.py --header build/gen/inc_score.h    the 53 for tests/inc_engine_test.c, tests/ml_link_test.c
    python3 tools/inc_score.py --json                            the 53 as JSON (tests/web_test.mjs compares)
"""
import json
import re
import sys
from pathlib import Path

from score_fmt import EIGHTH, parse

HTML = Path(__file__).resolve().parent.parent / "web" / "minimalism.html"

# the length of each fragment in eighths as transcribed (35: 32 beats, the longest; 10, 34, 37...: half a beat), so an
# edit to the score that changes a length is caught
LEN8 = [6, 4, 4, 4, 4, 16, 18, 28, 8, 1, 3, 12, 12, 32, 8, 2, 3, 4, 6, 6, 6, 25, 24, 21, 21, 19, 6, 4, 18, 12, 3,
        12, 2, 1, 64, 3, 1, 3, 3, 1, 1, 32, 6, 6, 6, 10, 2, 30, 3, 1, 3, 1, 1]


def score_lines(html=HTML):
    m = re.search(r'<script type="text/plain" id="in-c-score">(.*?)</script>', html.read_text(), re.S)
    assert m, f"{html}: no in-c-score block"
    return [l.strip() for l in m.group(1).strip().splitlines() if l.strip() and not l.strip().startswith("#")]


def fragments():
    lines = score_lines()
    assert len(lines) == 53, len(lines)
    frags = [parse(l) for l in lines]
    for i, (ev, t) in enumerate(frags):
        assert t == LEN8[i] * EIGHTH, f"fragment {i + 1}: {t} ticks, the score says {LEN8[i]} eighths"
        assert len(ev) <= 32, f"fragment {i + 1}: {len(ev)} notes"
    return frags


def header(frags):
    out = ["/* Written by tools/inc_score.py from web/minimalism.html, for the tests only (never the firmware): Terry",
           " * Riley's In C (1964), the 53 fragments as {note, velocity, start, duration} in 24-PPQN ticks. */",
           "#pragma once", "#include <stdint.h>",
           "#define INCS_N 53u",
           "static const struct { uint8_t note, vel; uint16_t start, dur; } INCS_EV[] = {"]
    ofs = [0]
    for i, (ev, t) in enumerate(frags):
        out.append(f"    /* {i + 1:2} */ " + " ".join(f"{{{n}, {v}, {s}, {d}}}," for n, v, s, d in ev))
        ofs.append(ofs[-1] + len(ev))
    out.append("};")
    out.append("static const uint16_t INCS_FRAG_EV[54] = {" + ", ".join(map(str, ofs)) + "};")
    out.append("static const uint16_t INCS_LEN[53] = {" + ", ".join(str(t) for _, t in frags) + "};")
    return "\n".join(out) + "\n"


def main():
    frags = fragments()
    if len(sys.argv) > 2 and sys.argv[1] == "--header":
        p = Path(sys.argv[2])
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(header(frags))
        print(f"{p}: In C, 53 fragments, {sum(len(e) for e, _ in frags)} notes")
    elif len(sys.argv) > 1 and sys.argv[1] == "--json":
        print(json.dumps([{"len": t, "ev": ev} for ev, t in frags]))
    else:
        print(__doc__)


if __name__ == "__main__":
    main()
