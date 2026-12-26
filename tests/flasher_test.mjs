// SPDX-License-Identifier: GPL-3.0-only
// The web app's flasher (web/minimalism.html, <script id="flasher">) in node, against a simulated FM-1 on fake Web MIDI:
// the identity handshake, step 1 (the running firmware checks the package and starts the loader), step 2 (the loader
// reads every block and writes), the restart, the identity after; a write cut off halfway and finished with resume;
// the package identity and logical image the same as tools/fm1_install.py's.
//   node tests/flasher_test.mjs [package.fwsc]       (default build/minimalism.fwsc; without one, a made-up image)
import { readFileSync, existsSync } from "node:fs";
import { execFileSync } from "node:child_process";
import vm from "node:vm";

const html = readFileSync(new URL("../web/minimalism.html", import.meta.url), "utf8");
const code = /<script id="flasher">([\s\S]*?)<\/script>/.exec(html)[1];
const realTimeout = setTimeout;
const fast = (f, ms, ...a) => realTimeout(f, Math.ceil((ms || 0) / 200), ...a);   // the flasher's waits, 200 x shorter
const ctx = { module: { exports: {} }, TextEncoder, crypto, setTimeout: fast, clearTimeout, Date, console, Uint8Array, Promise };
vm.createContext(ctx);
vm.runInContext(code, ctx);
const F = ctx.module.exports;

let fails = 0;
const ok = (c, what) => { console.log(`${what.padEnd(78)} ${c ? "ok" : "FAILED"}`); if (!c) fails++; };

/* ---- the package: identity and logical image as the Python installer sees them */
const pkgPath = process.argv[2] || new URL("../build/minimalism.fwsc", import.meta.url).pathname;
let raw, product, image;
if (existsSync(pkgPath)) {
  raw = new Uint8Array(readFileSync(pkgPath));
  product = F.productOf(raw);
  image = F.logicalImage(raw);
  let py = null;
  try {
    py = execFileSync(process.env.PYTHON || "python3", ["-c",
      "import sys,hashlib; sys.path.insert(0,'tools'); import fm1_install as f; r=open(sys.argv[1],'rb').read();" +
      "print(f.product_of(r)); print(hashlib.sha256(f.logical_image(r)).hexdigest())", pkgPath],
      { cwd: new URL("..", import.meta.url).pathname }).toString().trim().split("\n");
  } catch (_) { /* no python with the installer's imports: compare nothing */ }
  ok(/^FM-1_\d+$/.test(product), `the package's identity: ${product}`);
  ok(image.length === raw.length - 20, "its logical image: the package without the 20 marker bytes");
  if (py) {
    ok(py[0] === product, "the identity the same as tools/fm1_install.py's");
    ok(py[1] === await F.sha256hex(image), "the logical image the same as tools/fm1_install.py's");
  } else console.log("(no python3 with mido: the comparison with tools/fm1_install.py skipped)");
} else {
  console.log(`(${pkgPath} not built: a made-up image of 40000 bytes)`);
  product = "FM-1_1619143";
  image = new Uint8Array(40000).map((_, i) => (i * 7 + 3) & 255);
}

/* ---- a simulated FM-1 on fake Web MIDI */
const pack = (u) => [0xF0, ...F.pack7(u), 0xF7];
function identity(text) {
  const d = [0, 0x59, 0x11, 0, 0, 0];
  for (let i = 0; i < 27; i++) d.push(i < text.length ? text.charCodeAt(i) : 0);
  d.push(0);
  return pack(d);
}
function request(addr, len, fl = 0) {
  const u = [0, 0x59, 0x30, 15, 0, 0, fl, addr & 255, (addr >>> 8) & 255, (addr >>> 16) & 255, (addr >>> 24) & 255,
             len & 255, (len >> 8) & 255, (len >> 16) & 255];
  let s = 0;
  for (let i = 6; i < 14; i++) s += u[i];
  u.push(~s & 255);
  return pack(u);
}
class FM1 {
  constructor(id, img) {
    this.id = id; this.img = img; this.mode = "idle"; this.queue = []; this.got = 0; this.bad = 0; this.written = null;
    this.cutAt = -1;                                    // step 2: unplugged after this many blocks
    this.input = { name: "Felucca", state: "connected", onmidimessage: null, open: async () => {} };
    this.output = { name: "Felucca", state: "connected", open: async () => {}, send: (b) => this.rx(Array.from(b)) };
  }
  tx(pkt) { realTimeout(() => { if (this.input.state === "connected" && this.input.onmidimessage) this.input.onmidimessage({ data: Uint8Array.from(pkt) }); }, 0); }
  unplug() { this.input.state = this.output.state = "disconnected"; this.mode = "idle"; }
  plug(id) { this.id = id; this.input.state = this.output.state = "connected"; }
  rx(b) {
    if (this.output.state !== "connected") throw new Error("disconnected");
    if (b.length === 10 && b[1] === 0x00 && b[2] === 0x32) { this.tx(identity(this.id)); return; }       // the handshake
    if (b.length === 6 && b[1] === 0x22 && b[2] === 0x24) { this.start(); return; }                     // UPGRADE
    const u = F.unpack7(b.slice(1, -1));                                                                // a response
    if (u[0] !== 0 || u[1] !== 0x59 || u[2] !== 0x30) return;
    const addr = (u[7] | (u[8] << 8) | (u[9] << 16) | (u[10] << 24)) >>> 0, len = u[11] | (u[12] << 8);
    let s = 0;
    for (let i = 6; i < u.length - 1; i++) s += u[i];
    if ((~s & 255) !== u[u.length - 1]) this.bad++;
    const data = u.slice(14, 14 + len);
    if (addr === 0xE0000000) { this.mode = "idle"; realTimeout(() => { this.unplug(); realTimeout(() => this.plug("ota-" + this.id), 5); }, 5); return; }
    if (addr === 0xF0000000) { this.mode = "idle"; realTimeout(() => { this.unplug(); realTimeout(() => this.plug(this.id.replace(/^ota-/, "") === "FM-1_015" ? "FM-1_015" : this.target), 5); }, 5); return; }
    for (let i = 0; i < len; i++) if (data[i] !== this.img[addr + i]) { this.bad++; break; }
    if (this.mode === "write") { this.written.set(data, addr); this.got++; }
    this.next();
  }
  start() {                                             // step 1 (running): a few reads, then the check's finish
    if (/^ota-/.test(this.id)) { this.mode = "write"; this.todo = []; for (let a = 0; a < this.img.length; a += 512) this.todo.push(a); if (!this.written) this.written = new Uint8Array(this.img.length); }
    else { this.mode = "check"; this.todo = [0, 512, this.img.length - 300]; }
    this.next();
  }
  next() {
    if (this.mode === "write" && this.cutAt >= 0 && this.got >= this.cutAt) { this.cutAt = -1; this.unplug(); return; }
    const a = this.todo.shift();
    if (a === undefined) { this.tx(request(this.mode === "check" ? 0xE0000000 : 0xF0000000, 8)); return; }
    this.tx(request(a, Math.min(512, this.img.length - a)));
  }
}
const accessOf = (dev) => ({ inputs: new Map([["in", dev.input]]), outputs: new Map([["out", dev.output]]) });
const same = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);

/* a whole install: MINIMALISM over another firmware */
{
  const dev = new FM1("FM-1_980", image);
  dev.target = product;
  const steps = [];
  const up = new F.Updater(accessOf(dev), () => {});
  const got = await up.install(image, product, (k) => steps.push(k));
  ok(got === product, `installed over FM-1_980: the FM-1 reports ${got}`);
  ok(dev.bad === 0, "every block the device asked for came as it is in the package, checksums right");
  ok(dev.written && same(dev.written, image), `the loader wrote the whole image (${image.length} bytes in ${dev.got} blocks)`);
  ok(["start", "verify", "loader", "write", "reboot", "done"].every((k) => steps.includes(k)), "the steps reported: start, check, loader, write, restart, done");
}
/* a write cut off halfway: install fails with "lost", resume finishes it */
{
  const dev = new FM1("FM-1_980", image);
  dev.target = product;
  dev.cutAt = Math.floor(image.length / 512 / 2);
  const up = new F.Updater(accessOf(dev), () => {});
  let code = null;
  try { await up.install(image, product, () => {}); } catch (e) { code = e.code; }
  ok(code === "lost", `unplugged in the write: the install stops with "lost" (${code})`);
  dev.plug("ota-FM-1_980");                             // replugged: still in update mode
  const done = await up.resume(image, () => {}, product);
  ok(done === true && dev.written && same(dev.written, image) && dev.bad === 0, "resume: the loader is found and the image written whole");
}
/* a package for another device is refused before anything is sent */
{
  const dev = new FM1("SMK-37 Pro_016", image);
  const up = new F.Updater(accessOf(dev), () => {});
  let code = null;
  try { await up.install(image, product, () => {}); } catch (e) { code = e.code; }
  ok(code === "model" && dev.mode === "idle", `an SMK-37 on the port: refused ("model"), nothing started`);
}
/* the stock firmware only as the unchanged official V15 */
{
  let refused = false;
  try { await F.validateStockPackage(new Uint8Array(699956)); } catch (_) { refused = true; }
  ok(refused, "back to stock: a file that is not the official V15 is refused");
}
console.log(fails ? `flasher_test: ${fails} FAILED` : "flasher_test: all passed");
process.exit(fails ? 1 : 0);
