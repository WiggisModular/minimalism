#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Write firmware/src/inc_tables.h: the 53 fragments of Terry Riley's In C (1964), the 30 instruments (26 to play
the notes, 4 drum kits), the drum sounds, the kits and the 8 factory presets, as integers (the chip has no FPU: every
float stays here).

The fragments follow the transcription in teropa/in-c, src/score.json (ISC licence, (c) Tero Parviainen), in its own
units: 1 = an eighth note. Grace notes (fragments 1, 2) take 2 ticks from the note they lead into. The tied notes of
the printed score (6: C tied over two bars, 8 and 48: the long F, 48: the long G) are one note here, as Riley wrote
them; teropa's file strikes them twice.

    python3 tools/gen_inc.py            (rewrites firmware/src/inc_tables.h; commit both)
"""
import math
from pathlib import Path

PPQN = 24
EIGHTH = PPQN // 2          # 12 ticks: the score's unit
GRACE = 2                   # ticks a grace note takes
VEL = {"l": 70, "m": 90, "h": 110}

# One string a fragment. Tokens: NOTE/DUR+VEL (C4/2h), r/DUR (a rest), g:NOTE (a grace note), a trailing ~ ties the
# note to the next one of the same pitch.
SCORE = """
g:C4 E4/2h g:C4 E4/2h g:C4 E4/2h
g:C4 E4/1h F4/1l E4/2m
r/1 E4/1l F4/1m E4/1l
r/1 E4/1l F4/1m G4/1l
E4/1h F4/1l G4/1m r/1
C5/8h~ C5/8h
r/2 r/2 r/2 r/1 C4/.5h C4/.5l C4/1l r/1 r/2 r/2 r/2 r/2
G4/12h F4/8m~ F4/8m
B4/.5h G4/.5l r/1 r/2 r/2 r/2
B4/.5h G4/.5l
F4/.5h G4/.5l B4/.5m G4/.5l B4/.5m G4/.5l
F4/1h G4/1l B4/8m C5/2h
B4/.5h G4/1.5l G4/.5m F4/.5l G4/1m r/1.5 G4/.5h G4/6l
C5/8h B4/8m G4/8m F#4/8m
G4/.5h r/1.5 r/2 r/2 r/2
G4/.5h B4/.5l C5/.5m B4/.5l
B4/.5h C5/.5l B4/.5m C5/.5l B4/.5m r/.5
E4/.5h F#4/.5l E4/.5m F#4/.5l E4/1.5m E4/.5l
r/3 G5/3h
E4/.5h F#4/.5l E4/.5m F#4/.5l G3/1.5h E4/.5l F#4/.5m E4/.5l F#4/.5m E4/.5l
F#4/6h
E4/3h E4/3m E4/3m E4/3m E4/3m F#4/3m G4/3m A4/3m B4/1l
E4/1l F#4/3h F#4/3m F#4/3m F#4/3m F#4/3m G4/3m A4/3m B4/2m
E4/1l F#4/1l G4/3h G4/3m G4/3m G4/3m G4/3m A4/3m B4/1l
E4/1l F#4/1l G4/1l A4/3h A4/3m A4/3m A4/3m A4/3m B4/3m
E4/1l F#4/1l G4/1l A4/1l B4/3h B4/3m B4/3m B4/3m B4/3m
E4/.5h F#4/.5l E4/.5m F#4/.5l G4/1h E4/.5m G4/.5l F#4/.5m E4/.5l F#4/.5m E4/.5l
E4/.5h F#4/.5l E4/.5m F#4/.5l E4/1.5h E4/.5l
E4/6h G4/6m C5/6m
C5/12h
G4/.5h F4/.5l G4/.5m B4/.5l G4/.5m B4/.5l
F4/.5h G4/.5l F4/.5m G4/.5l B4/.5h F4/.5l F4/6m G4/3m
G4/.5h F4/.5l r/1
G4/.5h F4/.5l
F4/.5h G4/.5l B4/.5m G4/.5l B4/.5m G4/.5l B4/.5m G4/.5l B4/.5m G4/.5l r/1 r/2 r/2 r/2 Bb4/2h G5/6m A5/1h G5/1l G5/1m B5/1l A5/3m G5/1l E5/6m G5/1h F#5/1l F#5/6l r/2 r/2 r/1 E5/1l E5/4h F5/12m
F4/.5h G4/.5l B4/.5m G4/.5l B4/.5m G4/.5l
F4/.5h G4/.5l
F4/.5h G4/.5l B4/.5m F4/.5h G4/.5l B4/.5m
B4/.5h G4/.5l F4/.5m G4/.5l B4/.5m C5/.5l
B4/.5h F4/.5l
B4/.5h G4/.5l
C5/8h B4/8h A4/8h C5/8h
F5/.5h E5/.5l F5/.5m E5/.5l E5/1h E5/1m E5/1m F5/.5m E5/.5l
F5/1h E5/1m E5/1m E5/1m C5/2h
D5/2h D5/2m G4/2m
G4/.5h D5/.5l E5/.5m D5/.5l r/1 G4/1m r/1 G4/1m r/1 G4/1m G4/.5h D5/.5l E5/.5m D5/.5l
D5/.5h E5/.5l D5/1m
G4/12h~ G4/8h F4/8h~ F4/2m
F4/.5h G4/.5l Bb4/.5m G4/.5l Bb4/.5m G4/.5l
F4/.5h G4/.5l
F4/.5h G4/.5l Bb4/.5m F4/.5h G4/.5l Bb4/.5m
G4/.5h Bb4/.5l
Bb4/.5h G4/.5l
"""

# the length of each fragment in eighths as transcribed (35: 32 beats, the longest; 10, 34, 37...: half a beat), so an
# edit to SCORE that changes a length is caught
LEN8 = [6, 4, 4, 4, 4, 16, 18, 28, 8, 1, 3, 12, 12, 32, 8, 2, 3, 4, 6, 6, 6, 25, 24, 21, 21, 19, 6, 4, 18, 12, 3,
        12, 2, 1, 64, 3, 1, 3, 3, 1, 1, 32, 6, 6, 6, 10, 2, 30, 3, 1, 3, 1, 1]

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(n):
    k, rest = NAMES[n[0]], n[1:]
    while rest[0] in "#b":
        k += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    return 12 * (int(rest) + 1) + k


def parse(line):
    ev, t, grace, tie = [], 0, None, False      # ev: [note, vel, start, dur] in ticks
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


# ---- the sounds. Every sound is two operators (a modulator into a carrier's phase) plus a noise source:
#   name, short (5 letters, the mixer), octave (the instrument's register; 0 = as written), ratio (modulator /
#   carrier), index peak -> sustain (radians), index decay (ms), attack (ms), decay (ms, time constant), sustain
#   (0..1), release (ms), gain; then keywords: hz (a fixed pitch: drums), pamt / pdec (a pitch drop: starts pamt
#   times higher, time constant pdec ms), noise (0..1), ncut (Hz) and nhp (high-pass, else low-pass), tone (0..1).
def S(name, short, octv, ratio, ipk, isus, idec, a, d, sus, r, gain, hz=0, pamt=0, pdec=0, noise=0, ncut=4000,
      nhp=False, tone=1.0):
    return dict(name=name, short=short, oct=octv, ratio=ratio, ipk=ipk, isus=isus, idec=idec, a=a, d=d, s=sus, r=r,
                gain=gain, hz=hz, pamt=pamt, pdec=pdec, noise=noise, ncut=ncut, nhp=nhp, tone=tone)


INSTRUMENTS = [                 # the 26 that play the notes; the 4 kits follow (KITS)
    S("MARIMBA", "MARIM", 0, 4.00, 2.0, 0.0, 25, 1, 220, 0.0, 60, 1.10),
    S("VIBES", "VIBES", 1, 4.00, 1.1, 0.1, 300, 1, 900, 0.0, 300, 0.80),
    S("E-PIANO", "EPIAN", 0, 1.00, 2.2, 0.3, 160, 2, 1100, 0.15, 150, 0.90),
    S("GLOCK", "GLOCK", 2, 3.50, 1.0, 0.0, 80, 1, 500, 0.0, 250, 0.55),
    S("BELL", "BELL", 1, 1.40, 3.0, 0.4, 700, 1, 1800, 0.0, 700, 0.55),
    S("FLUTE", "FLUTE", 1, 1.00, 0.4, 0.25, 100, 60, 200, 0.85, 80, 0.65, noise=0.06, ncut=3000),
    S("CLARINET", "CLAR", 0, 2.00, 1.6, 1.2, 150, 30, 300, 0.90, 60, 0.60),
    S("OBOE", "OBOE", 0, 1.00, 3.0, 2.2, 150, 25, 300, 0.85, 60, 0.50),
    S("ORGAN", "ORGAN", -1, 2.00, 0.8, 0.8, 100, 5, 100, 1.00, 20, 0.55),
    S("BRASS", "BRASS", -1, 1.00, 1.0, 2.0, 120, 50, 200, 0.80, 90, 0.55),
    S("STRINGS", "STRNG", 0, 1.003, 1.2, 1.2, 100, 300, 500, 0.90, 600, 0.60),
    S("KALIMBA", "KALIM", 1, 7.00, 1.5, 0.0, 20, 1, 400, 0.0, 150, 0.80),
    S("HARP", "HARP", 0, 2.00, 1.0, 0.0, 200, 2, 800, 0.0, 400, 0.85),
    S("BASS", "BASS", -2, 1.00, 2.5, 0.8, 120, 3, 400, 0.50, 60, 1.00),
    S("SUB BASS", "SUB", -2, 1.00, 0.3, 0.3, 100, 10, 200, 0.90, 80, 0.95),
    S("CELESTA", "CELES", 2, 2.00, 1.6, 0.0, 60, 1, 700, 0.0, 300, 0.50),
    S("XYLOPHONE", "XYLO", 1, 3.00, 2.5, 0.0, 15, 1, 120, 0.0, 40, 0.90),
    S("BASSOON", "BSSN", -1, 1.00, 2.6, 2.0, 150, 40, 300, 0.85, 70, 0.60),
    S("HORN", "HORN", -1, 1.00, 0.6, 1.2, 200, 70, 300, 0.85, 120, 0.60),
    S("CLAV", "CLAV", 0, 3.00, 3.0, 1.0, 60, 1, 300, 0.20, 30, 0.70),
    S("HARPSICHORD", "HRPSI", 0, 5.00, 2.5, 0.8, 100, 1, 600, 0.0, 120, 0.60),
    S("PIZZICATO", "PIZZ", 0, 1.00, 1.5, 0.0, 40, 1, 160, 0.0, 50, 1.00),
    S("SYN LEAD", "LEAD", 0, 1.00, 2.8, 2.8, 100, 5, 300, 0.80, 80, 0.45),
    S("SYN PAD", "PAD", 0, 0.501, 1.5, 1.5, 100, 400, 600, 0.90, 800, 0.55),
    S("PLUCK", "PLUCK", 0, 2.00, 3.0, 0.0, 50, 1, 250, 0.0, 80, 0.80),
    S("STEEL DRUM", "STEEL", 1, 2.50, 1.8, 0.2, 120, 1, 500, 0.0, 200, 0.70),
]
PULSE = S("PULSE", "PULSE", 0, 1.00, 1.5, 0.0, 50, 1, 150, 0.0, 40, 0.70)

DRUMS = [                       # fixed pitch, no sustain, a note-off does not cut them (release = decay)
    S("KICK", "", 0, 1.0, 0.5, 0.0, 20, 1, 220, 0, 220, 1.6, hz=52, pamt=3.0, pdec=30),
    S("KICK 808", "", 0, 1.0, 0.2, 0.0, 20, 1, 500, 0, 500, 1.6, hz=46, pamt=2.0, pdec=45),
    S("SNARE", "", 0, 1.6, 1.0, 0.0, 30, 1, 110, 0, 110, 1.0, hz=185, pamt=0.5, pdec=20, noise=0.8, ncut=2500, nhp=True, tone=0.6),
    S("SNARE 808", "", 0, 1.0, 0.3, 0.0, 30, 1, 160, 0, 160, 1.0, hz=210, pamt=0.3, pdec=15, noise=0.6, ncut=3000, nhp=True, tone=0.7),
    S("CLAP", "", 0, 1.0, 0.0, 0.0, 30, 1, 140, 0, 140, 1.0, hz=1000, noise=1.0, ncut=1500, nhp=True, tone=0.0),
    S("HAT", "", 0, 1.0, 0.0, 0.0, 30, 1, 35, 0, 35, 0.8, hz=1000, noise=1.0, ncut=7000, nhp=True, tone=0.0),
    S("OPEN HAT", "", 0, 1.0, 0.0, 0.0, 30, 1, 280, 0, 280, 0.6, hz=1000, noise=1.0, ncut=7000, nhp=True, tone=0.0),
    S("TOM LOW", "", 0, 1.0, 0.3, 0.0, 30, 1, 300, 0, 300, 1.2, hz=90, pamt=1.0, pdec=60),
    S("TOM MID", "", 0, 1.0, 0.3, 0.0, 30, 1, 260, 0, 260, 1.2, hz=130, pamt=1.0, pdec=50),
    S("TOM HIGH", "", 0, 1.0, 0.3, 0.0, 30, 1, 220, 0, 220, 1.2, hz=185, pamt=1.0, pdec=40),
    S("RIM", "", 0, 1.5, 1.0, 0.0, 10, 1, 25, 0, 25, 0.9, hz=1700, noise=0.2, ncut=4000, nhp=True),
    S("COWBELL", "", 0, 1.48, 1.5, 0.5, 50, 1, 200, 0, 200, 0.6, hz=560),
    S("CLAVE", "", 0, 1.0, 0.2, 0.0, 10, 1, 40, 0, 40, 0.8, hz=2500),
    S("CONGA LOW", "", 0, 1.0, 0.3, 0.0, 20, 1, 220, 0, 220, 1.1, hz=200, pamt=0.3, pdec=20),
    S("CONGA HIGH", "", 0, 1.0, 0.3, 0.0, 20, 1, 180, 0, 180, 1.1, hz=300, pamt=0.3, pdec=20),
    S("BONGO", "", 0, 1.0, 0.4, 0.0, 15, 1, 120, 0, 120, 1.0, hz=420, pamt=0.2, pdec=15),
    S("SHAKER", "", 0, 1.0, 0.0, 0.0, 30, 3, 60, 0, 60, 0.6, hz=1000, noise=1.0, ncut=5000, nhp=True, tone=0.0),
    S("RIDE", "", 0, 3.73, 3.0, 1.0, 300, 1, 900, 0, 900, 0.35, hz=420, noise=0.25, ncut=6000, nhp=True),
    S("CRASH", "", 0, 2.71, 4.0, 2.0, 500, 1, 1200, 0, 1200, 0.30, hz=330, noise=0.6, ncut=4000, nhp=True, tone=0.5),
    S("ZAP", "", 0, 1.0, 1.0, 0.0, 30, 1, 120, 0, 120, 0.8, hz=180, pamt=8.0, pdec=15),
    S("ZAP HIGH", "", 0, 1.0, 1.0, 0.0, 30, 1, 80, 0, 80, 0.7, hz=600, pamt=6.0, pdec=10),
    S("BLIP", "", 0, 2.0, 1.0, 0.0, 10, 1, 30, 0, 30, 0.7, hz=1800),
    S("BLIP LOW", "", 0, 2.0, 1.0, 0.0, 10, 1, 40, 0, 40, 0.8, hz=700),
    S("NOISE", "", 0, 1.0, 0.0, 0.0, 30, 1, 80, 0, 80, 0.8, hz=1000, noise=1.0, ncut=800, tone=0.0),
]

# the kits: a note's name (C, C#, D ... B) picks a drum; each with its General MIDI note for the MIDI out. In C plays
# C D E F F# G A Bb B: those carry the kit, the others are spares
#           C            C#           D            D#           E             F          F#            G
#           G#           A            Bb           B
KITS = [
    ("KIT 808", "808", ["KICK 808", "CLAVE", "TOM LOW", "SHAKER", "SNARE 808", "HAT", "OPEN HAT", "CLAP",
                        "CONGA HIGH", "TOM MID", "COWBELL", "RIM"]),
    ("KIT ROCK", "ROCK", ["KICK", "RIM", "TOM LOW", "SHAKER", "SNARE", "HAT", "OPEN HAT", "TOM MID",
                          "CLAP", "TOM HIGH", "CRASH", "RIDE"]),
    ("KIT LATIN", "LATIN", ["CONGA LOW", "CLAVE", "BONGO", "SHAKER", "CONGA HIGH", "SHAKER", "CLAVE", "COWBELL",
                            "RIM", "BONGO", "RIM", "KICK"]),
    ("KIT GLITCH", "GLTCH", ["KICK 808", "BLIP", "ZAP", "HAT", "NOISE", "BLIP", "OPEN HAT", "ZAP HIGH",
                             "CLAVE", "BLIP LOW", "CLAP", "HAT"]),
]
GM = {"KICK": 36, "KICK 808": 35, "SNARE": 38, "SNARE 808": 40, "CLAP": 39, "HAT": 42, "OPEN HAT": 46,
      "TOM LOW": 41, "TOM MID": 45, "TOM HIGH": 48, "RIM": 37, "COWBELL": 56, "CLAVE": 75, "CONGA LOW": 64,
      "CONGA HIGH": 63, "BONGO": 61, "SHAKER": 70, "RIDE": 51, "CRASH": 49, "ZAP": 54, "ZAP HIGH": 81,
      "BLIP": 76, "BLIP LOW": 77, "NOISE": 39}

# the 8 factory presets: (instrument name, octave) for players 1..16
def V(*pairs):
    return [(n, o) for n, o in pairs]


PRESETS = [
    ("ORIGINAL", V(("MARIMBA", 0), ("VIBES", 0), ("E-PIANO", 0), ("GLOCK", 0), ("BELL", 0), ("FLUTE", 0),
                   ("CLARINET", 0), ("OBOE", 0), ("ORGAN", 0), ("BRASS", 0), ("STRINGS", 0), ("KALIMBA", 0),
                   ("HARP", 0), ("BASS", 0), ("SUB BASS", 0), ("CELESTA", 0))),
    ("MALLETS", V(("MARIMBA", 0), ("XYLOPHONE", 0), ("VIBES", 0), ("GLOCK", 0), ("MARIMBA", -1), ("CELESTA", 0),
                  ("VIBES", -1), ("KALIMBA", 0), ("STEEL DRUM", 0), ("MARIMBA", 1), ("BELL", 0), ("XYLOPHONE", -1),
                  ("KALIMBA", -1), ("MARIMBA", -2), ("VIBES", 1), ("STEEL DRUM", -1))),
    ("WINDS", V(("FLUTE", 0), ("CLARINET", 0), ("OBOE", 0), ("BASSOON", 0), ("HORN", 0), ("FLUTE", -1),
                ("CLARINET", -1), ("BRASS", 0), ("OBOE", 1), ("HORN", 1), ("BASSOON", -1), ("FLUTE", 1),
                ("BRASS", 1), ("CLARINET", 1), ("HORN", -1), ("SUB BASS", 0))),
    ("KEYS", V(("E-PIANO", 0), ("CLAV", 0), ("HARPSICHORD", 0), ("ORGAN", 0), ("E-PIANO", -1), ("CELESTA", 0),
               ("CLAV", -1), ("ORGAN", 1), ("HARPSICHORD", 1), ("E-PIANO", 1), ("HARPSICHORD", -1), ("ORGAN", -1),
               ("CLAV", 1), ("BASS", 0), ("SUB BASS", 0), ("E-PIANO", 0))),
    ("STRINGS", V(("STRINGS", 0), ("PIZZICATO", 0), ("HARP", 0), ("STRINGS", -1), ("PIZZICATO", 1), ("HARP", 1),
                  ("STRINGS", 1), ("PIZZICATO", -1), ("HARP", -1), ("STRINGS", -2), ("PIZZICATO", 0), ("HARP", 0),
                  ("STRINGS", 0), ("BASS", 0), ("SUB BASS", 0), ("PIZZICATO", -2))),
    ("SYNTH", V(("SYN LEAD", 0), ("SYN PAD", 0), ("PLUCK", 0), ("SYN LEAD", -1), ("PLUCK", 1), ("SYN PAD", 1),
                ("PLUCK", -1), ("SYN LEAD", 1), ("SYN PAD", -1), ("PLUCK", 0), ("CLAV", 0), ("SYN LEAD", 0),
                ("E-PIANO", 0), ("BASS", 0), ("SUB BASS", 0), ("PLUCK", 2))),
    ("GAMELAN", V(("BELL", 0), ("STEEL DRUM", 0), ("GLOCK", 0), ("KALIMBA", 0), ("BELL", -1), ("STEEL DRUM", -1),
                  ("CELESTA", 0), ("VIBES", 0), ("KALIMBA", -1), ("BELL", 1), ("GLOCK", -1), ("STEEL DRUM", 1),
                  ("VIBES", -1), ("BELL", -2), ("SUB BASS", 0), ("KALIMBA", 1))),
    ("DRUMS", V(("KIT 808", 0), ("KIT ROCK", 0), ("KIT LATIN", 0), ("KIT GLITCH", 0), ("MARIMBA", 0),
                ("PLUCK", 0), ("E-PIANO", 0), ("VIBES", 0), ("KIT LATIN", 0), ("KIT 808", 0), ("SYN PAD", 0),
                ("KALIMBA", 0), ("KIT ROCK", 0), ("BASS", 0), ("SUB BASS", 0), ("KIT GLITCH", 0))),
]

FS = 44100
CTL = 16                    # frames per control step (inc_voice.h)
Q24 = 1 << 24
IDX_K = 2 ** 32 / (2 * math.pi) / 32768   # radians of index -> phase offset per unit of a Q15 sine


def coef(ms):               # the step factor of an exponential with time constant ms, Q16 (65535: never moves)
    if ms <= 0:
        return 0
    return min(65535, round(65536 * math.exp(-CTL * 1000 / FS / ms)))


def snd_row(d):
    att = max(1, round(Q24 / max(1, d["a"] * FS / 1000 / CTL)))
    fixed = round(d["hz"] * 2 ** 32 / FS) if d["hz"] else 0
    na = round(32767 * (1 - math.exp(-2 * math.pi * d["ncut"] / FS)))
    return (f'    {{{d["oct"]}, {round(d["ratio"] * 256)}u, {round(d["ipk"] * IDX_K)}, {round(d["isus"] * IDX_K)}, '
            f'{coef(d["idec"])}u, {att}u, {coef(d["d"])}u, {round(d["s"] * Q24)}u, {coef(d["r"])}u, '
            f'{round(d["gain"] * 4096)}u, {fixed}u, {round(d["pamt"] * 256)}u, {coef(d["pdec"])}u, '
            f'{round(d["noise"] * 32767)}, {na}, {1 if d["nhp"] else 0}, {round(d["tone"] * 32767)}}},   /* {d["name"]} */')


def main():
    lines = [l for l in SCORE.strip().splitlines()]
    assert len(lines) == 53, len(lines)
    frags = [parse(l) for l in lines]
    for i, (ev, t) in enumerate(frags):
        assert t == LEN8[i] * EIGHTH, f"fragment {i + 1}: {t} ticks, the score says {LEN8[i]} eighths"
    names = [d["name"] for d in INSTRUMENTS] + [k[0] for k in KITS]
    assert len(names) == 30 and len(set(names)) == 30, names
    sounds = INSTRUMENTS + [PULSE] + DRUMS
    snd_idx = {d["name"]: i for i, d in enumerate(sounds)}
    assert len(snd_idx) == len(sounds)
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* Written by tools/gen_inc.py: change that, not this. In C (1964) by Terry Riley: the 53 fragments as",
           " * {note, velocity, start, duration} in 24-PPQN ticks, rests left out; the sounds, the 30 instruments (26 that",
           " * play the notes, 4 drum kits), the kits, the 8 factory presets. */",
           "#pragma once", "#include <stdint.h>", "",
           "typedef struct { uint8_t note, vel; uint16_t start, dur; } inc_ev_t;",
           "typedef struct {",
           "    int8_t oct;                 /* the instrument's register, octaves */",
           "    uint16_t ratio_q8; int32_t idx_pk, idx_sus; uint16_t idx_dec;   /* the modulator */",
           "    uint32_t att; uint16_t dec; uint32_t sus; uint16_t rel;        /* the envelope: Q24 a step, Q16 factors, Q24 */",
           "    uint16_t gain_q12;",
           "    uint32_t fixed_inc;         /* drums: their own pitch (phase step); 0 = the note's */",
           "    uint16_t pamt_q8, pdec;     /* a pitch drop: starts (1 + pamt) x higher, Q16 factor a step */",
           "    int16_t noise_q15, nf_a;    /* noise level, its one-pole filter's coefficient (Q15) */",
           "    uint8_t nhp;                /* 1: the noise high-passed, 0: low-passed */",
           "    int16_t tone_q15;           /* the operators' level beside the noise */",
           "} inc_snd_t;",
           "",
           f"#define INC_NFRAG 53u", f"#define INC_PPQN {PPQN}u", f"#define INC_EIGHTH {EIGHTH}u",
           f"#define INC_NINSTR {len(names)}u              /* 0..{len(INSTRUMENTS) - 1} play the notes, then the kits */",
           f"#define INC_NMELODIC {len(INSTRUMENTS)}u",
           f"#define INC_SND_PULSE {snd_idx['PULSE']}u",
           f"#define INC_NPRESET {len(PRESETS)}u", ""]
    out.append("static const inc_ev_t INC_EV[] = {")
    ofs = [0]
    for i, (ev, t) in enumerate(frags):
        out.append(f"    /* {i + 1:2} */ " + " ".join(f"{{{n}, {v}, {s}, {d}}}," for n, v, s, d in ev))
        ofs.append(ofs[-1] + len(ev))
    out.append("};")
    out.append("static const uint16_t INC_FRAG_EV[54] = {" + ", ".join(map(str, ofs)) + "};   /* first event of each */")
    out.append("static const uint16_t INC_FRAG_LEN[53] = {" + ", ".join(str(t) for _, t in frags) + "};   /* ticks */")
    out.append("")
    out.append(f"static const inc_snd_t INC_SND[{len(sounds)}] = {{   /* the instruments, the pulse, the drums */")
    out += [snd_row(d) for d in sounds]
    out.append("};")
    out.append("static const char *const INC_INSTR_NAME[INC_NINSTR] = {" + ", ".join(f'"{n}"' for n in names) + "};")
    out.append("static const char *const INC_INSTR_SHORT[INC_NINSTR] = {" +
               ", ".join(f'"{d["short"]}"' for d in INSTRUMENTS) + ", " + ", ".join(f'"{k[1]}"' for k in KITS) + "};")
    out.append(f"static const uint8_t INC_KIT_SND[{len(KITS)}][12] = {{   /* a kit: the note's name -> its drum */")
    out += ["    {" + ", ".join(str(snd_idx[n]) for n in k[2]) + "},   /* " + k[0] + " */" for k in KITS]
    out.append("};")
    out.append(f"static const uint8_t INC_KIT_GM[{len(KITS)}][12] = {{    /* ... and its General MIDI drum note */")
    out += ["    {" + ", ".join(str(GM[n]) for n in k[2]) + "}," for k in KITS]
    out.append("};")
    instr_idx = {n: i for i, n in enumerate(names)}
    out.append(f"static const char *const INC_PRESET_NAME[{len(PRESETS)}] = {{" + ", ".join(f'"{p[0]}"' for p in PRESETS) + "};")
    out.append(f"static const uint8_t INC_PRESET_INSTR[{len(PRESETS)}][16] = {{")
    for name, vs in PRESETS:
        assert len(vs) == 16, name
        out.append("    {" + ", ".join(str(instr_idx[n]) for n, _ in vs) + "},   /* " + name + " */")
    out.append("};")
    out.append(f"static const int8_t INC_PRESET_OCT[{len(PRESETS)}][16] = {{")
    out += ["    {" + ", ".join(str(o) for _, o in vs) + "}," for _, vs in PRESETS]
    out.append("};")
    pans = [(-0.9 + 1.8 * ((i * 7) % 16) / 15) for i in range(16)] + [0.0, 0.0]   # the 16 spread over the field;
                                    # the pulse and the audition (the piano roll) in the middle
    gl = [round(32767 * math.cos((p + 1) * math.pi / 4)) for p in pans]
    gr = [round(32767 * math.sin((p + 1) * math.pi / 4)) for p in pans]
    out.append("static const int16_t INC_PAN_L[18] = {" + ", ".join(map(str, gl)) + "};   /* the voices' places */")
    out.append("static const int16_t INC_PAN_R[18] = {" + ", ".join(map(str, gr)) + "};")
    Path(__file__).resolve().parent.parent.joinpath("firmware/src/inc_tables.h").write_text("\n".join(out) + "\n", newline="\n")
    print(f"inc_tables.h: {ofs[-1]} events, {len(names)} instruments, {len(DRUMS)} drums, {len(PRESETS)} presets")


if __name__ == "__main__":
    main()
