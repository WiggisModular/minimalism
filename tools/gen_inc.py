#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Write firmware/src/inc_tables.h: the sounds (26 instruments that play the notes, 4 drum kits, the pulse, the
drums), the kits, the 8 factory ensembles and the DEMO piece, as integers (the chip has no FPU: every float stays
here).

The sounds are those of a cheap keyboard from the 90s: thin square, pulse and saw waves next to the FM ones, a low
sample rate (a sample held for 2..4 frames: 22, 15, 11 kHz, aliasing and all) and few bits (5..8), vibrato that comes
in late, a second oscillator for the organs and the reeds.

No score is in the firmware: Terry Riley's In C lives in the web app (web/minimalism.html), which sends it, or any
MIDI file chopped into fragments, to the FM-1's user slots. The DEMO piece below is MINIMALISM's own, so a new FM-1
plays something before the web app has sent anything.

    python3 tools/gen_inc.py            (rewrites firmware/src/inc_tables.h; commit both)
"""
import math
from pathlib import Path

from score_fmt import PPQN, EIGHTH, parse

# ---- the DEMO piece: MINIMALISM's own fragments, in score_fmt's format (eighths). Seeded into U1.. and PIECE 1 when
# the FM-1 has nothing saved yet
DEMO_NAME = "DEMO"
DEMO = """
C4/1h G4/1m C5/1m G4/1l
E4/2h G4/1m A4/1l
r/1 G4/1m A4/1m C5/1h D5/2m
D5/1h C5/1l A4/1m G4/1l
E5/4h D5/2m C5/2m
G4/.5h A4/.5l C5/.5m A4/.5l
C5/1h r/1 D5/1m r/1 E5/1h r/1
A4/3h G4/3m
E4/.5h G4/.5l A4/.5m G4/.5l D4/1m r/1
C4/8h
"""

WAVES = {"sine": 0, "square": 1, "pulse25": 2, "pulse12": 3, "saw": 4}
# the pulse family: the phase below pw is the high part; hi * w = -lo * (1 - w): no DC
PULSE_SHAPE = {"square": (0.5, 24000, -24000), "pulse25": (0.25, 27000, -9000), "pulse12": (0.125, 28000, -4000)}


# ---- the sounds. Every sound is two operators (a modulator into a carrier's phase) plus a noise source:
#   name, short (5 letters, the mixer), octave (the instrument's register; 0 = as written), ratio (modulator /
#   carrier), index peak -> sustain (radians; peak < sustain: the index rises), index decay (ms), attack (ms), decay
#   (ms, time constant), sustain (0..1), release (ms), gain; then keywords:
#   wave      the carrier: sine (FM), square, pulse25, pulse12, saw (naive: they alias, as they did)
#   hold      a new sample every hold frames (1: 44.1 kHz, 2: 22, 3: 15, 4: 11)
#   bits      the wave's resolution before the envelope (0: all 16)
#   vib       vibrato depth (cents), vrate (Hz), vdel (ms before it comes in; it then fades in over ~90 ms)
#   sub       the modulator heard as a square of its own (0..1): organs, reeds, a detuned second oscillator
#   hz (a fixed pitch: drums), pamt / pdec (a pitch drop: starts pamt times higher, time constant pdec ms),
#   noise (0..1), ncut (Hz) and nhp (high-pass, else low-pass), tone (0..1: the operators beside the noise)
def S(name, short, octv, ratio, ipk, isus, idec, a, d, sus, r, gain, wave="sine", hold=2, bits=7, vib=0, vrate=5.5,
      vdel=0, sub=0, hz=0, pamt=0, pdec=0, noise=0, ncut=4000, nhp=False, tone=1.0):
    return dict(name=name, short=short, oct=octv, ratio=ratio, ipk=ipk, isus=isus, idec=idec, a=a, d=d, s=sus, r=r,
                gain=gain, wave=wave, hold=hold, bits=bits, vib=vib, vrate=vrate, vdel=vdel, sub=sub, hz=hz,
                pamt=pamt, pdec=pdec, noise=noise, ncut=ncut, nhp=nhp, tone=tone)


INSTRUMENTS = [                 # the 26 that play the notes; the 4 kits follow (KITS)
    S("PIANO", "PIANO", 0, 1.00, 1.8, 0.2, 250, 1, 900, 0.0, 200, 0.95, bits=7, hold=2),
    S("E.PIANO", "EPIAN", 0, 1.00, 2.4, 0.4, 150, 2, 1400, 0.10, 200, 0.95, bits=8, hold=2),
    S("HARPSICHORD", "HRPSI", 0, 1.00, 0.0, 0.0, 100, 1, 700, 0.0, 120, 1.35, wave="pulse12", bits=6, hold=2),
    S("VIBRAPHONE", "VIBES", 1, 4.00, 1.0, 0.0, 200, 1, 1400, 0.0, 400, 0.80, vib=20, vrate=5.5, bits=7, hold=3),
    S("MARIMBA", "MARIM", 0, 4.00, 2.0, 0.0, 25, 1, 250, 0.0, 60, 1.10, bits=6, hold=3),
    S("XYLOPHONE", "XYLO", 1, 3.00, 2.5, 0.0, 15, 1, 140, 0.0, 40, 1.10, bits=6, hold=3),
    S("MUSIC BOX", "MBOX", 2, 7.00, 1.2, 0.0, 60, 1, 700, 0.0, 300, 0.60, bits=6, hold=3),
    S("CELESTA", "CELES", 2, 2.00, 1.6, 0.0, 60, 1, 800, 0.0, 300, 0.70, bits=7, hold=2),
    S("ORGAN", "ORGAN", 0, 0.50, 0.0, 0.0, 100, 5, 100, 1.00, 25, 0.45, wave="square", sub=0.6, bits=6, hold=2),
    S("PIPE ORGAN", "PIPE", -1, 2.00, 0.0, 0.0, 100, 40, 200, 1.00, 120, 0.55, wave="pulse25", sub=0.5, bits=7, hold=2),
    S("ACCORDION", "ACCRD", 0, 1.006, 0.0, 0.0, 100, 30, 300, 0.90, 60, 0.55, wave="pulse25", sub=0.8, bits=6, hold=2),
    S("HARMONICA", "HARMO", 0, 1.00, 0.3, 0.3, 100, 25, 300, 0.85, 50, 0.50, wave="square", vib=18, vrate=5.0,
      vdel=250, bits=6, hold=3),
    S("STRINGS", "STRNG", 0, 1.003, 0.3, 0.3, 100, 250, 400, 0.90, 500, 0.60, wave="saw", vib=12, vrate=5.0,
      vdel=300, bits=7, hold=2),
    S("VIOLIN", "VIOLN", 1, 1.00, 0.0, 0.0, 100, 80, 300, 0.90, 150, 0.60, wave="saw", vib=30, vrate=5.8, vdel=250,
      bits=7, hold=2),
    S("PIZZICATO", "PIZZ", 0, 1.00, 0.0, 0.0, 100, 1, 180, 0.0, 60, 1.40, wave="pulse25", bits=6, hold=2),
    S("TRUMPET", "TRUMP", 0, 1.00, 0.2, 1.0, 200, 30, 300, 0.80, 80, 0.55, wave="saw", vib=15, vrate=5.5, vdel=400,
      bits=6, hold=2),
    S("BRASS", "BRASS", -1, 1.005, 0.0, 0.0, 100, 60, 300, 0.85, 100, 0.50, wave="saw", sub=0.4, bits=6, hold=2),
    S("SAX", "SAX", 0, 1.00, 0.5, 0.8, 150, 30, 300, 0.85, 70, 0.90, wave="pulse25", vib=20, vrate=5.0, vdel=300,
      bits=6, hold=3),
    S("CLARINET", "CLAR", 0, 1.00, 0.0, 0.0, 100, 30, 300, 0.90, 60, 0.50, wave="square", vib=10, vrate=5.0, vdel=400,
      bits=7, hold=2),
    S("FLUTE", "FLUTE", 1, 1.00, 0.3, 0.15, 100, 50, 200, 0.85, 80, 0.70, vib=20, vrate=5.0, vdel=300, noise=0.05,
      ncut=3000, bits=7, hold=2),
    S("PAN FLUTE", "PAN", 1, 1.00, 0.0, 0.0, 100, 80, 400, 0.60, 150, 0.75, vib=10, vrate=5.0, noise=0.15, ncut=2500,
      bits=7, hold=2),
    S("GUITAR", "GUITR", 0, 2.00, 1.0, 0.0, 100, 1, 600, 0.0, 120, 1.10, wave="pulse25", bits=6, hold=2),
    S("E.BASS", "EBASS", -2, 1.00, 1.0, 0.2, 80, 2, 500, 0.30, 60, 1.00, wave="square", bits=7, hold=2),
    S("SYN BASS", "SBASS", -2, 1.00, 0.0, 0.0, 100, 2, 300, 0.40, 50, 1.10, wave="saw", bits=6, hold=2),
    S("SYN LEAD", "LEAD", 0, 1.005, 0.0, 0.0, 100, 5, 300, 0.85, 80, 0.40, wave="square", sub=0.5, vib=20,
      vrate=5.5, vdel=200, bits=6, hold=2),
    S("VOICE", "VOICE", 0, 2.00, 0.5, 0.4, 200, 200, 400, 0.90, 400, 0.70, vib=22, vrate=5.0, vdel=150, noise=0.02,
      bits=7, hold=2),
]
PULSE = S("PULSE", "PULSE", 0, 1.00, 0.0, 0.0, 50, 1, 60, 0.0, 30, 0.90, wave="square", bits=5, hold=3)

DRUMS = [                       # fixed pitch, no sustain, a note-off does not cut them (release = decay)
    S("KICK", "", 0, 1.0, 0.5, 0.0, 20, 1, 220, 0, 220, 1.6, hz=52, pamt=3.0, pdec=30, bits=6, hold=3),
    S("KICK 808", "", 0, 1.0, 0.2, 0.0, 20, 1, 500, 0, 500, 1.6, hz=46, pamt=2.0, pdec=45, bits=6, hold=3),
    S("SNARE", "", 0, 1.6, 1.0, 0.0, 30, 1, 110, 0, 110, 1.0, hz=185, pamt=0.5, pdec=20, noise=0.8, ncut=2500, nhp=True,
      tone=0.6, bits=5, hold=3),
    S("SNARE 808", "", 0, 1.0, 0.3, 0.0, 30, 1, 160, 0, 160, 1.0, hz=210, pamt=0.3, pdec=15, noise=0.6, ncut=3000,
      nhp=True, tone=0.7, bits=6, hold=3),
    S("CLAP", "", 0, 1.0, 0.0, 0.0, 30, 1, 140, 0, 140, 1.0, hz=1000, noise=1.0, ncut=1500, nhp=True, tone=0.0, bits=5,
      hold=3),
    S("HAT", "", 0, 1.0, 0.0, 0.0, 30, 1, 35, 0, 35, 0.8, hz=1000, noise=1.0, ncut=7000, nhp=True, tone=0.0, bits=5,
      hold=2),
    S("OPEN HAT", "", 0, 1.0, 0.0, 0.0, 30, 1, 280, 0, 280, 0.6, hz=1000, noise=1.0, ncut=7000, nhp=True, tone=0.0,
      bits=5, hold=2),
    S("TOM LOW", "", 0, 1.0, 0.3, 0.0, 30, 1, 300, 0, 300, 1.2, hz=90, pamt=1.0, pdec=60, bits=6, hold=3),
    S("TOM MID", "", 0, 1.0, 0.3, 0.0, 30, 1, 260, 0, 260, 1.2, hz=130, pamt=1.0, pdec=50, bits=6, hold=3),
    S("TOM HIGH", "", 0, 1.0, 0.3, 0.0, 30, 1, 220, 0, 220, 1.2, hz=185, pamt=1.0, pdec=40, bits=6, hold=3),
    S("RIM", "", 0, 1.5, 1.0, 0.0, 10, 1, 25, 0, 25, 0.9, hz=1700, noise=0.2, ncut=4000, nhp=True, bits=5, hold=2),
    S("COWBELL", "", 0, 1.48, 0.0, 0.0, 50, 1, 200, 0, 200, 0.5, hz=560, wave="square", sub=0.7, bits=5, hold=2),
    S("CLAVE", "", 0, 1.0, 0.2, 0.0, 10, 1, 40, 0, 40, 0.8, hz=2500, bits=6, hold=2),
    S("CONGA LOW", "", 0, 1.0, 0.3, 0.0, 20, 1, 220, 0, 220, 1.1, hz=200, pamt=0.3, pdec=20, bits=6, hold=3),
    S("CONGA HIGH", "", 0, 1.0, 0.3, 0.0, 20, 1, 180, 0, 180, 1.1, hz=300, pamt=0.3, pdec=20, bits=6, hold=3),
    S("BONGO", "", 0, 1.0, 0.4, 0.0, 15, 1, 120, 0, 120, 1.0, hz=420, pamt=0.2, pdec=15, bits=6, hold=3),
    S("SHAKER", "", 0, 1.0, 0.0, 0.0, 30, 3, 60, 0, 60, 0.6, hz=1000, noise=1.0, ncut=5000, nhp=True, tone=0.0, bits=5,
      hold=2),
    S("RIDE", "", 0, 3.73, 3.0, 1.0, 300, 1, 900, 0, 900, 0.35, hz=420, noise=0.25, ncut=6000, nhp=True, bits=5,
      hold=2),
    S("CRASH", "", 0, 2.71, 4.0, 2.0, 500, 1, 1200, 0, 1200, 0.30, hz=330, noise=0.6, ncut=4000, nhp=True, tone=0.5,
      bits=5, hold=2),
    S("ZAP", "", 0, 1.0, 0.0, 0.0, 30, 1, 120, 0, 120, 0.75, hz=180, pamt=8.0, pdec=15, wave="square", bits=5, hold=3),
    S("ZAP HIGH", "", 0, 1.0, 0.0, 0.0, 30, 1, 80, 0, 80, 0.70, hz=600, pamt=6.0, pdec=10, wave="square", bits=5,
      hold=3),
    S("BLIP", "", 0, 2.0, 0.0, 0.0, 10, 1, 30, 0, 30, 0.80, hz=1800, wave="square", bits=5, hold=2),
    S("BLIP LOW", "", 0, 2.0, 0.0, 0.0, 10, 1, 40, 0, 40, 0.85, hz=700, wave="square", bits=5, hold=2),
    S("NOISE", "", 0, 1.0, 0.0, 0.0, 30, 1, 80, 0, 80, 0.8, hz=1000, noise=1.0, ncut=800, tone=0.0, bits=4, hold=4),
]

# the kits: a note's name (C, C#, D ... B) picks a drum; each with its General MIDI note for the MIDI out. In C plays
# C D E F F# G A Bb B: those carry the kit, the others are spares
#           C            C#           D            D#           E             F          F#            G
#           G#           A            Bb           B
KITS = [
    ("KIT POP", "POP", ["KICK 808", "CLAVE", "TOM LOW", "SHAKER", "SNARE 808", "HAT", "OPEN HAT", "CLAP",
                        "CONGA HIGH", "TOM MID", "COWBELL", "RIM"]),
    ("KIT ROCK", "ROCK", ["KICK", "RIM", "TOM LOW", "SHAKER", "SNARE", "HAT", "OPEN HAT", "TOM MID",
                          "CLAP", "TOM HIGH", "CRASH", "RIDE"]),
    ("KIT LATIN", "LATIN", ["CONGA LOW", "CLAVE", "BONGO", "SHAKER", "CONGA HIGH", "SHAKER", "CLAVE", "COWBELL",
                            "RIM", "BONGO", "RIM", "KICK"]),
    ("KIT TOY", "TOY", ["KICK 808", "BLIP", "ZAP", "HAT", "NOISE", "BLIP", "OPEN HAT", "ZAP HIGH",
                        "CLAVE", "BLIP LOW", "CLAP", "HAT"]),
]
GM = {"KICK": 36, "KICK 808": 35, "SNARE": 38, "SNARE 808": 40, "CLAP": 39, "HAT": 42, "OPEN HAT": 46,
      "TOM LOW": 41, "TOM MID": 45, "TOM HIGH": 48, "RIM": 37, "COWBELL": 56, "CLAVE": 75, "CONGA LOW": 64,
      "CONGA HIGH": 63, "BONGO": 61, "SHAKER": 70, "RIDE": 51, "CRASH": 49, "ZAP": 54, "ZAP HIGH": 81,
      "BLIP": 76, "BLIP LOW": 77, "NOISE": 39}


# the 8 factory ensembles: (instrument name, octave) for players 1..16
def V(*pairs):
    return [(n, o) for n, o in pairs]


PRESETS = [
    ("HOME KEYS", V(("PIANO", 0), ("VIBRAPHONE", 0), ("E.PIANO", 0), ("MUSIC BOX", 0), ("CELESTA", 0), ("FLUTE", 0),
                    ("CLARINET", 0), ("SAX", 0), ("ORGAN", 0), ("BRASS", 0), ("STRINGS", 0), ("MARIMBA", 0),
                    ("GUITAR", 0), ("E.BASS", 0), ("SYN BASS", 0), ("XYLOPHONE", 0))),
    ("MALLETS", V(("MARIMBA", 0), ("XYLOPHONE", 0), ("VIBRAPHONE", 0), ("MUSIC BOX", 0), ("MARIMBA", -1),
                  ("CELESTA", 0), ("VIBRAPHONE", -1), ("MUSIC BOX", -1), ("CELESTA", -1), ("MARIMBA", 1),
                  ("VIBRAPHONE", 1), ("XYLOPHONE", -1), ("MARIMBA", -1), ("MARIMBA", -2), ("VIBRAPHONE", 0),
                  ("E.BASS", 0))),
    ("WINDS", V(("FLUTE", 0), ("CLARINET", 0), ("SAX", 0), ("HARMONICA", 0), ("TRUMPET", 0), ("FLUTE", -1),
                ("CLARINET", -1), ("BRASS", 0), ("PAN FLUTE", 0), ("TRUMPET", 1), ("SAX", -1), ("PAN FLUTE", -1),
                ("BRASS", 1), ("CLARINET", 1), ("HARMONICA", -1), ("SYN BASS", 0))),
    ("ORGANS", V(("ORGAN", 0), ("PIPE ORGAN", 0), ("ACCORDION", 0), ("HARPSICHORD", 0), ("ORGAN", -1),
                 ("E.PIANO", 0), ("ACCORDION", -1), ("PIPE ORGAN", 1), ("HARPSICHORD", 1), ("PIANO", 0),
                 ("HARPSICHORD", -1), ("ORGAN", 1), ("ACCORDION", 1), ("E.BASS", 0), ("PIPE ORGAN", -1),
                 ("PIANO", -1))),
    ("STRINGS", V(("STRINGS", 0), ("PIZZICATO", 0), ("VIOLIN", 0), ("STRINGS", -1), ("PIZZICATO", 1), ("GUITAR", 0),
                  ("VIOLIN", -1), ("PIZZICATO", -1), ("GUITAR", 1), ("STRINGS", -2), ("PIZZICATO", 0),
                  ("GUITAR", -1), ("STRINGS", 1), ("E.BASS", 0), ("SYN BASS", 0), ("PIZZICATO", -2))),
    ("SYNTH", V(("SYN LEAD", 0), ("VOICE", 0), ("SYN BASS", 0), ("SYN LEAD", -1), ("E.PIANO", 1), ("VOICE", 1),
                ("SYN LEAD", 1), ("ORGAN", 0), ("VOICE", -1), ("HARPSICHORD", 0), ("SYN LEAD", 0), ("E.PIANO", 0),
                ("VIBRAPHONE", 0), ("SYN BASS", -1), ("E.BASS", 0), ("MUSIC BOX", 0))),
    ("TOY BOX", V(("MUSIC BOX", 0), ("CELESTA", 0), ("XYLOPHONE", 0), ("KIT TOY", 0), ("MUSIC BOX", -1),
                  ("HARMONICA", 0), ("PIANO", 1), ("VIBRAPHONE", 0), ("XYLOPHONE", -1), ("MUSIC BOX", 1),
                  ("CELESTA", -1), ("PIZZICATO", 1), ("ACCORDION", 0), ("SYN BASS", 0), ("KIT POP", 0),
                  ("MUSIC BOX", -2))),
    ("RHYTHM", V(("KIT POP", 0), ("KIT ROCK", 0), ("KIT LATIN", 0), ("KIT TOY", 0), ("MARIMBA", 0),
                 ("GUITAR", 0), ("E.PIANO", 0), ("VIBRAPHONE", 0), ("KIT LATIN", 0), ("KIT POP", 0), ("STRINGS", 0),
                 ("MUSIC BOX", 0), ("KIT ROCK", 0), ("E.BASS", 0), ("SYN BASS", 0), ("KIT TOY", 0))),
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
    w = WAVES[d["wave"]]
    pw, hi, lo = PULSE_SHAPE.get(d["wave"], (0.5, 0, 0))
    assert 0 <= d["bits"] <= 16 and 1 <= d["hold"] <= 8, d["name"]
    qmask = -1 if not d["bits"] else -(1 << (16 - d["bits"]))
    vib = round((2 ** (d["vib"] / 1200) - 1) * 65536)
    vinc = round(d["vrate"] * 2 ** 32 / (FS / CTL)) if d["vib"] else 0
    vdel = round(d["vdel"] * FS / 1000 / CTL)
    assert vdel < 65536 and vib < 65536, d["name"]
    return (f'    {{{d["oct"]}, {round(d["ratio"] * 256)}u, {round(d["ipk"] * IDX_K)}, {round(d["isus"] * IDX_K)}, '
            f'{coef(d["idec"])}u, {att}u, {coef(d["d"])}u, {round(d["s"] * Q24)}u, {coef(d["r"])}u, '
            f'{round(d["gain"] * 4096)}u, {fixed}u, {round(d["pamt"] * 256)}u, {coef(d["pdec"])}u, '
            f'{round(d["noise"] * 32767)}, {na}, {1 if d["nhp"] else 0}, {round(d["tone"] * 32767)}, '
            f'{w}, {d["hold"]}, {qmask}, {round(pw * 2 ** 32)}u, {hi}, {lo}, {round(d["sub"] * 32767)}, '
            f'{vib}u, {vinc}u, {vdel}u}},   /* {d["name"]} */')


def main():
    names = [d["name"] for d in INSTRUMENTS] + [k[0] for k in KITS]
    assert len(names) == 30 and len(set(names)) == 30, names
    assert all(len(n) <= 11 for n in names) and all(len(d["short"]) <= 5 for d in INSTRUMENTS)
    sounds = INSTRUMENTS + [PULSE] + DRUMS
    snd_idx = {d["name"]: i for i, d in enumerate(sounds)}
    assert len(snd_idx) == len(sounds)
    demo = [parse(l) for l in DEMO.strip().splitlines()]
    for ev, t in demo:
        assert t % EIGHTH == 0 and len(ev) <= 32 and t <= 8 * 4 * PPQN, (ev, t)
    out = ["/* SPDX-License-Identifier: GPL-3.0-only */",
           "/* Written by tools/gen_inc.py: change that, not this. The sounds (a cheap keyboard of the 90s: 26 instruments",
           " * that play the notes, 4 drum kits), the kits, the 8 factory ensembles, and the DEMO piece (MINIMALISM's own:",
           " * no score is in the firmware; the web app sends In C or any MIDI file's fragments). */",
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
           "    uint8_t wave;               /* the carrier: 0 sine, 1 square, 2 pulse 25 %, 3 pulse 12.5 %, 4 saw */",
           "    uint8_t hold;               /* a new sample every hold frames (the low sample rate) */",
           "    int32_t qmask;              /* the wave's bits (AND) */",
           "    uint32_t pw; int16_t whi, wlo;   /* the pulse family: high below pw, its two levels */",
           "    int16_t sub_q15;            /* the modulator heard as a square */",
           "    uint16_t vib_q16; uint32_t vib_inc; uint16_t vib_del;   /* vibrato: depth, LFO step, delay (control steps) */",
           "} inc_snd_t;",
           "",
           f"#define INC_PPQN {PPQN}u", f"#define INC_EIGHTH {EIGHTH}u",
           f"#define INC_NINSTR {len(names)}u              /* 0..{len(INSTRUMENTS) - 1} play the notes, then the kits */",
           f"#define INC_NMELODIC {len(INSTRUMENTS)}u",
           f"#define INC_SND_PULSE {snd_idx['PULSE']}u",
           f"#define INC_NPRESET {len(PRESETS)}u", ""]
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
    assert all(len(p[0]) <= 11 for p in PRESETS)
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
    out.append("")
    out.append(f'#define INC_DEMO_NAME "{DEMO_NAME}"')
    out.append(f"#define INC_NDEMO {len(demo)}u")
    out.append("static const inc_ev_t INC_DEMO_EV[] = {   /* the DEMO piece's fragments: {note, velocity, start, duration} */")
    ofs = [0]
    for i, (ev, t) in enumerate(demo):
        out.append(f"    /* {i + 1:2} */ " + " ".join(f"{{{n}, {v}, {s}, {d}}}," for n, v, s, d in ev))
        ofs.append(ofs[-1] + len(ev))
    out.append("};")
    out.append(f"static const uint8_t INC_DEMO_FRAG_EV[{len(demo) + 1}] = {{" + ", ".join(map(str, ofs)) + "};   /* first event of each */")
    out.append(f"static const uint16_t INC_DEMO_LEN[{len(demo)}] = {{" + ", ".join(str(t) for _, t in demo) + "};   /* ticks */")
    Path(__file__).resolve().parent.parent.joinpath("firmware/src/inc_tables.h").write_text("\n".join(out) + "\n", newline="\n")
    print(f"inc_tables.h: {len(names)} instruments, {len(DRUMS)} drums, {len(PRESETS)} ensembles, DEMO {len(demo)} fragments")


if __name__ == "__main__":
    main()
