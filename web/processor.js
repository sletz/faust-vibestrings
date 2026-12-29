// AudioWorklet of the page: the instrument that plays, and the one that leaves.
import { open } from "./strings-wasm.js";

const BLOCK = 128, SHOW = Math.round(sampleRate / 30 / BLOCK);

registerProcessor("vibestrings", class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.made = new Map(); // a browser is slow to take back the memory of a module: each instrument is made once
    this.playing = null;
    this.leaving = null;
    this.wait = 0;
    this.port.onmessage = ({ data }) => { for (const [what, ...args] of data) this[what](...args); };
  }
  /** module: a WebAssembly.Module, only the first time; settings: [number, value] pairs. */
  use(id, module, settings) {
    if (!this.made.has(id)) {
      const x = open(module);
      x.start(sampleRate);
      this.made.set(id, { x, down: [] });
    }
    const next = this.made.get(id);
    for (const [k, value] of settings) next.x.set(k, value);
    if (next === this.playing) return;
    next.x.stop();
    this.leaving = this.playing;
    this.playing = next;
    this.port.postMessage({ using: id });
  }
  set(k, value) { this.playing?.x.set(k, value); }
  midi(status, a, b) { this.playing?.x.midi(status, a, b); }
  key(note, down) { this.playing?.x.key(note, down ? 1 : 0); }
  demo(on) { this.playing?.x.demo(on ? 1 : 0); }
  stop() { this.playing?.x.stop(); }

  process(_, [[left, right]]) {
    if (!this.playing) return true;
    const { x } = this.playing, y = x.process();
    left.set(y.subarray(0, BLOCK));
    right.set(y.subarray(BLOCK, 2 * BLOCK));
    if (this.leaving) {
      const z = this.leaving.x.process();
      for (let i = 0; i < BLOCK; i += 1) {
        const g = 1 - (i + 1) / BLOCK;
        left[i] += g * z[i];
        right[i] += g * z[BLOCK + i];
      }
      this.leaving = null;
    }
    if ((this.wait -= 1) <= 0) {
      this.wait = SHOW;
      const down = [], moved = [];
      for (let n = 0; n < 128; n += 1) if (x.sounds(n)) down.push(n);
      for (let bits = x.moved() >>> 0, k = 0; bits; bits >>>= 1, k += 1) if (bits & 1) moved.push([k, x.get(k)]);
      this.port.postMessage({ picture: x.picture(), down, moved, demo: x.playing() !== 0 });
    }
    return true;
  }
});
