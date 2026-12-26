<p align="center"><img src="assets/logo.svg" width="96" alt="MINIMALISM"></p>

# MINIMALISM

**Minimal music on the M-VAVE FM-1, by the rules of Terry Riley's *In C* (1964): 16 players, 16 voices and 16 MIDI
channels, sounding like a cheap keyboard from the 90s.**

Sixteen players work through a piece's fragments, each at its own pace. A player repeats its fragment, moves on
when it chooses, and stays within a set number of fragments of the slowest player. A high C pulse in eighths runs
underneath. Each player has its own voice, chosen from 30 instruments (4 of them drum kits), and sends on its own
MIDI channel, so a DAW can record the ensemble or play it with other sounds. The FM-1's 16 white keys are the 16
players.

The firmware has no score in it. **The web app, [`web/minimalism.html`](web/minimalism.html)**, a single page that
works offline, sends Riley's *In C* to the FM-1, or chops any MIDI file into fragments (one voice of it: a track's
channel) and sends those as a piece. A new FM-1 starts with MINIMALISM's own DEMO piece in PIECE 1.

- **Fragments:** 128 slots, U1–U128, each up to 32 notes and 8 bars, one note at a time. *In C* takes 53.
- **Pieces:** PIECE 1–8, each a list of up to 64 fragments, a number of voices (1–16) and a name. Every piece plays
  by Riley's rules: repeats, spread, HOLD, taps.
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
| **SAVE** | The SAVE / LOAD page: SELECT picks what (SAVE: ENSEMBLE, PIECE, FRAGMENT, then LOAD: the same three; it starts on saving what the page you came from is about), ALGORITHM the slot. SAVE again does it, any page button leaves. LOAD PIECE plays PIECE 1–8 from the top, LOAD ENSEMBLE is the same as PRESETS, LOAD FRAGMENT puts one into the editor; a load lets go of unsaved edits. Saving to another slot is a copy. While playing, the flash write waits for the stop. SAVE is lit while anything has edits. |
| **SELECT** | The selected voice 1–16 (white frame on the grid, line 3 of the screen). |
| **ALGORITHM** | The selected voice's instrument (30). |
| **The buttons** | Every button that does something on the current page glows dimly; it lights fully while it is on (its page, SAVE with edits, PLAY on the beat). On the SMK-37 the buttons stay as before. |
| **OCT− / OCT+** | The selected voice an octave down / up (−3 … +3; the button is lit when it is not 0). |
| **HOME** | The players' grid. KNOB 1 / 2: fewest / most repeats of a fragment, counted as they are, whatever its length (default 8–20). KNOB 3: the spread, how many fragments the players may drift apart (default 3). KNOB 4: tempo (40–240 BPM). |
| **GLO** | The MIXER, 4 pages of 4 voices; GLO again moves to the next page (after 13–16 back to 1–4). KNOB 1–4 set the levels. The white keys mute and unmute their voices; a muted voice's key is lit. HOME goes back. |
| **SEL + white key** | Mute that player from any page. A muted player keeps playing silently, with no sound and no MIDI. Hold SEL to see the mutes on the keys. |
| **SEQ + white key** | Solo that player (more than one can be soloed). Hold SEQ to see the solos. |
| **SEL** (a tap) | ARRANGE the piece. KNOB 1: the piece (PIECE 1–8; it starts from the top). KNOB 2: its voices (1–16). SELECT: a place in its list (the last, **+**, adds one). ALGORITHM: the fragment at that place, from the slots in use. OCT−: take it out. OCT+: copy it after itself. SEQ: edit the fragment there (on **+**: a new one, in the first empty slot). KNOB 4: tempo. Places with a player on them are lit. |
| **SEQ** (a tap) | The FRAGMENT editor, a piano roll: pitch up, time across, the cursor a blue column. It opens on the selected voice's fragment (or the arranger's) with that voice's instrument; unsaved edits stay. SELECT: the fragment (U1–U128). Any key writes a note at the cursor (its length and velocity from KNOB 2 / 3) and moves the cursor on. KNOB 1: the cursor (16ths). KNOB 2 / 3: length / velocity, also of the note under the cursor (white). KNOB 4: the fragment's length (eighths, up to 8 bars). FX: delete the note under the cursor. ARP: a rest. OCT− / OCT+: the keys' octave. ALGORITHM: the instrument heard here (not the ensemble's). PLAY stops the piece and loops only this fragment, edits included (audio only, no MIDI); PLAY again stops it. A key you write is heard. SEQ goes back. |
| **EDIT** | SETTINGS: KNOB 1 pulse on/off, KNOB 2 auto (players move on by themselves; off = only your taps move them), KNOB 3 SYNC AUTO / INTERNAL, KNOB 4 how the piece ends: AFTER THE LAST (a player on the last fragment keeps repeating it until every player has reached it and played its repeats there; then they all finish, each at the end of its repeat), EVERY VOICE OUT (each player plays the last fragment out and stops, the piece ends with the last one; the default) or LOOP FROM THE TOP (a player that has played the last fragment out starts again from the first on its own while the others play on; the spread counts the rounds; it plays until PLAY stops it). It also shows the audio interrupt's worst-case time. EDIT again or HOME goes back. |
| **HOME, held 5 s** | HELP for the page you were on (6 pages: the players, the mixer, arranging, fragments, save / load, settings; a 7th, CREDITS: what MINIMALISM is built on). SELECT steps through them; any button goes back to that page and does nothing else. |
| **MASTER** | Volume. |

An ensemble stores each voice's instrument, octave, level, mute and solo. The repeats, the spread, the tempo and the
SETTINGS are not part of it; they are kept by themselves. The factory ensembles: HOME KEYS, MALLETS, WINDS,
ORGANS, STRINGS, SYNTH, TOY BOX, RHYTHM.

**Making a piece on the FM-1:** SEL, KNOB 1 to an empty PIECE. SEQ on **+** opens a new fragment: play its notes in,
SAVE, SAVE. SEQ back to the arranger, ALGORITHM puts a fragment on **+**, SELECT on, again. KNOB 2 sets the voices;
SAVE, SAVE keeps the piece.

## The web app

**<https://wiggismodular.github.io/minimalism/>**, or open [`web/minimalism.html`](web/minimalism.html) itself, in
Chrome, Edge, Firefox or Opera (Web MIDI with SysEx; Safari has none), and connect the FM-1 over USB. It is one file with
nothing to install; the releases carry it next to the packages. The site is built by `.github/workflows/pages.yml` from
`main`, with the newest release's FM-1 package beside it.

**VIBE:** MINIMALISM as a native Vibe (below, "VIBE FM"): download `minimalism.wasm` from the site and drop it onto
the [VIBE Playground](https://play.thefirmwarehub.com/), or the `.zip` onto the VIBE FM VST. Once the hub lists it, the
button opens it in the Playground directly (the site's daily build looks it up in the Playground's list).

**Firmware** (the page's last section, Chrome or Edge): installs MINIMALISM on the FM-1 over USB-MIDI with Felucca's
web installer, the same update as `tools/fm1_install.py`. On the site, **Install MINIMALISM** takes the newest release;
anywhere, a `.fwsc` you choose. **Finish an interrupted write** picks up an install that was cut off (the FM-1 stays in
update mode until it is done), and the official V15 file (only that one, checked by its SHA-256) puts the stock
firmware back. `tests/flasher_test.mjs` runs it against a simulated FM-1.

1. **Source:** a MIDI file (open it or drop it), or **Use In C**: Riley's 53 fragments as they are. **Preview** plays
   the file in the browser: all of it, the chosen voice, or the chosen voice as the FM-1 will play it (one note at a
   time, on the grid, at the tempo of step 4), with a playhead on the timeline and the fragment it is in lit.
2. **Voice:** each track's channels, with their instrument, notes and range. A player plays one note at a time:
   chords become their top note, bottom note or first note.
3. **Chop:** every beat, 2 beats or 1–8 bars, or at the rests; on a grid (16ths by default), transposed if you like.
   Click the timeline to add or take out a cut. A fragment longer than 8 bars or with more than 32 notes is cut
   again (a dashed red line). Empty fragments can be skipped, repeats merged (the players repeat anyway), identical
   fragments share a slot.
4. **Fragments:** click one to hear it looped, or play them all in order.
5. **Send:** into which PIECE, its name, its voices, into the free slots or from a slot on (the slots it would
   replace show red). How many slots, places in a piece and notes it holds, the FM-1's HELLO says (with none: 512
   slots, 256 places, 4096 notes, the firmware's own; an FM-1 with MINIMALISM 0.1's protocol 1: 128 and 64). The FM-1 takes it while it plays and keeps it once it is stopped, as with a SAVE. Without Web
   MIDI, **Download .syx** and send the file with any SysEx tool.

The SysEx it speaks is in [`firmware/src/ml_link.h`](firmware/src/ml_link.h): `F0 7D 4D 4E` and a command (hello,
put / get a fragment, put / get a piece, save).

Every player behaves the same way from the first bar to the last. Before it comes in, a player rests for a random
0 to max bars (KNOB 2), counted in silent repeats of the piece's first fragment so it enters on its grid; a tap
brings it in at once, and HOLD keeps it resting. While it rests it counts as being on the first fragment for the
spread. On the last one (#53 in *In C*) it plays its min to max repeats like on any other fragment, then stops, without
waiting for the others. When the last player stops, the piece ends (or, by SETTINGS KNOB 4, they all wait on the
last and finish together, or each one starts again from the first).
With auto off, a player comes in, moves on and stops only when its key is tapped. With the default repeats, a
performance of *In C* runs about 34 to 38 minutes at 120 BPM. Riley's directions allow anything from about 15 minutes to over an hour.

**Instruments**, in the manner of a cheap home keyboard of the 90s: naive square, pulse and saw waves next to two-
operator FM, a low sample rate (22, 15 or 11 kHz, aliasing and all), 5 to 8 bits, vibrato that comes in late, a
second oscillator for the organs and reeds. PIANO, E.PIANO, HARPSICHORD, VIBRAPHONE, MARIMBA, XYLOPHONE, MUSIC BOX,
CELESTA, ORGAN, PIPE ORGAN, ACCORDION, HARMONICA, STRINGS, VIOLIN, PIZZICATO, TRUMPET, BRASS, SAX, CLARINET, FLUTE,
PAN FLUTE, GUITAR, E.BASS, SYN BASS, SYN LEAD, VOICE, and the kits POP, ROCK, LATIN and TOY. A kit plays a drum for
each note name: in the POP kit C is the kick, D a low tom, E the snare, F the closed hat, F# the open hat, G a clap,
A a mid tom, Bb a cowbell, B a rim (`KITS` in `tools/gen_inc.py` has all four). `tests/sound_tour.c` plays every one
of them into `build/host/sounds.wav`.

**MIDI out (USB):** player *n* sends on channel *n* (1–16), at the pitch it sounds (its octave included); a kit
sends the General MIDI drum note of each drum. A mixer level change sends CC 7 on that channel, and so does every
start and every ensemble change. Stopping sends CC 123 on all 16 channels. The pulse is internal only. **MIDI in:** a
MIDI clock sets the tempo, and START begins the piece from the top.

**SMK-37:** `./build.sh --board smk37` builds the same firmware. The 16 pads are the players, and their colours show
what each one is doing. It builds and passes the host tests but has not been tried on a unit yet.

## VIBE FM

`vibe/minimalism/` is MINIMALISM as a native Vibe, built with the [VIBE FM SDK](https://github.com/Vibe-FM-SDK/vibe-fm-sdk):
one `.wasm` for the VIBE FM VST plugin, the browser Playground and the VIBE hardware. The ensemble, the voices and the
sounds are the FM-1's (`inc_engine.h`, `inc_voice.h`, `inc_tables.h`, included as they are); the pages are new, for
the 480 × 320 display. The DEMO piece plays (no score is in it); you arrange it and keep your ensembles and pieces.

| | |
| --- | --- |
| **Pads 1–16** (and the lowest 16 keys) | The players, lit by what each one does (waiting, playing, HOLD, muted; white on each note). Tap: next fragment (stopped: the piece starts). Hold 2 s: HOLD |
| **A / B / DATA** | A player / its instrument / the ensemble (on ARRANGE: A the place, B the fragment there; on CHOP: the files or the cursor, the transpose) |
| **K1 – K5** (or the tabs) | PLAY (all 16 players at once; encoders: fewest and most repeats, spread, tempo), MIX (16 levels; encoders: the selected player's four), SET (pulse, auto, ending, sync), ARRANGE (encoders: the piece 1–8, its voices, the place, the fragment there; a number in a place is the players on it), CHOP (below) |
| **F1–F6** | The selected player: NEXT, HOLD, MUTE, SOLO; F5 SAVE and F6 LOAD open the menu (the OCT −/+ buttons: the octave). On ARRANGE: OUT, COPY, ADD, TOP, SAVE, LOAD |
| **MENU** (or F5 / F6) | SAVE / LOAD an ensemble (E1–E8) or a piece (1–8): A the row, B the slot, ENTER does it, RETURN goes back. A piece saved to another slot is a copy. Kept in the DAW project, the browser or on the card (`ensembles.bin`, `pieces.bin`, `work.bin`) |
| **PLAY · STOP · REC** | Start / stop / from the top |
| **The DAW** | Every setting is a parameter; its transport starts and stops the piece and leads the tempo (SYNC AUTO); the players are its mixer (`mix_<n>_level`, `_mute`, `_solo`); player *n* sends MIDI on channel *n* |

### CHOP: a MIDI file into a piece, on the device (K5)

A `.mid` comes from the VIBE's card or a USB stick, from a folder or file given to the Playground (its **Media** button,
or drop it onto the device; then **ADD** / choose it here), or dropped onto the plugin window. Up to 256 KB.

1. **The files.** A chooses, F1 (or ENTER) opens, F2 goes up, F3 adds a folder where the host can.
2. **The cuts.** One voice (a track's channel) on a piano roll, 4 bars at a time. Encoder 1: the voice. 2: cut every
   1 beat … 8 bars, or at rests. 3 (or A, by 16ths): the cursor. 4: the PIECE it goes to. B transposes (OCT−/+: by
   octaves), F3 the grid, F4 which note of a chord stays. F1 (or a second tap on the roll) sets or removes a cut at the
   cursor, LEFT / RIGHT jump from cut to cut, F2 plays the fragment there, looped.
3. **F5 MAKE.** The fragments go into free slots, the piece (16 voices, the file's name, at most 256 places) into the
   chosen PIECE, replacing what was there; the tempo is the file's. Kept at once. PLAY starts it. DEMO's fragments and
   those of other saved pieces stay.

It cuts as the web app does (empty fragments left out, immediate repeats merged, identical ones share a slot).

```
git clone https://github.com/Vibe-FM-SDK/vibe-fm-sdk ~/vibe-fm-sdk     # and Zig 0.13.0
VIBE_SDK=~/vibe-fm-sdk sh vibe/build.sh                               # -> vibe/build/minimalism.wasm, minimalism.zip
node ~/vibe-fm-sdk/tools/vibe-check.mjs vibe/build/minimalism.wasm    # PASSED
```

Drop `minimalism.wasm` onto the [Playground](https://play.thefirmwarehub.com/), or `minimalism.zip` onto the VIBE FM VST window.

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
cc -O2 -Ifirmware/src -o build/host/sound_tour tests/sound_tour.c && build/host/sound_tour   # every sound -> build/host/sounds.wav
./build.sh                                  # -> build/minimalism.fwsc        (identity FM-1_1619143)
./build.sh --board smk37                    # -> build/minimalism-smk37.fwsc  (SMK-37 Pro_1619143)
sh tests/run_tests.sh                       # everything (after building both, the FM-1 last; needs node)
python3 tools/fm1_install.py --info         # what the FM-1 runs now
python3 tools/fm1_install.py build/minimalism.fwsc
```

If anything goes wrong, hold **OCT−** while switching on to get the USB rescue.

## Where things are

```
firmware/src/minimalism.c         the app: keys, mixer, screen, LEDs, settings; the audio ISR
firmware/src/inc_engine.h   the ensemble: fragments, repeats, the spread, HOLD, taps, the pulse  (no FM-1 calls)
firmware/src/inc_voice.h    the 18 voices: waves, low sample rate, bits, vibrato, filtered noise (no FM-1 calls)
firmware/src/inc_tables.h   the sounds, the kits, the ensembles, the DEMO (tools/gen_inc.py)     (no FM-1 calls)
firmware/src/ml_link.h      the web app's SysEx: fragments and pieces in and out                 (no FM-1 calls)
web/minimalism.html         the web app, and In C's score (the only copy; tools/inc_score.py reads it for the tests)
tests/inc_engine_test.c     whole performances of In C: the spread, HOLD, taps, mute, no stuck notes
tests/chop_test.mjs                        the Vibe's chopper against the web app's
tests/web_test.mjs, tests/ml_link_test.c   the web app's chopping and frames, through the firmware's decoder
firmware/src/platform.c     Dinghy's plumbing, unchanged
framework/                  Foundation's framework (foundation-v1.0.8, MPL-2.0), as it came: the UI's pages, button LEDs,
                            redraws, the knobs' ranges and the Credits page are built on it (docs/foundation-conformance.md)
```

The `inc_*` files and `ml_link.h` touch no hardware, so a VIBE FM port can reuse them as they are.

**The UI on Foundation.** The pages, the button LEDs, the redraws, the knobs' ranges and the CREDITS page use
[Foundation](https://github.com/BridgeTech-Agent-Lab/foundation)'s framework: its page router, LED compositor, redraw
signatures, control descriptors and Credits renderer. The platform under it stays Dinghy's. `foundation.snapshot`
records the commit; [docs/foundation-conformance.md](docs/foundation-conformance.md) says what is used, what is not and
why; `tests/run_tests.sh` runs Foundation's own tests too.

## Credits

- ***In C*** is by **Terry Riley** (1964). MINIMALISM plays by its rules; the score itself is not in the firmware, only in the web app, which sends it. The rights in the composition stay with the composer.
- The transcription of the 53 fragments (in the web app) follows [teropa/in-c](https://github.com/teropa/in-c) `src/score.json` (ISC), with the score's ties joined.
- Built on [**Dinghy**](https://github.com/zvenson/dinghy) by zvenson, on [Felucca](https://github.com/hugelton/Felucca) by Leo Kuroshita (Hügelton Instruments) and [SLOOP](https://github.com/isod89/sloop-fm1) (isod89); the SMK-37 layer by M. Geisler (genkigenki). The UI's framework is [Foundation](https://github.com/BridgeTech-Agent-Lab/foundation)'s (BridgeTech Agent Lab, MPL-2.0). See [LICENSING.md](LICENSING.md).
- Dinghy's own documentation is in `docs/`: [API.md](docs/API.md), [RULES.md](docs/RULES.md), [SMK37.md](docs/SMK37.md).

GPL-3.0-only. Not made or endorsed by M-VAVE.
