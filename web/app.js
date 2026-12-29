// The page: it draws the instrument chosen (instruments.json, written by scripts/describe_wasm.mjs), loads its WebAssembly module and
// plays it in processor.js.
const $ = (id) => document.getElementById(id);
const el = (tag, props = {}, ...children) => { const e = Object.assign(document.createElement(tag), props); e.append(...children); return e; };
const { settings, halls, arrays, instruments } = await fetch("instruments.json").then((r) => r.json());
const number = Object.fromEntries(settings.map(([name], k) => [name, k]));
const values = settings.map(([, , , , , usual]) => usual);
const upper = (s) => s[0].toUpperCase() + s.slice(1);

let context, node, instrument, loading = 0, demo = false, seen = { picture: [], down: [] };
const modules = {};
const send = (...messages) => node?.port.postMessage(messages);

// ---- Settings
const percent = (x) => `${Math.round(100 * x)} %`;
const GROUPS = [
  ["Hands", ["Dynamics", "Vibrato", "Vibrato rate", "Bow place", "Mute", "Bend range", "Variation"]],
  ["Guitar", ["Pickups", "Guitar volume", "Tone", "Bridge pickup", "Neck pickup"]],
  ["Hall", ["Hall", "Room level", "Microphones", "Mic. back", "Mic. height", "Seat angle", "Seat distance", "Volume"]]];
const HINTS = {
  Dynamics: "At the left end, the level follows the velocity of the keys; else it is that of the bow or of the finger", Mute: "A mute on the bridge",
  "Bow place": "From the fingerboard to the bridge", Variation: "How much each attack differs from the one before", Microphones: "The pair, or the three, in front of the player",
};
function available(name) {
  const x = instrument;
  switch (name) {
    case "Dynamics": case "Bow place": return x.bowed;
    case "Mute": return x.mute;
    case "Pickups": return x.positions.length > 1;
    case "Guitar volume": case "Tone": return x.electric;
    case "Bridge pickup": case "Neck pickup": return x.blend;
    default: return true;
  }
}
const show = []; // by number: draws the value of a setting
function change(k, value) { values[k] = value; show[k]?.(); send(["set", k, value]); }

function control(name) {
  const k = number[name], [, unit, low, high, step] = settings[k];
  const choices = { Hall: halls, Microphones: arrays, Pickups: instrument.positions, Mute: ["Off", "On"] }[name];
  if (choices) {
    const input = el("select", {}, ...choices.map((c, i) => el("option", { value: i, textContent: upper(c) })));
    input.addEventListener("change", () => change(k, Number(input.value)));
    (show[k] = () => { input.value = values[k]; })();
    return el("label", { title: HINTS[name] ?? "" }, name, el("output"), input);
  }
  const output = el("output"), input = el("input", { type: "range", min: low, max: high, step });
  const text = (x) => (name === "Dynamics" && x < 0 ? "velocity" : name === "Room level" && x <= low ? "none" : unit ? `${x.toFixed(step < 1 ? 1 : 0)} ${unit === "deg" ? "°" : unit}` : percent(x));
  input.addEventListener("input", () => change(k, Number(input.value)));
  input.addEventListener("dblclick", () => change(k, usual(k)));
  (show[k] = () => { input.value = values[k]; output.textContent = text(values[k]); })();
  return el("label", { title: HINTS[name] ?? "" }, name, output, input);
}
const usual = (k) => instrument.usual.find(([of]) => of === k)?.[1] ?? settings[k][5];

function draw() {
  show.length = 0;
  $("settings").replaceChildren(...GROUPS.map(([title, names]) => [title, names.filter(available)]).filter(([, names]) => names.length)
    .map(([title, names]) => el("fieldset", {}, el("legend", { textContent: title }), ...names.map(control))));
  const buttons = instrument.articulations.map((a, i) => el("button", { textContent: upper(a), onclick: () => change(number.Articulation, i) }));
  show[number.Articulation] = () => buttons.forEach((b, i) => b.setAttribute("aria-pressed", i === values[number.Articulation]));
  show[number.Articulation]();
  $("articulations").replaceChildren(...buttons);
  $("demo").title = instrument.phrase;
  const note = (n) => `${["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"][n % 12]}${Math.floor(n / 12) - 1}`;
  $("switches").textContent = `MIDI: the keys ${note(instrument.first)} to ${note(instrument.first + instrument.articulations.length - 1)} choose the articulation, controller 1 is ${
    instrument.bowed ? "the dynamics, 74 the place of the bow, 76 and 77 the rate and the depth of the vibrato" : "the vibrato, 76 its rate"}, 7 the volume, 64 the pedal.`;
  keyboard(instrument.low, instrument.high);
  seen = { picture: [], down: [] };
  paint();
}

// ---- The keyboard
const isBlack = (n) => [1, 3, 6, 8, 10].includes(n % 12);
const whites = (n) => Math.floor(n / 12) * 7 + [0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6][n % 12]; // white keys below
let keys = [];
function keyboard(low, high) {
  const first = whites(low), w = 100 / (whites(high) + 1 - first);
  keys = [];
  $("keys").replaceChildren();
  for (let n = low; n <= high; n += 1) {
    const k = el("i", { className: isBlack(n) ? "black" : "" }), x = (whites(n) - first) * w;
    k.dataset.note = n;
    k.style.left = `${isBlack(n) ? x - 0.3 * w : x}%`;
    k.style.width = `${isBlack(n) ? 0.6 * w : w}%`;
    keys[n] = k;
    $("keys").append(k);
  }
}
/** Plays the note under each pointer, on an element: at(event) gives the note, or null. */
function pointers(box, at) {
  const held = new Map();
  const move = (e, n) => {
    const was = held.get(e.pointerId) ?? null;
    if (n === was) return;
    if (n !== null) send(["key", n, 1]);
    if (was !== null) send(["key", was, 0]);
    held.set(e.pointerId, n);
  };
  const up = (e) => { if (held.has(e.pointerId)) { move(e, null); held.delete(e.pointerId); } };
  box.addEventListener("pointerdown", async (e) => {
    e.preventDefault();
    if (!node) { await start(); return; }
    box.setPointerCapture(e.pointerId);
    held.set(e.pointerId, null);
    move(e, at(e));
  });
  box.addEventListener("pointermove", (e) => { if (held.has(e.pointerId)) move(e, at(e)); });
  box.addEventListener("pointerup", up);
  box.addEventListener("pointercancel", up);
}
pointers($("keys"), (e) => { const n = document.elementFromPoint(e.clientX, e.clientY)?.dataset?.note; return n === undefined ? null : Number(n); });

// ---- The strings, from the nut (left) to the bridge
const canvas = $("strings"), NUT = 46, BRIDGE = 26;
const place = (stop, width) => NUT + (width - NUT - BRIDGE) * (1 - 2 ** (-stop / 12));
pointers(canvas, (e) => {
  const r = canvas.getBoundingClientRect(), n = instrument.tuning.length;
  const s = n - 1 - Math.min(n - 1, Math.max(0, Math.floor((e.clientY - r.top) / r.height * n)));
  const x = Math.min(0.95, Math.max(0, (e.clientX - r.left - NUT) / (r.width - NUT - BRIDGE)));
  return Math.min(instrument.high, instrument.tuning[s] + Math.ceil(-12 * Math.log2(1 - x) - 0.15));
});
function paint() {
  const g = canvas.getContext("2d"), scale = devicePixelRatio, width = canvas.clientWidth, height = canvas.clientHeight, n = instrument.tuning.length;
  if (canvas.width !== width * scale || canvas.height !== height * scale) { canvas.width = width * scale; canvas.height = height * scale; }
  g.setTransform(scale, 0, 0, scale, 0, 0);
  g.clearRect(0, 0, width, height);
  g.font = "12px system-ui";
  g.textBaseline = "middle";
  const end = width - BRIDGE;
  g.fillStyle = "#1a100c";
  g.fillRect(NUT, 0, place(instrument.bowed ? 28 : 20, width) - NUT, height); // the fingerboard
  if (instrument.fretted) for (let k = 1; k <= 20; k += 1) { g.fillStyle = "#6d5647"; g.fillRect(place(k, width) - 1, 0, 1.5, height); }
  g.fillStyle = "#e2b26a";
  g.fillRect(NUT - 3, 0, 3, height);
  g.fillRect(end, 0, 4, height);
  instrument.tuning.forEach((note, s) => {
    const [stop = 0, motion = 0, bow = 0] = seen.picture.slice(3 * s, 3 * s + 3), y = height * (n - s - 0.5) / n, from = place(Math.max(0, stop), width);
    g.strokeStyle = "#cdb9a2";
    g.lineWidth = 1 + 1.6 * (n - 1 - s) / n;
    g.beginPath(); g.moveTo(NUT, y); g.lineTo(end, y); g.stroke();
    const swing = 0.4 * height / n * motion ** 1.5;
    if (swing > 0.3) {
      g.fillStyle = "#e2b26a66";
      g.beginPath();
      g.moveTo(from, y);
      g.quadraticCurveTo((from + end) / 2, y - 2 * swing, end, y);
      g.quadraticCurveTo((from + end) / 2, y + 2 * swing, from, y);
      g.fill();
    }
    if (stop > 0.05) { g.fillStyle = "#f3e6d0"; g.beginPath(); g.arc(from, y, 6, 0, 7); g.fill(); }
    if (Math.abs(bow) > 0.005) {
      const x = end - (0.03 + 0.12 * (1 - values[number["Bow place"]])) * (end - NUT);
      g.strokeStyle = "#c2622d"; g.lineWidth = 7;
      g.beginPath(); g.moveTo(x - 5, y - 0.45 * height / n); g.lineTo(x + 5, y + 0.45 * height / n); g.stroke();
      g.fillStyle = "#f3e6d0"; g.fillText(bow > 0 ? "▲" : "▼", x + 14, y);
    }
    g.fillStyle = "#b59a85";
    g.fillText(["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"][note % 12] + (Math.floor(note / 12) - 1), 12, y);
  });
}

// ---- Sound
const compiled = (id) => (modules[id] ??= fetch(`wasm/${id}.wasm`).then((r) => { if (!r.ok) throw new Error(`no module for ${id}`); return r.arrayBuffer(); }).then((b) => WebAssembly.compile(b)));
const everything = () => values.map((value, k) => [k, value]).filter(([k]) => k !== number.Instrument);

async function start() {
  if (!context) {
    context = new AudioContext({ sampleRate: 48000, latencyHint: "interactive" });
    context.onstatechange = status;
    await context.audioWorklet.addModule("processor.js");
  }
  await context.resume();
  if (!node) {
    const next = new AudioWorkletNode(context, "vibestrings", { numberOfInputs: 0, outputChannelCount: [2] });
    next.onprocessorerror = () => { $("status").textContent = "The audio engine stopped: reload the page"; };
    next.port.onmessage = ({ data }) => { if (!data.using) telemetry(data); };
    next.connect(context.destination);
    node = next;
    await use();
  }
  status();
}
async function use() {
  const turn = (loading += 1), { id } = instrument;
  $("status").textContent = "Loading the instrument…";
  const module = await compiled(id);
  if (turn === loading) send(["use", id, module, everything()]);
}
function status() {
  const on = context?.state === "running" && node;
  $("audio").textContent = on ? "Audio on" : "Start audio";
  $("audio").classList.toggle("lit", !on);
  $("status").textContent = on ? (instrument.bowed ? "Four strings and their body" : `${instrument.tuning.length} strings and their ${instrument.electric ? "pickups" : "body"}`) : "Audio is off";
}
function telemetry(t) {
  if (demo !== t.demo) { demo = t.demo; $("demo").setAttribute("aria-pressed", demo); }
  for (const [k, value] of t.moved) { values[k] = value; show[k]?.(); }
  const was = seen.down;
  seen = t;
  for (const n of was) if (!t.down.includes(n)) keys[n]?.classList.remove("down");
  for (const n of t.down) keys[n]?.classList.add("down");
  paint();
}

function choose(index) {
  instrument = instruments[index];
  values[number.Instrument] = index;
  values[number.Articulation] = 0;
  for (const name of ["Dynamics", "Vibrato", "Bridge pickup", "Neck pickup"]) values[number[name]] = usual(number[name]);
  values[number.Pickups] = 0;
  values[number.Mute] = 0;
  held.clear();
  draw();
  if (node) use().then(status);
}

// ---- Buttons, computer keyboard, MIDI
$("instrument").append(...instruments.map(({ name }, i) => el("option", { value: i, textContent: name })));
$("instrument").addEventListener("change", () => choose(Number($("instrument").value)));
$("audio").addEventListener("click", () => (context?.state === "running" ? context.suspend() : start()));
$("demo").addEventListener("click", async () => { const on = !demo; await start(); send(["demo", on]); });
const stop = () => { held.clear(); send(["demo", false], ["stop"]); };
$("stop").addEventListener("click", stop);

// By position, so that AZERTY and QWERTY play the same keys
const CODES = ["KeyA", "KeyW", "KeyS", "KeyE", "KeyD", "KeyF", "KeyT", "KeyG", "KeyY", "KeyH", "KeyU", "KeyJ", "KeyK", "KeyO", "KeyL", "KeyP", "Semicolon"];
const held = new Map();
let octave = 0;
addEventListener("keydown", (e) => {
  if (e.metaKey || e.ctrlKey || e.altKey || e.repeat || e.target.matches?.("select, input")) return;
  if (e.code === "Escape") stop();
  if (e.code === "Digit1" || e.code === "Digit2") octave = Math.min(3, Math.max(0, octave + (e.code === "Digit2" ? 1 : -1)));
  const k = CODES.indexOf(e.code);
  if (k < 0 || held.has(e.code)) return;
  const n = 12 * (Math.ceil(instrument.low / 12) + octave) + k;
  if (n > instrument.high) return;
  held.set(e.code, n);
  send(["key", n, 1]);
});
addEventListener("keyup", (e) => { if (held.has(e.code)) { send(["key", held.get(e.code), 0]); held.delete(e.code); } });
addEventListener("blur", () => { held.forEach((n) => send(["key", n, 0])); held.clear(); });
addEventListener("resize", paint);

let access = null;
$("midi").addEventListener("click", async () => {
  if (!navigator.requestMIDIAccess) { $("status").textContent = "This browser has no MIDI input: use Chrome, Edge or Firefox"; return; }
  try {
    access ??= await navigator.requestMIDIAccess();
  } catch (e) { $("status").textContent = `MIDI refused by the browser: ${e.message}`; return; }
  await start();
  access.onstatechange = listen;
  listen();
});
function listen() {
  const inputs = [...access.inputs.values()].filter((input) => input.state === "connected");
  for (const input of inputs) input.onmidimessage = ({ data: [status, a = 0, b = 0] }) => { if (status < 0xf0) send(["midi", status, a, b]); };
  $("midi").textContent = `MIDI: ${inputs.length || "no"} input${inputs.length > 1 ? "s" : ""}`;
  $("midi").title = inputs.map((input) => input.name).join(", ") || "Plug in a MIDI keyboard: it will be found";
  $("midi").setAttribute("aria-pressed", inputs.length > 0);
}

$("instrument").value = 0;
choose(0);
