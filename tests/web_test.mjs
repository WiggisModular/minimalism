// SPDX-License-Identifier: GPL-3.0-only
// The web app's logic (web/minimalism.html, <script id="core">) in node: MIDI files in, fragments out, the SysEx the
// firmware takes (firmware/src/ml_link.h). Writes build/host/in_c.syx, the frames that put In C into U1..U53 and
// PIECE 2, for tests/ml_link_test.c to feed the firmware's own decoder.
//   node tests/web_test.mjs
import { readFileSync, writeFileSync, mkdirSync } from "node:fs";
import { execFileSync } from "node:child_process";

const html = readFileSync(new URL("../web/minimalism.html", import.meta.url), "utf8");
const core = html.match(/<script id="core">([\s\S]*?)<\/script>/)[1];
const Core = new Function("module", core + "\nreturn Core;")(undefined);
const score = html.match(/<script type="text\/plain" id="in-c-score">([\s\S]*?)<\/script>/)[1];

let fails = 0;
const check = (c, ...m) => { if (!c) { fails++; console.log("FAIL", ...m); } };
const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);

/* ---- a MIDI file, written here: format 1, 480 a quarter, 3/4, 100 BPM; track 1 a melody on ch 1 with a chord,
 * track 2 a bass on ch 2 and drums on ch 10 (two voices in one track), running status, a note-on of velocity 0 */
function vlq(v) { const b = [v & 127]; while ((v >>= 7)) b.unshift((v & 127) | 128); return b; }
function track(events) {               // [[deltaTicks, ...bytes]]
  const body = []; for (const [dt, ...b] of events) body.push(...vlq(dt), ...b);
  body.push(0, 0xff, 0x2f, 0);
  return [0x4d, 0x54, 0x72, 0x6b, body.length >>> 24, (body.length >> 16) & 255, (body.length >> 8) & 255, body.length & 255, ...body];
}
const Q = 480;
const name = (s) => [0xff, 0x03, s.length, ...[...s].map((c) => c.charCodeAt(0))];
const t1 = track([
  [0, ...name("Melody")], [0, 0xff, 0x51, 3, 0x09, 0x27, 0xc0], [0, 0xff, 0x58, 4, 3, 2, 24, 8], [0, 0xc0, 73],
  // bar 1: C5 E5 G5 quarters; bar 2: a chord C5+E5+G5 (a dotted half), then a rest; bar 3: D5 quarter, running status
  [0, 0x90, 72, 100], [Q, 0x80, 72, 0], [0, 0x90, 76, 90], [Q, 0x80, 76, 0], [0, 0x90, 79, 80], [Q, 0x80, 79, 0],
  [0, 0x90, 72, 100], [0, 76, 100], [0, 79, 100], [Q * 2, 72, 0], [0, 76, 0], [0, 79, 0],
  [Q, 0x90, 74, 70], [Q, 74, 0],
]);
const t2 = track([
  [0, ...name("Rhythm")],
  [0, 0x91, 36, 100], [0, 0x99, 36, 120], [Q / 2, 0x89, 36, 0], [Q / 2, 0x81, 36, 0],
  [Q * 2, 0x91, 43, 100], [Q * 3, 0x81, 43, 0],
]);
const hdr = [0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 1, 0, 2, Q >> 8, Q & 255];
const midi = Core.parseMidi(new Uint8Array([...hdr, ...t1, ...t2]));
check(midi.division === 480 && midi.tracks.length === 2, "parse: division / tracks", midi.division, midi.tracks.length);
check(Core.tempo(midi) === 100, "tempo", Core.tempo(midi));
check(Core.barTicks(midi) === 72, "3/4: a bar is 72 ticks", Core.barTicks(midi));
const vs = Core.voices(midi);
check(eq(vs.map((v) => v.key), ["0:0", "1:1", "1:9"]), "voices", vs.map((v) => v.key));
check(vs[0].name === "Melody" && vs[0].instr === "Flute" && vs[0].poly === 3 && vs[0].count === 7, "melody voice", vs[0]);
check(vs[2].instr === "Drums" && vs[1].lo === 36 && vs[1].hi === 43, "rhythm voices", vs[1], vs[2]);

// the melody on the FM-1's clock: the chord's top note only; ticks: a quarter = 24
const mel = Core.voiceNotes(midi, "0:0", { grid: 6, mono: "top" });
check(eq(mel.map((n) => [n.note, n.start, n.dur]), [[72, 0, 24], [76, 24, 24], [79, 48, 24], [79, 72, 48], [74, 144, 24]]), "melody, top", mel);
const bass = Core.voiceNotes(midi, "0:0", { grid: 6, mono: "bottom", transpose: -12 });
check(bass[3].note === 60 && bass.length === 5, "chord, bottom, transposed", bass);
const qn = Core.voiceNotes(Core.parseMidi(new Uint8Array([...hdr.slice(0, 10), 0, 1, Q >> 8, Q & 255,
  ...track([[0, 0x90, 60, 100], [130, 0x80, 60, 0], [0, 0x90, 62, 100], [Q, 0x80, 62, 0]])])), "0:0", { grid: 6 });
check(eq(qn.map((n) => [n.start, n.dur]), [[0, 6], [6, 24]]), "on the grid (130/480 of a beat -> a 16th)", qn);

// chopping: every bar of 3/4; the empty bar is skipped; then at rests; then a long run is cut at 8 bars and 32 notes
const total = Core.totalTicks(mel, 72);
check(total === 216, "total: 3 bars", total);
let cuts = Core.autoCuts(mel, { mode: "bars", len: 72, total });
check(eq(cuts, [72, 144]), "cuts every bar", cuts);
let r = Core.fragments(mel, cuts, total, {});
check(r.frags.length === 3 && r.frags[1].ev.length === 1 && r.frags[1].ev[0].dur === 48 && r.frags[2].len === 72, "3 bars", r.frags);
cuts = Core.autoCuts(mel, { mode: "rests", gap: 24, total });
check(eq(cuts, [144]), "cut at the rest", cuts);
const run = []; for (let i = 0; i < 70; i++) run.push({ note: 60 + i % 12, vel: 90, start: i * 6, dur: 6 });
r = Core.fragments(run, [], 420, {});
check(r.frags.every((f) => f.ev.length <= 32 && f.len <= Core.ULEN) && r.frags.reduce((a, f) => a + f.ev.length, 0) === 70 && r.auto.length === 2, "32 a fragment", r.frags.map((f) => f.ev.length), r.auto);
const long = [{ note: 60, vel: 90, start: 0, dur: 6 }, { note: 62, vel: 90, start: 1000, dur: 6 }];
r = Core.fragments(long, [], 1056, { skipEmpty: false });
check(r.frags[0].len === Core.ULEN && eq(r.auto, [768]), "8 bars a fragment", r.frags.map((f) => f.len), r.auto);
// repeats merged, identical ones share a slot
const rep = []; for (let b = 0; b < 4; b++) rep.push({ note: b === 2 ? 64 : 60, vel: 90, start: b * 96, dur: 24 });
r = Core.fragments(rep, [96, 192, 288], 384, {});
check(r.frags.length === 3, "repeat merged (C C E C -> C E C)", r.frags.length);
let pl = Core.plan(r.frags, { alloc: "free", used: [true, false, true] });
check(eq(pl.slots, [1, 3]) && eq(pl.list, [1, 3, 1]), "reused, into the free slots", pl);
pl = Core.plan(r.frags, { alloc: "from", from: 128, dedupe: false });
check(pl.errors.length === 1, "U128 + 2 more: too many", pl.errors);

// ---- In C: the same 53 as tools/inc_score.py reads (the tests' copy, from the same block)
const inc = Core.scoreFragments(score);
const py = JSON.parse(execFileSync("python3", ["tools/inc_score.py", "--json"], { encoding: "utf8" }));
check(inc.length === 53, "In C: 53", inc.length);
check(eq(inc.map((f) => [f.len, f.ev.map((e) => [e.note, e.vel, e.start, e.dur])]), py.map((f) => [f.len, f.ev])), "In C: JavaScript and Python agree");
check(inc[34].len === 768 && inc[0].ev[0].dur === 2 && inc[5].ev.length === 1 && inc[5].ev[0].dur === 192, "In C: #35 32 beats, #1's grace, #6 tied", inc[34].len, inc[5].ev);

// ---- the SysEx: In C into U1..U53, PIECE 2 named IN C, played now; and the replies decoded
const frames = inc.map((f, i) => Core.encPutFrag(i, f));
frames.push(Core.encPutPiece(1, 1, 16, "In C", inc.map((_, i) => i)), Core.encSave());
check(frames.every((f) => f[0] === 0xf0 && f[f.length - 1] === 0xf7 && f.slice(1, -1).every((b) => b < 128)), "7-bit frames");
check(frames.every((f) => f.length <= 640), "frames fit the FM-1's buffer", Math.max(...frames.map((f) => f.length)));
const f35 = frames[34];
check(f35[4] === 1 && f35[5] === 34 && f35[6] === 0 && (f35[7] | f35[8] << 7) === 768 && f35[9] === 25 && f35.length === 10 + 25 * 6 + 1, "PUT #35", [...f35.slice(0, 12)]);
const pc = frames[53];
check(pc[4] === 3 && pc[5] === 1 && pc[6] === 1 && pc[7] === 16 && String.fromCharCode(...pc.slice(8, 12)) === "IN C" && pc[19] === 53, "PUT PIECE", [...pc.slice(0, 22)]);
mkdirSync("build/host", { recursive: true });
writeFileSync("build/host/in_c.syx", Buffer.concat(frames.map((f) => Buffer.from(f))));

const used = new Array(128).fill(0); used[0] = used[8] = used[127] = 1;
const bm = []; for (let s = 0; s < 128; s += 7) { let b = 0; for (let k = 0; k < 7 && s + k < 128; k++) b |= used[s + k] << k; bm.push(b); }
const hello = [0xf0, 0x7d, 0x4d, 0x4e, 0, 1, 0, 1, 8, 32, 0, 6, 24, 1, 0, 2, ...bm];
for (let k = 0; k < 8; k++) hello.push(k === 1 ? 53 : 0, 16, ...(k === 1 ? [73, 78, 32, 67] : []), ...new Array(k === 1 ? 7 : 11).fill(0));
hello.push(...[..."MINIMALISM 0.1"].map((c) => c.charCodeAt(0)), 0, 0xf7);
const h = Core.decode(Uint8Array.from(hello));
check(h.nuser === 128 && h.ulen === 768 && h.unsaved === 1 && h.piece === 2 && h.used[0] && h.used[8] && h.used[127] && !h.used[1] && h.used.length === 128, "HELLO decoded", h);
check(h.pieces[1].name === "IN C" && h.pieces[1].n === 53 && h.pieces[0].n === 0 && h.version === "MINIMALISM 0.1", "HELLO pieces", h.pieces[1], h.version);
const gf = Core.decode(Uint8Array.from([0xf0, 0x7d, 0x4d, 0x4e, 2, 5, 0, 0, 96, 0, 1, 60, 100, 12, 0, 0, 1, 0xf7]));
check(gf.slot === 5 && gf.len === 96 && eq(gf.ev, [{ note: 60, vel: 100, start: 12, dur: 128 }]), "GET FRAGMENT decoded", gf);
check(Core.decode(Uint8Array.from([0xf0, 0x7d, 0x4f, 0x42, 0, 0xf7])) === null, "another firmware's reply: not ours");
check(Core.cleanName("in c, nr. 2 é") === "IN C, NR. 2", "names", Core.cleanName("in c, nr. 2 é"));

console.log(fails ? `web_test: ${fails} FAILED` : "web_test: all passed (build/host/in_c.syx: " + frames.length + " frames)");
process.exit(fails ? 1 : 0);
