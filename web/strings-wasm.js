// An instrument: its WebAssembly module (web/page.cpp) and what it needs from outside, for the AudioWorklet and for Node.

/** @param {BufferSource|WebAssembly.Module} code */
export function open(code) {
  const module = code instanceof WebAssembly.Module ? code : new WebAssembly.Module(code);
  let memory;
  const view = () => new DataView(memory.buffer);
  const stopped = (what) => { throw new Error(`the instrument stopped: ${what}`); };
  // What a module of Emscripten may ask for; the time only serves to show the load.
  const known = {
    clock_time_get: (clock, precision, at) => { view().setBigUint64(at, BigInt(Math.round(Date.now() * 1e6)), true); return 0; },
    fd_write: (fd, from, count, written) => {
      let n = 0;
      for (let k = 0; k < count; k += 1) n += view().getUint32(from + 8 * k + 4, true);
      view().setUint32(written, n, true);
      return 0;
    },
    environ_sizes_get: (count, size) => { view().setUint32(count, 0, true); view().setUint32(size, 0, true); return 0; },
    environ_get: () => 0,
    proc_exit: (status) => stopped(`exit ${status}`),
    emscripten_resize_heap: (bytes) => { memory.grow(Math.ceil(((bytes >>> 0) - memory.buffer.byteLength) / 65536)); return 1; },
    emscripten_get_now: () => Date.now(),
    emscripten_date_now: () => Date.now(),
  };
  const imports = {};
  for (const { module: from, name } of WebAssembly.Module.imports(module)) {
    (imports[from] ??= {})[name] = known[name] ?? (name.startsWith("fd_") ? () => 0 : () => stopped(name));
  }
  const x = new WebAssembly.Instance(module, imports).exports;
  memory = x.memory;
  x.__wasm_call_ctors();
  const text = (at) => {
    const bytes = new Uint8Array(memory.buffer, at);
    return String.fromCharCode(...bytes.subarray(0, bytes.indexOf(0)));
  };
  return {
    start: x.vs_start, set: x.vs_set, get: x.vs_get, midi: x.vs_midi, key: x.vs_key, demo: x.vs_demo, playing: x.vs_playing, stop: x.vs_stop, moved: x.vs_moved, sounds: x.vs_sounds,
    describe: () => JSON.parse(decodeURIComponent(escape(text(x.vs_describe())))),
    settings: () => JSON.parse(text(x.vs_settings())),
    /** 128 samples of the left channel, then 128 of the right one: valid until the next call. */
    process: () => new Float32Array(memory.buffer, x.vs_process(), 256),
    /** For each string: the stop (semitones), its motion (0 to 1), the bow (-1 to 1). */
    picture: () => { const p = new Float32Array(memory.buffer, x.vs_picture(), 25); return Array.from(p.subarray(1, 1 + 3 * p[0])); },
  };
}
