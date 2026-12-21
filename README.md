<p align="center"><img src="assets/logo.svg" width="96" alt="MINIMALISM"></p>

# MINIMALISM

**Minimal music on the M-VAVE FM-1: Terry Riley's *In C* (1964) and pieces of your own, for 16 players, 16 voices
and 16 MIDI channels.**

Sixteen players work through Riley's 53 fragments, each at its own pace. A player repeats its fragment, moves on
when it chooses, and stays within a set number of fragments of the slowest player. A high C pulse in eighths runs
underneath. Each player has its own voice, chosen from 30 instruments (4 of them drum kits), and sends on its own
MIDI channel, so a DAW can record the ensemble or play it with other sounds. The FM-1's 16 white keys are the 16
players.

Beyond In C you can write your own fragments, arrange them (and Riley's) into pieces of your own, and keep 8
ensembles:

- **Fragments:** In C's 53 (protected) and 64 user slots, U1–U64, each up to 32 notes and 8 bars.
- **Pieces:** a list of up to 64 fragments and a number of voices (1–16). IN C itself is a protected piece; PIECE
  1–8 are yours. Every piece plays by Riley's rules: repeats, spread, HOLD, taps.
- **Ensembles:** E1–E8, each voice's instrument, octave, level, mute and solo.

Edits are heard at once and kept until you SAVE them; a `*` marks them.

<p align="center"><img src="docs/screen.png" width="240" alt="The main screen: the piece, the ensemble, the selected voice, 16 players and the fragment each one plays"> <img src="docs/mixer.png" width="240" alt="The mixer: four channel strips"> <img src="docs/roll.png" width="240" alt="The fragment editor: fragment 23, its notes on a grid of pitch and time"></p>
<p align="center"><img src="docs/editor.png" width="240" alt="The fragment editor writing a new fragment, U1"> <img src="docs/arrange.png" width="240" alt="The arranger: PIECE 1, a list of U1, U1 and #7"> <img src="docs/save.png" width="240" alt="The SAVE page: FRAGMENT, U1 to U1"></p>

## Playing it

| Control | What it does |
| --- | --- |
| **PLAY** | Start / stop. Stopping keeps every player's place. After the end, PLAY starts the piece again. |
| **REC** | Start the piece from the top. |
| **White key, tap** | That player moves on to its next fragment at the end of its current repeat (a yellow frame shows the press is waiting). |
| **White key, hold 2 s** | HOLD on / off. A held player keeps repeating its fragment: double orange frame, its key glows. A tap still moves it on. The spread ignores held players, so the others can leave them behind. |
| **PRESETS** | Ensemble 1–8. Choosing another one drops its unsaved edits (a `*` after the name marks them). |
| **SAVE** | The SAVE / LOAD page: SELECT picks what (SAVE: ENSEMBLE, PIECE, FRAGMENT, then LOAD: the same three; it starts on saving what the page you came from is about), ALGORITHM the slot. SAVE again does it, any page button leaves. LOAD PIECE plays IN C or PIECE 1–8 from the top, LOAD ENSEMBLE is the same as PRESETS, LOAD FRAGMENT puts one into the editor; a load lets go of unsaved edits. Saving to another slot is a copy; a protected one (In C, its fragments) can only be saved to a user slot. While playing, the flash write waits for the stop. SAVE is lit while anything has edits. |
| **SELECT** | The selected voice 1–16 (white frame on the grid, line 3 of the screen). |
| **ALGORITHM** | The selected voice's instrument (30). |
| **OCT− / OCT+** | The selected voice an octave down / up (−3 … +3; the button is lit when it is not 0). |
| **HOME** | The players' grid. KNOB 1 / 2: fewest / most repeats, per 4-beat bar (shorter fragments repeat more, longer ones less, at least once; default 8–20). KNOB 3: the spread, how many fragments the players may drift apart (default 3). KNOB 4: tempo (40–240 BPM). |
| **GLO** | The MIXER, 4 pages of 4 voices; GLO again moves to the next page (after 13–16 back to 1–4). KNOB 1–4 set the levels. The white keys mute and unmute their voices; a muted voice's key is lit. HOME goes back. |
| **SEL + white key** | Mute that player from any page. A muted player keeps playing silently, with no sound and no MIDI. Hold SEL to see the mutes on the keys. |
| **SEQ + white key** | Solo that player (more than one can be soloed). Hold SEQ to see the solos. |
| **SEL** (a tap) | ARRANGE the piece. KNOB 1: the piece (IN C, PIECE 1–8; it starts from the top). KNOB 2: its voices (1–16). SELECT: a place in its list (the last, **+**, adds one). ALGORITHM: the fragment at that place, from In C's and your non-empty slots. OCT−: take it out. OCT+: copy it after itself. SEQ: edit the fragment there (on **+**: a new one, in the first empty slot). KNOB 4: tempo. Places with a player on them are lit. |
| **SEQ** (a tap) | The FRAGMENT editor, a piano roll: pitch up, time across, the cursor a blue column. It opens on the selected voice's fragment (or the arranger's) with that voice's instrument; unsaved edits stay. SELECT: the fragment (#1–#53, U1–U64). Any key writes a note at the cursor (its length and velocity from KNOB 2 / 3) and moves the cursor on. KNOB 1: the cursor (16ths). KNOB 2 / 3: length / velocity, also of the note under the cursor (white). KNOB 4: the fragment's length (eighths, up to 8 bars). FX: delete the note under the cursor. ARP: a rest. OCT− / OCT+: the keys' octave. ALGORITHM: the instrument heard here (not the ensemble's). PLAY stops the piece and loops only this fragment, edits included (audio only, no MIDI); PLAY again stops it. A key you write is heard. SEQ goes back. |
| **EDIT** | SETTINGS: KNOB 1 pulse on/off, KNOB 2 auto (players move on by themselves; off = only your taps move them), KNOB 3 SYNC AUTO / INTERNAL. It also shows the audio interrupt's worst-case time. EDIT again or HOME goes back. |
| **HOME, held 5 s** | HELP for the page you were on (6 pages: the players, the mixer, arranging, fragments, save / load, settings). SELECT steps through them; any button goes back to that page and does nothing else. |
| **MASTER** | Volume. |

An ensemble stores each voice's instrument, octave, level, mute and solo. The repeats, the spread, the tempo and the
SETTINGS are not part of it; they are kept by themselves. The factory ensembles: ORIGINAL, MALLETS, WINDS, KEYS,
STRINGS, SYNTH, GAMELAN, DRUMS (presets saved before there were ensembles carry over as these 8).

**Making a piece:** SEL, KNOB 1 to an empty PIECE. SEQ on **+** opens a new fragment: play its notes in, SAVE, SAVE.
SEQ back to the arranger, ALGORITHM puts a fragment on **+** (yours or Riley's), SELECT on, again. KNOB 2 sets the
voices; SAVE, SAVE keeps the piece. To change one of In C's fragments, open it in the editor and SAVE it into a user
slot: the copy is yours.

Every player behaves the same way from the first bar to the last. Before it comes in, a player rests for a random
0 to max bars (KNOB 2), counted in silent repeats of #1 so it enters on #1's grid; a tap brings it in at once, and
HOLD keeps it resting. While it rests it counts as being on #1 for the spread. At #53 it plays its min to max bars
like on any other fragment, then stops, without waiting for the others. When the last player stops, the piece ends. The same goes for every piece, with its own first and last fragment.
With auto off, a player comes in, moves on and stops only when its key is tapped. With the default repeats, a
performance runs about 27 minutes at 120 BPM. Riley's directions allow anything from about 15 minutes to over an hour.

**Instruments:** marimba, vibes, e-piano, glockenspiel, bell, flute, clarinet, oboe, organ, brass, strings, kalimba,
harp, bass, sub bass, celesta, xylophone, bassoon, horn, clav, harpsichord, pizzicato, synth lead, synth pad, pluck,
steel drum, and the kits 808, ROCK, LATIN and GLITCH. A kit plays a drum for each note name: in the 808 kit C is the
kick, D a low tom, E the snare, F the closed hat, F# the open hat, G a clap, A a mid tom, Bb a cowbell, B a rim
(`KITS` in `tools/gen_inc.py` has all four).

**MIDI out (USB):** player *n* sends on channel *n* (1–16), at the pitch it sounds (its octave included); a kit
sends the General MIDI drum note of each drum. A mixer level change sends CC 7 on that channel, and so does every
start and every ensemble change. Stopping sends CC 123 on all 16 channels. The pulse is internal only. **MIDI in:** a
MIDI clock sets the tempo, and START begins the piece from the top.

**SMK-37:** `./build.sh --board smk37` builds the same firmware. The 16 pads are the players, and their colours show
what each one is doing. It builds and passes the host tests but has not been tried on a unit yet.

## Building and installing

As for Dinghy. On Windows, use WSL. The first time:

```
tools/get_toolchain.sh
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
pip3 install Pillow mido python-rtmidi
```

Then:

```
tests/run_host.sh tests/scripts/inc.txt     # on this computer: build/host/minimalism.wav and the screens as PNG
./build.sh                                  # -> build/minimalism.fwsc        (identity FM-1_1619143)
./build.sh --board smk37                    # -> build/minimalism-smk37.fwsc  (SMK-37 Pro_1619143)
sh tests/run_tests.sh                       # everything (after building both, the FM-1 last)
python3 tools/fm1_install.py --info         # what the FM-1 runs now
python3 tools/fm1_install.py build/minimalism.fwsc
```

If anything goes wrong, hold **OCT−** while switching on to get the USB rescue.

## Where things are

```
firmware/src/minimalism.c         the app: keys, mixer, screen, LEDs, settings; the audio ISR
firmware/src/inc_engine.h   the ensemble: fragments, repeats, the spread, HOLD, taps, the pulse  (no FM-1 calls)
firmware/src/inc_voice.h    the 17 voices: two operators, a pitch drop, filtered noise           (no FM-1 calls)
firmware/src/inc_tables.h   the score, the sounds, the kits, the presets (tools/gen_inc.py)      (no FM-1 calls)
tests/inc_engine_test.c     whole performances: the spread, HOLD, taps, mute, no stuck notes
firmware/src/platform.c     Dinghy's plumbing, unchanged
```

The three `inc_*` files touch no hardware, so a VIBE FM port can reuse them as they are.

## Credits

- ***In C*** is by **Terry Riley** (1964). This firmware is one realization of it. The rights in the composition stay with the composer.
- The transcription of the 53 fragments follows [teropa/in-c](https://github.com/teropa/in-c) `src/score.json` (ISC), with the score's ties joined.
- Built on [**Dinghy**](https://github.com/zvenson/dinghy) by zvenson, on [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments) and [SLOOP](https://github.com/isod89/sloop-fm1) (isod89); the SMK-37 layer by M. Geisler (genkigenki). See [LICENSING.md](LICENSING.md).
- Dinghy's own documentation is in `docs/`: [API.md](docs/API.md), [RULES.md](docs/RULES.md), [SMK37.md](docs/SMK37.md).

GPL-3.0-only. Not made or endorsed by M-VAVE.
