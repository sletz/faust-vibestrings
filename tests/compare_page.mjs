// The instruments of the page (web/wasm) against the engine of the plugin, compiled for this machine: the phrase of each, in its hall.
//   node tests/compare_page.mjs build/render [build/render_light name ...]      the instruments of the second one, in its order
// Plucked strings must be the same, to the 16 bits of the file. The strokes too at first; then two compilers do not round alike, and hair that
// sticks and slips sets them apart (docs/port.md): their level must stay the same.
// SPDX-License-Identifier: GPL-3.0-only
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { open } from "../web/strings-wasm.js";

const RATE = 48000, BLOCK = 128;
const [render, renderLight, ...light] = process.argv.slice(2);
const instruments = JSON.parse(readFileSync(new URL("../web/instruments.json", import.meta.url)));
const names = (Array.isArray(instruments) ? instruments : instruments.instruments).map((x) => x.id);
const folder = mkdtempSync(join(tmpdir(), "strings-"));
const db = (x) => 10 * Math.log10(x + 1e-20);
let bad = 0;
names.forEach((name, number) => {
  const file = join(folder, `${name}.wav`);
  const [tool, index] = light.includes(name) ? [renderLight, light.indexOf(name)] : [render, number];
  execFileSync(tool, [String(index), file, `block=${BLOCK}`, "seconds=8"]);
  const wav = readFileSync(file), native = new Int16Array(wav.buffer, wav.byteOffset + 44, (wav.length - 44) / 2);
  const page = open(readFileSync(new URL(`../web/wasm/${name}.wasm`, import.meta.url)));
  page.start(RATE);
  page.demo(1);
  const blocks = Math.min(Math.floor(native.length / 2 / BLOCK), 8 * RATE / BLOCK);
  let first = 0, most = 0, high = 0, a = 0, b = 0;
  for (let k = 0; k < blocks; k += 1) {
    const out = page.process();
    for (let i = 0; i < BLOCK; i += 1) for (const c of [0, 1]) {
      const x = native[2 * (k * BLOCK + i) + c] / 32767, y = out[c * BLOCK + i], e = Math.abs(x - y);
      if (k * BLOCK < 0.3 * RATE) first = Math.max(first, e);
      most = Math.max(most, e); high = Math.max(high, Math.abs(x)); a += x * x; b += y * y;
    }
  }
  const apart = [first, most].map((e) => 2 * db(e / high)), level = db(b) - db(a), bowed = number < 4;
  const good = high > 0.01 && Math.abs(level) < (bowed ? 0.5 : 0.01) && (bowed ? apart[0] : apart[1]) < -60;
  bad += !good;
  console.log(`${name.padEnd(24)} difference ${apart[0].toFixed(1).padStart(7)} dB in the first 0.3 s, ${apart[1].toFixed(1).padStart(7)} in 8 s; level ${level >= 0 ? "+" : ""}${level.toFixed(3)} dB${good ? "" : "  <- too far"}`);
});
rmSync(folder, { recursive: true });
if (bad) { console.error(`${bad} instruments of the page are not those of the plugin`); process.exit(1); }
