// SPDX-License-Identifier: GPL-3.0-only
// The Vibe's chopper (vibe/minimalism/chop.h) against the web app's (web/minimalism.html): the same fragments from the
// same MIDI file, every cut mode, grid and chord rule. Without arguments: files made here; with arguments: those too.
//   node tests/chop_test.mjs [file.mid ...]
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { execFileSync } from "node:child_process";

const html = readFileSync(new URL("../web/minimalism.html", import.meta.url), "utf8");
const Core = new Function("module", html.match(/<script id="core">([\s\S]*?)<\/script>/)[1] + "\nreturn Core;")(undefined);
mkdirSync("build/host", { recursive: true });
execFileSync("cc", ["-O1", "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-o", "build/host/chop_host", "tests/chop_host.c"], { stdio: "inherit" });

/* a random format-1 file: chords, rests, long notes, two channels in a track, running status, velocity-0 offs */
function vlq(v) { const b = [v & 127]; while ((v >>= 7)) b.unshift((v & 127) | 128); return b; }
function made(seed, Q, num, den, notes) {
  let s = seed; const rnd = (n) => (s = (s * 1103515245 + 12345) % 2147483648, Math.floor(s / 65536) % n);
  const tracks = [[[0, [0xff, 0x51, 3, 0x07, 0xa1, 0x20]], [0, [0xff, 0x58, 4, num, Math.log2(den), 24, 8]]]];
  for (let t = 0; t < 2; t++) {
    const ev = [[0, [0xff, 0x03, 1, 65 + t]], [0, [0xf0, 5, 0x7e, 0x7f, 0x09, 0x01, 0xf7]]];   /* (a GM reset: SysEx) */
    let at = 0;
    for (let i = 0; i < notes; i++) {
      at += [0, 0, Q / 4, Q / 2, Q, Q * 3, Q * 9 + 7][rnd(i % 40 === 39 ? 7 : 5)] + rnd(9);
      const n = 40 + rnd(40), ch = t ? (rnd(4) ? 1 : 9) : 0, len = 1 + rnd(Q * (rnd(20) ? 2 : 40));
      ev.push([at, [0x90 | ch, n, 1 + rnd(127)]], [at + len, [0x90 | ch, n, 0]]);
    }
    tracks.push(ev);
  }
  const out = [0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 1, 0, tracks.length, Q >> 8, Q & 255];
  for (const ev of tracks) {
    ev.sort((a, b) => a[0] - b[0]);
    const body = []; let last = 0, run = 0;
    for (const [t, b] of ev) { body.push(...vlq(t - last)); last = t; body.push(...(b[0] < 0xf0 && b[0] === run ? b.slice(1) : b)); run = b[0] < 0xf0 ? b[0] : 0; }
    body.push(0, 0xff, 0x2f, 0);
    out.push(0x4d, 0x54, 0x72, 0x6b, body.length >>> 24, (body.length >> 16) & 255, (body.length >> 8) & 255, body.length & 255, ...body);
  }
  return new Uint8Array(out);
}

const files = [];
for (const [i, a] of [[480, 4, 4, 120], [96, 3, 4, 300], [220, 7, 8, 80], [960, 2, 2, 500]].entries()) {
  const path = `build/host/chop${i}.mid`; writeFileSync(path, made(i + 1, ...a)); files.push(path);
}
files.push(...process.argv.slice(2));

const GRID = [6, 3, 4, 12, 1], MONO = ["top", "bottom", "first"], PPQN = Core.PPQN;
let fails = 0, runs = 0;
for (const path of files) {
  const midi = Core.parseMidi(new Uint8Array(readFileSync(path))), vs = Core.voices(midi), bar = Core.barTicks(midi);
  for (let v = 0; v < vs.length; v++) for (let mode = 0; mode < 10; mode++) {
    const g = (mode + v) % 5, mono = (mode + v) % 3, tr = [0, -12, 7, 24, -24][(mode + v) % 5];
    const c = JSON.parse(execFileSync("build/host/chop_host", [path, v, g, mode, tr, mono].map(String), { maxBuffer: 1 << 26 }));
    const notes = Core.voiceNotes(midi, vs[v].key, { grid: GRID[g], transpose: tr, mono: MONO[mono] });
    const total = Core.totalTicks(notes, bar);
    const len = [PPQN, 2 * PPQN, bar, 2 * bar, 4 * bar, 8 * bar][mode];
    const cuts = Core.autoCuts(notes, mode < 6 ? { mode: "bars", len: Math.min(Core.ULEN, len), total } : { mode: "rests", gap: [6, 12, 24, 48][mode - 6], total });
    const frags = Core.fragments(notes, cuts, total, {}).frags.map((f) => [f.at, f.len, f.ev.map((e) => [e.note, e.vel, e.start, e.dur])]).slice(0, 600);
    const want = { bar, bpm: Core.tempo(midi), voices: vs.map((x) => [x.key, x.count, x.lo, x.hi]), total, frags };
    runs++;
    for (const k of Object.keys(want))
      if (JSON.stringify(c[k]) !== JSON.stringify(want[k])) {
        fails++;
        const i = k === "frags" ? want[k].findIndex((x, j) => JSON.stringify(x) !== JSON.stringify(c[k][j])) : -1;
        console.log("FAIL", path, "voice", v, "mode", mode, "grid", GRID[g], MONO[mono], tr, k, i, JSON.stringify(i < 0 ? [c[k], want[k]] : [c[k][i], want[k][i], c[k].length, want[k].length]).slice(0, 300));
        break;
      }
  }
}
console.log(fails ? `${fails} of ${runs} differ` : `chop: ${runs} runs over ${files.length} files, the Vibe and the web app agree`);
process.exit(fails ? 1 : 0);
