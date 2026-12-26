# Changelog

Every MINIMALISM release. Identity: FM-1_1619143 (SMK-37 Pro_1619143, Elite_1619143, MKE-P37_1619143) for every release. Dinghy's history, which MINIMALISM is built on,
follows below its own heading.

## Unreleased

- **The Vibe chops MIDI files itself.** K5 opens CHOP: a `.mid` from a folder, the card or a USB stick (or dropped onto
  the plugin), one voice of it on a piano roll, cut every 1 beat to 8 bars or at rests, cuts set by hand, a fragment
  heard looped, then MAKE puts it into a PIECE. The fragments are kept (`pool.bin`). The same cutting as the web app
  (`tests/chop_test.mjs`).
- **Vibe: DATA stays on the ensembles.** A click on a value in the web player or the plugin switched FOCUS on, and DATA
  then turned that value instead.
- **Web app: MIDI files with SysEx in a track** were misread from there on (notes hours late). Fixed.
- **The Vibe: ARRANGE and SAVE / LOAD.** K4 opens ARRANGE (the piece 1–8, its voices, the places, the fragment at a
  place; OUT, COPY, ADD, TOP). MENU opens SAVE / LOAD for the 8 ensembles and 8 pieces, kept with `vibe_store_*`; the
  piece being worked on comes back after a restart (`VIBE_EV_SAVE`). DATA loads the saved ensemble.
- **The web app on GitHub Pages** (<https://wiggismodular.github.io/minimalism/>, `.github/workflows/pages.yml`), with the
  newest release's FM-1 package beside it.
- **A firmware section in the web app**: Felucca's web installer (as Modular-1 carries it) in the page. It installs
  MINIMALISM (on the site: the newest release in one click; anywhere: a `.fwsc` you choose), finishes an interrupted
  write, and goes back to the stock V15. `tests/flasher_test.mjs`: against a simulated FM-1; on a real one, its check
  step, the loader and its resume wrote 0.1 whole.
- **A VIBE section in the web app:** the Vibe (`minimalism.wasm`, the plugin's `.zip`) from the site, and the VIBE
  Playground to drop it on; once the hub lists it, the Playground opens it directly (the site's daily build reads the
  Playground's list for its id).

## 0.1 – 2026-12-26

**MINIMALISM, first version** (called IN C while it was being made). Minimal music by the rules of Terry Riley's In C,
for 16 players and a pulse, on Dinghy 0.6.1.

- **The UI on Foundation's framework** ([Foundation](https://github.com/BridgeTech-Agent-Lab/foundation) `foundation-v1.0.8`,
  MPL-2.0, in `framework/` as it came; `foundation.snapshot`, `docs/foundation-conformance.md`). The pages go through
  its page router (the MIXER a family of 4; SAVE and HELP modal). The buttons' lit and glow come from its LED
  compositor; the screen's redraws use its display signatures; the knobs' ranges are its control descriptors. HELP
  has a 7th page, CREDITS, from its Credits renderer. Everything else looks, sounds and lights as before, frame for
  frame on the host. One fix: ARP no longer stays lit in the editor after a play-through. The platform is still
  Dinghy's. `tests/run_tests.sh` runs Foundation's framework tests and `tests/scripts/pages.txt`.
- **The screen, overhauled:** a bigger letter (FONT_M, 10 x 20, from misc-fixed, public domain; `tools/gen_font_m.py`),
  the piece's title big and centred, and under every page two rows for K1-K4: what each does now and its value. HOME's
  players are two rows of 8 (V1-V8, V9-V16), half as tall. SAVE / LOAD: SAVE and LOAD lit at the top, the three things
  listed with their slots, the chosen one on a bar, and what happens and what to press at the foot. The arranger is
  4 across; the editor's status line moved to the K rows. HELP keeps the small letter.
- The update screen (the loader's) no longer shows thefirmwarehub.com at the foot.
- **A native Vibe** (`vibe/minimalism/`, built with the VIBE FM SDK): the same ensemble, voices and sounds on the VIBE FM
  plugin, the Playground and the VIBE hardware. The 16 RGB pads are the players, all 16 on one page, A / B / DATA the
  player, its instrument, the ensemble; every setting a DAW parameter, the DAW's transport and tempo lead, the players
  its mixer; MIDI out per player. `vibe/build.sh`; vibe-check PASSED.
- `fmhub.json` as the Firmware Hub reads it: kind `groove`, the FM-1 (the SMK-37 once it has been tried on a unit), sounds all synthesised.
- **The web app, `web/minimalism.html`:** one page, in the releases next to the packages. It sends Riley's In C, or
  any MIDI file chopped into fragments (a track's channel; chords to one note; every beat, 1–8 bars or at the rests;
  cuts added by a click), into the FM-1's slots and a piece, over Web MIDI SysEx while it plays, or as a .syx file.
  The firmware's side: `ml_link.h` (`F0 7D 4D 4E`: hello, put / get a fragment, put / get a piece, save).
  It previews the MIDI file (the whole file, a voice, or a voice as the FM-1 plays it, a playhead on the timeline),
  and takes the FM-1's own limits from its HELLO: protocol 2's 512 slots, 256 places a piece (14-bit counts and
  slots) and its pool of notes; protocol 1 (128 slots, 64 places) still works.
- **No score in the firmware.** In C's 53 fragments live only in the web app. A new FM-1 has MINIMALISM's own DEMO
  piece in PIECE 1. Saved pieces of the earlier builds keep their user fragments (In C's places in them are dropped);
  the ensembles start again from the new factory ones.
- **The sounds of a cheap 90s keyboard:** naive square, pulse and saw waves beside the FM, a sample held for 2–4
  frames (22, 15, 11 kHz), 5–8 bits, late vibrato, a second oscillator for organs and reeds. 26 instruments (PIANO
  ... VOICE), the kits POP, ROCK, LATIN, TOY; the 8 ensembles HOME KEYS, MALLETS, WINDS, ORGANS, STRINGS, SYNTH, TOY
  BOX, RHYTHM. `tests/sound_tour.c` plays them all.
- 128 fragment slots (U1–U128, In C takes 53); pieces have names (IN C shows as such).
- 16 players walk through a piece's fragments (In C: the 53). Each one rests 0..max bars before the first and plays
  the last min..max times, then stops, as it does with every fragment between. The repeats (as they are, whatever
  the fragment's length) and the spread are set on HOME; a held player does not count for the spread.
- The end of a piece (EDIT, KNOB 4): AFTER THE LAST (the players wait on the last fragment until all are
  there, then finish), EVERY VOICE OUT, LOOP FROM THE TOP (each player starts again from the first on its own).
- The buttons that do something on the current page glow dimly (FM-1).
- 30 instruments: 26 that play the notes and 4 drum kits (a note's name picks the drum), plus the high C pulse.
- Pieces, fragments and ensembles: 128 fragments (32 notes, 8 bars), 8 pieces (up to 64 fragments, 1-16 voices, a
  name), 8 ensembles (instrument, octave, level, mute, solo for each voice). Every piece plays by In C's rules.
- SEL: the arranger. SEQ: the fragment editor (step entry with the keys, a piano roll). SAVE: a page to save an
  ensemble, a piece or a fragment into any slot (a copy, when it is another one), and to load one.
- SELECT picks a voice, ALGORITHM its instrument, OCT- / OCT+ its octave.
- MIDI out: player n on channel n (kits: General MIDI drum notes), CC 7 from the mixer, CC 123 on stop. A MIDI
  clock leads; START from the top.
- White keys: tap = next fragment, hold 2 s = HOLD. In the mixer they mute; SEL + key mutes anywhere, SEQ + key solos.
- GLO: the mixer, GLO again = the next of its 4 pages. EDIT: pulse, auto, sync, the end, the ISR time.
- Notes sound 90 % of their length, so long and repeated notes stay apart (also on MIDI out).
- HOME held 5 s: HELP, a page for each page (SELECT: the next).
- In the editor PLAY plays only that fragment, looped, while the ensemble waits in place.
- SMK-37: the same build, pads as players (built and host-tested, not tried on a unit).

# Dinghy's changelog

Every Dinghy release. The packages and their build attestations are on the
[releases page](https://github.com/zvenson/dinghy/releases); the Firmware Hub installs them
([thefirmwarehub.com](https://thefirmwarehub.com)). Identity: FM-1_99Y (SMK-37 Pro_99Y) for release 0.Y.

## 0.6.1 – 2026-11-26

**The newer FM-1s' screen.** The units with the FM-1 / M-VAVE logo under the screen (most with the UC25HQ80 flash,
0xB36014) showed washed-out colours, no reds, or a blank screen. Until now Dinghy sent the ST7789V only a reset, the
colour format, the scan direction and inversion; everything else stayed at the panel's own defaults, which the first
FM-1s happen to get right and the newer panels do not.

- **M-VAVE's own register values, in M-VAVE's order** (`firmware/src/lcd.c`): display off, sleep out, porch, gate,
  VCOM, the supplies (LCM, VDV/VRH), 60 Hz, both gamma curves, then pixel format, scan, one data line (E7) and full
  brightness (51), inversion, normal mode. The display clock stays at 12 MHz, M-VAVE's own.
- Found and measured by **Jake Handy** for h1 ([jakehandy/h1](https://github.com/jakehandy/h1), 0.3.1) – thank you.
- **Your fork:** take `lcd.c`'s new `LCD_SEQ` (the FM-1 branch). Nothing else changes; the first FM-1s look as before.
- **Any other FM-1 firmware** (fm1-base, Felucca forks): [docs/NEWER-FM1-SCREEN.md](docs/NEWER-FM1-SCREEN.md).

## 0.6 – 2026-11-24

The basics OberVave has grown, brought over as the kit: headers you include after `platform.c` when you want them.
`dinghy.c` uses all of them, so a fork starts with an instrument that behaves like one.

- **MIDI clock sync** (`kit_clock.h`): the clock and transport are taken where they arrive (`MIDI_RT_HOOK` in
  `usb.c` and `midi_uart.c`), never when the main loop gets round to them, so a redraw cannot move a beat. The master's
  tempo is measured in rendered frames and our beat held on its quarters by OberVave 3.5.4's PI loop: 5 minutes at odd
  tempos with jitter, no drift (`tests/clock_sync_test.py`). A tick 24 times a quarter in the audio ISR, to the
  frame (`CLOCK_TICK`). SYNC AUTO (a clock that comes in leads) or INTERNAL. START / CONTINUE from the top, STOP.
- **Our own tempo and transport**: PLAY starts and stops it, tap tempo, 40..240 BPM, kept in flash.
- **MIDI basics** (`kit_midi.h`): the channel (OMNI or 1..16, in and out), pitch bend (slewed, +-2 semitones),
  the mod wheel (a vibrato in Dinghy), the sustain pedal (CC 64), volume (CC 7), all notes off (CC 120 / 123),
  program change and every other CC handed to the app.
- **FM-1 Mirror** (`kit_mirror.h`, Patrick F. Kellogg's `screen_mirror`, MIT): the screen live and big on a computer.
- **Backup** (`kit_backup.h`): settings, blobs and slots to a file and back over SysEx, OberVave's protocol with a tag
  of the firmware's own (Dinghy: `DY`).
- **VIBE LINK** (`kit_link.h`, FM-1): the FM-1 as the VIBE FM's controller, beside the sound (ON) or instead of it
  (CONTROL).
- **The GLOBAL page** in `dinghy.c` (GLO): MIDI channel, SYNC, tempo, a click on the beat, REC = tap tempo, SELECT =
  VIBE LINK. 0.5's settings (octave, channel) come over.
- Tests: `tests/scripts/basics.txt`, `tests/clock_sync_test.py`, `tests/backup_test.c` in `tests/run_tests.sh`.
- USB audio is unchanged: the FM-1 is a 16-bit stereo audio input at 44.1 or 48 kHz for any DAW or phone.

## 0.5 – 2026-11-07

- Newer FM-1s' flash chip, the UC25HQ80 (JEDEC 0xB36014), beside the Puya (0x856014): before, a firmware built on
  Dinghy saved to RAM only on them.
- CI: only the release builds are attached and attested; the `.fwsc` files reach the release again.

## 0.4 – 2026-10-23

OberVave's platform: the TRS MIDI IN, clock and transport to the app, the MIDI channel, blobs and slots, `LCD_IDLE`,
the update loader's screen, the SMK-37 (Pro, Elite, MKE-P37), the test suite, and a CI release with attestation.
The README's "Build your own", step by step.

## 0.3 – 2026-10-09

A key stops the note it started (an octave change while it was held left it hanging); host mode runs a script file
and films at a frame rate. Tested on the FM-1: install, MIDI in, USB audio at 44.1 / 48 kHz, keys, screen, the octave
in flash, and back to another firmware through the hub.

## 0.2 – 2026-10-09

The logo (the designburg signet in dark purple) and lilac as the screen's accent; the credits (based on Felucca, its
platform as SLOOP carries it).

## 0.1 – 2026-10-09

The first: a 4-voice sine on Felucca's platform, as SLOOP carries it.
