#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# MINIMALISM's host tests (no hardware; Dinghy's, with MINIMALISM's own). Run from the repo root after building, the SMK-37 first, the FM-1 last
# (both boards write the same build/ intermediates; the tests expect the FM-1 binaries):
#   BOARD=smk37 sh build.sh; BOARD=smk37 MODEL=elite sh build.sh; BOARD=smk37 MODEL=mke sh build.sh; sh build.sh
#   sh tests/run_tests.sh
# Needs node (the web app's test). The FM-1 app on the host (tests/run_host.sh), MIDI and the SMK-37 on the host (tests/scripts), the flash map, the
# update path (ota.c, the loader, tools/fm1_install.py; from the fm1-to-smk37 kit's reference layer,
# genkigenki/sloop-fm1 smk37) and the packages.
set -e
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"   # (fm1pkg_make.py: the SDK files of a package)
cd "$(dirname "$0")/.."
OUT=build/host
mkdir -p "$OUT"
CC="${CC:-cc} -O1 -Wall -Wno-unused-function"
fail=0
run() { echo "== $1"; shift; "$@" || fail=1; }

[ -f build/minimalism.fwsc ] || { echo "run ./build.sh first"; exit 1; }

run "FM-1 app on the host: the default script plays, screens and sound" sh tests/run_host.sh
run "MINIMALISM on the host: PLAY, a tap, a HOLD, mute, solo, the mixer, the settings, STOP" sh tests/run_host.sh tests/scripts/inc.txt
run "MINIMALISM on the SMK-37 host: the same script (the pads are the white keys)" env BOARD=smk37 sh tests/run_host.sh tests/scripts/inc_smk37.txt
run "MIDI in on the host: USB, the TRS jack, a clock (Dinghy's script: MINIMALISM plays nothing from notes in)" sh tests/run_host.sh tests/scripts/midi.txt
run "the pages on the host (Foundation's page router): toggles, the MIXER's 4, the editor's way back, HELP and CREDITS from every page" sh tests/run_host.sh tests/scripts/pages.txt
for t in framework/*_test.c; do                 # Foundation's own tests of its framework, as it came (foundation.snapshot)
    n=$(basename "$t" .c)
    $CC -o "$OUT/foundation_$n" "$t"
    run "Foundation's framework: $n (framework/, foundation-v1.0.8)" "$OUT/foundation_$n"
done
python3 tools/inc_score.py --header build/gen/inc_score.h >/dev/null   # (In C from the web app, for the tests only)
$CC -Ifirmware/src -Ibuild/gen -o "$OUT/inc_engine_test" tests/inc_engine_test.c
run "the ensemble: whole performances of In C, the spread, HOLD, taps, mute, no stuck notes (inc_engine.h)" "$OUT/inc_engine_test"
run "the web app (web/minimalism.html): MIDI files, voices, chopping, In C, the SysEx frames" node tests/web_test.mjs
run "the Vibe's chopper (vibe/minimalism/chop.h) against the web app's, fragment by fragment" node tests/chop_test.mjs
run "the web app's flasher: install, a cut-off write resumed, wrong model, stock only (a simulated FM-1)" node tests/flasher_test.mjs
$CC -Ifirmware/src -Ibuild/gen -o "$OUT/ml_link_test" tests/ml_link_test.c
run "the web app's link (ml_link.h): In C from the web app's frames into U1..U53, HELLO, GET, ranges, overlaps" "$OUT/ml_link_test" "$OUT/in_c.syx"
$CC -Ifirmware/src -o "$OUT/sound_tour" tests/sound_tour.c -lm
run "the sounds (inc_voice.h): every instrument and drum, none louder than the kicks -> build/host/sounds.wav" "$OUT/sound_tour" "$OUT/sounds.wav"
run "MIDI clock sync: locked to a master for 5 minutes, no drift (kit_clock.h)" python3 tests/clock_sync_test.py
$CC -Ifirmware/hal -Ifirmware/src -o "$OUT/backup_test" tests/backup_test.c
run "backup over SysEx: HELLO, READ, ERASE, WRITE, DONE, the region guard (kit_backup.h)" "$OUT/backup_test"

$CC -DBOARD_SMK37=1 -Ifirmware/hal -o "$OUT/smk_flash_test" tests/smk_flash_test.c
run "SMK-37 flash map: settings, blobs, owner tag, slots in the store; never the head, BTIF/USRTRIM, USR, key_mac" "$OUT/smk_flash_test"
$CC -o "$OUT/smk_wheel_test" tests/smk_wheel_test.c
run "SMK-37 pitch wheel: the bend is back to 0 at rest, however slowly the wheel was moved" "$OUT/smk_wheel_test"

$CC -o "$OUT/ota_test" tests/ota_test.c
run "M-UPGRADE entry (FM-1)" "$OUT/ota_test" build/minimalism.fwsc
head -c 60000 build/minimalism.bin > "$OUT/old_app.bin"
python3 tools/fm1pkg_make.py "$OUT/old_app.bin" build/loader/ota.bin "$OUT/old.fwsc" >/dev/null
$CC -o "$OUT/ldr_screen_test" tests/ldr_screen_test.c
run "update loader's screen (from Skiff): UPDATE MODE, WRITING and its bar, UPDATE FAILED" "$OUT/ldr_screen_test" "$OUT"
$CC -o "$OUT/ldr_test" tests/ldr_test.c
run "update loader (FM-1): other app -> this build" "$OUT/ldr_test" "$OUT/old.fwsc" build/minimalism.fwsc

# SMK-37: the OTA staging and the loader windows on SMK-layout packages (made here from the FM-1 binaries: only the
# layout and the protocol are under test), then the real SMK packages
python3 tools/fm1pkg_make.py --board smk37 build/minimalism.bin build/loader/ota.bin "$OUT/smk_new.fwsc" >/dev/null
python3 tools/fm1pkg_make.py --board smk37 "$OUT/old_app.bin" build/loader/ota.bin "$OUT/smk_old.fwsc" >/dev/null
run "SMK-37 package layout (fm1pkg_make --board smk37): PRCT 0x9D000, stock region table" \
    python3 tests/smk_pkg_test.py "$OUT/smk_new.fwsc" "SMK-37 Pro_900"
$CC -DBOARD_SMK37=1 -o "$OUT/ota_test_smk" tests/ota_test.c
run "M-UPGRADE entry, SMK-37 Pro (staging 0xBB000, parm ota-SMK-37 Pro_016)" "$OUT/ota_test_smk" "$OUT/smk_new.fwsc"
for m in 1 2; do
    $CC -DBOARD_SMK37=1 -DT_MODEL=$m -o "$OUT/ota_test_smk_m$m" tests/ota_test.c
    run "M-UPGRADE entry, SMK-37 model $m (1 Elite, 2 MKE-P37): identity and parm under its name" "$OUT/ota_test_smk_m$m" "$OUT/smk_new.fwsc"
done
$CC -DBOARD_SMK37=1 -o "$OUT/ldr_test_smk" tests/ldr_test.c
run "update loader, SMK-37: app area 0x4000-0x9CFFF, protected ranges untouched" "$OUT/ldr_test_smk" "$OUT/smk_old.fwsc" "$OUT/smk_new.fwsc"
found=0
for m in ":SMK-37 Pro_1619143" "-elite:SMK-37 Elite_1619143" "-mke:MKE-P37_1619143"; do
    for f in build/minimalism*-smk37${m%%:*}.fwsc; do
        [ -f "$f" ] || continue
        found=1
        run "SMK-37 package $f: layout, identity ${m#*:}, the loader marker" python3 tests/smk_pkg_test.py "$f" "${m#*:}"
    done
done
[ "$found" = 1 ] || echo "(no SMK-37 packages in build/: BOARD=smk37 sh build.sh first)"

run "installer (tools/fm1_install.py): FM-1 and SMK-37, install and the update-mode resume check the model" python3 tests/install_test.py

[ "$fail" = 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
exit "$fail"
