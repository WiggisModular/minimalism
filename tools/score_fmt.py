#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The text format MINIMALISM writes fragments in (tools/gen_inc.py's demo piece, the In C score in
web/minimalism.html), parsed the same way as the web app's JavaScript does (web/minimalism.html: parseScoreLine).

One line a fragment, in eighth notes. Tokens: NOTE/DUR+VEL (C4/2h: C4, two eighths, loud), r/DUR (a rest),
g:NOTE (a grace note: takes GRACE ticks from the note it leads into), a trailing ~ ties the note to the next one of
the same pitch. VEL is l, m or h (70, 90, 110); without one, m.
"""

PPQN = 24
EIGHTH = PPQN // 2          # 12 ticks: the format's unit
GRACE = 2                   # ticks a grace note takes
VEL = {"l": 70, "m": 90, "h": 110}
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(n):
    k, rest = NAMES[n[0]], n[1:]
    while rest[0] in "#b":
        k += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    return 12 * (int(rest) + 1) + k


def parse(line):
    """-> ([[note, vel, start, dur], ...] in ticks, the length in ticks)"""
    ev, t, grace, tie = [], 0, None, False
    for tok in line.split():
        if tok.startswith("g:"):
            grace = midi(tok[2:])
            continue
        tied = tok.endswith("~")
        tok = tok.rstrip("~")
        what, d = tok.split("/")
        vel = d[-1] if d[-1] in VEL else "m"
        dur = round(float(d.rstrip("lmh")) * EIGHTH)
        if what != "r":
            n = midi(what)
            if grace is not None:
                ev.append([grace, VEL["l"], t, GRACE])
                ev.append([n, VEL[vel], t + GRACE, dur - GRACE])
                grace = None
            elif tie and ev and ev[-1][0] == n:
                ev[-1][3] += dur
            else:
                ev.append([n, VEL[vel], t, dur])
        tie = tied
        t += dur
    return ev, t
