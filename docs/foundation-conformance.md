# MINIMALISM Foundation conformance

MINIMALISM's UI is built on the framework of
[Foundation](https://github.com/BridgeTech-Agent-Lab/foundation), the FM-1 native instrument base. The platform
under it stays [Dinghy](https://github.com/zvenson/dinghy), not fm1-base. Foundation's framework headers are plain C
and make no fm1-base calls, except `touch.h`, which MINIMALISM does not use. So they run on Dinghy as they came.

MINIMALISM was not generated from Foundation's native-product starter. It is a Dinghy firmware that adopted
Foundation's UI services later. So Foundation's `check_foundation_inheritance.py` does not apply as a whole: it
looks for the starter's `app.c` / `app.h`, its fm1-base workflow and `resource-budget.json`. What it asks of the
snapshot is done: the record below, and the whole framework in `framework/`.

## Foundation snapshot

- Source: `https://github.com/BridgeTech-Agent-Lab/foundation`
- Tag: `foundation-v1.0.8`
- Commit: `a091f8d324484ffd53564441da5cb29a981aa3b2`
- Taken: 2026-12-24
- Where: `framework/`, the tag's whole `framework/` directory byte for byte (every header, `instrument.c`, the unit
  tests), and Foundation's `LICENSE` (MPL-2.0) next to it. `foundation.snapshot` lists the files.
- How it is built in: `firmware/src/minimalism.c` includes the headers it uses as `../../framework/<name>.h` (as
  `platform.c` includes `tests/host.c`). No build flag changed. `tests/run_tests.sh` runs Foundation's own tests of
  the framework.

A newer Foundation comes in only on purpose: copy its `framework/`, update `foundation.snapshot` and this record,
and run `tests/run_tests.sh`. The probe described under "How it was checked" shows what changed on the screen and
the LEDs.

## Adopted Foundation services

| Service | What MINIMALISM does with it | Covered by |
| --- | --- | --- |
| `framework/page.h`: the page router (`FmPageController`) | Every page is a descriptor in `PAGES`. The short pages: GLO the MIXER (a family of 4 pages: GLO again moves to the next, after the last back to the first), EDIT the SETTINGS, SEQ (a tap) the editor, SEL (a tap) the arranger. The button that opened one closes it; HOME leaves any page (`FM_PAGE_NONE` is HOME's players' grid). SAVE and HELP are modal pages that MINIMALISM opens itself (SAVE; HOME held 5 s), as Foundation's own Credits is opened. Each page's performance buttons are its descriptor's mask. | `page_test`; `tests/scripts/pages.txt`, `inc.txt` |
| `framework/led.h`: the LED compositor (`fm_led_compose`) and `fm_page_controller_led_buttons` | The 12 buttons that light: the page's own button and the "on" states are bright; the page buttons and the page's performance buttons glow (dim). | `led_test`, `page_test`; the host scripts |
| `framework/display.h`: redraw signatures (`FmDisplayState`) | Every part of the screen (the three head lines, the 16 cells, the strips, the roll, the arranger's places, the SAVE, SETTINGS and HELP pages) draws again only when its signature changes. A full redraw invalidates them all. | `display_test`; the host scripts |
| `framework/control.h`: control descriptors (`FmControlDescriptor`, `fm_control_clamp`) | The knobs' and buttons' fixed ranges and defaults in one table, `CTL`: repeats, spread, tempo, levels, the voice, octaves, the ensemble, the piece, its voices, the save slot, and the editor's key octave, length, velocity and fragment length. | `control_test`; the host scripts |
| `framework/credits.h`, `framework/render.h`: the standard Credits page (`fm_standard_render_credits`) | HELP's last page, CREDITS. A small bridge (`UI_RENDER`) draws Foundation's layout with Dinghy's screen: `lcd_fill` and `draw_text_box` in FONT_S. Foundation lays the page out for a narrower font, so the bridge moves a line that would cross the frame to the left. | `credits_test`, `render_test`; `tests/scripts/pages.txt` |

`render.h` includes `fx.h`, which includes `control.h`. No effect is registered; MINIMALISM has no FX.

## Intentionally omitted Foundation services

| Service | Why not |
| --- | --- |
| `framework/encoder.h` (encoder acceleration) | It counts foreground frames, and an idle frame resets it. Dinghy's main loop has no fixed frame: idle, a pass takes well under a millisecond, so the acceleration would hardly ever start. Its multiples (x2, x4, x8) would also change the step-exact feel of short ranges such as the voice (1–16) and the octaves. |
| `framework/gesture.h` (short / long press) | It counts frames too. MINIMALISM times its holds in milliseconds: a white key held 2 s is HOLD, HOME held 5 s is HELP. And a SEL or SEQ tap counts only when the button was not used with a key (mute, solo), however long it was held. |
| `framework/input.h`, `midi.h`, `note.h`, `cc.h` | MINIMALISM plays no notes from the keys or from MIDI in: the white keys are the players, and MIDI in is a clock and transport only (Dinghy's `kit_clock.h`). |
| `framework/arp.h`, `lfo.h`, `lfo_control.h`, `fx.h` (as a service), `instrument.h` / `instrument.c` | The sound is MINIMALISM's own ensemble (`inc_engine.h`, `inc_voice.h`); there is no arpeggiator, LFO or FX. |
| `framework/output.h` (the MAIN output trim, −24 dB at boot) | Not adopted. The output level is Dinghy's MASTER knob and the mixer's levels, as before. A −24 dB start would make the FM-1 much quieter than the MINIMALISM it replaces. |
| `framework/persistence.h` | The store is Dinghy's (settings, blobs, slots) with MINIMALISM's own versioned migration (`store_load`). |
| `framework/touch.h` | It is fm1-base's touch path; Dinghy reads the keys itself. |
| The standard MIDI, FX and stub pages (`render.h`) | MINIMALISM has no such pages. |

Foundation's screen-mirror contract (`fm1.toml`, `mirror = true`) is fm1-base's. MINIMALISM's mirror is Dinghy's
`kit_mirror.h` (FM-1 Mirror), as before.

## Product-owned extensions

- The pages themselves: what each one shows, its knobs and its keys. The router decides which page is up; what it
  does stays in `minimalism.c`.
- Taps and holds in milliseconds: SEL and SEQ open their page on a tap that was not used as a modifier; GLO, EDIT
  and HOME act on the press; a white key held 2 s is HOLD; HOME held 5 s is HELP for the page it was pressed on.
- Two jumps the router has no call for. `ui_go()` sets the router's page directly: it opens SAVE and HELP (modal),
  goes back to where they were opened, moves the MIXER to the page of the voice SELECT chooses, and returns from the
  editor to the arranger it was opened from.
- The key LEDs and the SMK-37's pads: each player's flash, HOLD's glow, the mutes and solos under SEL / SEQ, the
  note under the editor's cursor. These are MINIMALISM's own; `fm_led_compose` gets only the buttons.
- The ranges that move with the fragment or the piece (the editor's cursor, a place in the arranger, a note's room
  before the next one) stay with the code that uses them.

## How it was checked

- The host simulator ran every script (`tests/scripts/*.txt` and the page script, on the FM-1 and the SMK-37) with a
  hash of the screen and every LED logged every 10 ms, before and after the change. On every frame, the sound, the
  LEDs as they show (a lit button, or else a glowing one), the SMK-37's pads and the encoders are identical. The
  screen is identical everywhere except HELP: its title counts 7 pages now ("HELP 1/7"), and the seventh is CREDITS.
- One LED changes, on purpose. ARP played a piece through and the editor was opened on it: ARP used to stay lit in
  the editor, where it is "a rest". It now goes out, since the editor stops the play-through.
- Built for the FM-1 and the SMK-37; no 64-bit division helpers in the image (`control.h`'s pickup, which divides
  64-bit values, is never called and is not compiled in). The FM-1 app is 89,012 B (87,912 B before: +1,100 B);
  RAM .data+.bss 79,072 B of 98,304 (+464 B).
- `tests/run_tests.sh`: all pass, Foundation's 17 framework tests among them.
