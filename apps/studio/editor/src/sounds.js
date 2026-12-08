// NorthRay Writing Studio: typing sounds (0.128; recorded since 0.132).
//
// Three sets of real key presses from open-licensed recordings (web/sounds/, built by tools/build-sounds.py; see
// licenses/typing-sounds.txt): a soft keyboard, a mechanical one and a typewriter. Ordinary keys, Space, Enter and
// Backspace each have their own recordings; every press picks one at random with a slightly different pitch and level,
// so no two keystrokes sound alike. The typewriter's bell and carriage return have no free recordings, so they're made
// here in code (render below).
//
// The recordings are fetched and decoded as soon as a set is chosen, so the first key press plays at once.

export const SETS = ["soft", "mechanical", "typewriter"];
// Sets from before 0.132, made in code, map onto the nearest recorded one.
export function setName(v) { return { keyboard: "mechanical", laptop: "soft", pencil: "soft" }[v] || v; }
export const KINDS = ["letter", "space", "enter", "backspace", "bell"];
// What render() still makes in code: the typewriter's carriage return (Enter) and bell.
export const MADE = [["typewriter", "enter"], ["typewriter", "bell"]];
const TAKES = 4;

// A small, seeded random source, so each take is the same every time it's made.
function rng(seed) {
  let s = seed >>> 0 || 1;
  return () => { s ^= s << 13; s >>>= 0; s ^= s >> 17; s ^= s << 5; s >>>= 0; return (s / 4294967296) * 2 - 1; };
}

// Biquad filters (RBJ cookbook), run over a whole buffer.
function biquad(x, type, freq, q, rate) {
  const w = (2 * Math.PI * Math.min(freq, rate * 0.45)) / rate, cos = Math.cos(w), alpha = Math.sin(w) / (2 * q);
  let b0, b1, b2;
  const a0 = 1 + alpha, a1 = -2 * cos, a2 = 1 - alpha;
  if (type === "low") { b0 = (1 - cos) / 2; b1 = 1 - cos; b2 = (1 - cos) / 2; }
  else if (type === "high") { b0 = (1 + cos) / 2; b1 = -(1 + cos); b2 = (1 + cos) / 2; }
  else { b0 = alpha; b1 = 0; b2 = -alpha; }   // band
  const y = new Float32Array(x.length);
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (let i = 0; i < x.length; i++) {
    const v = (b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
    x2 = x1; x1 = x[i]; y2 = y1; y1 = v; y[i] = v;
  }
  return y;
}

// Building blocks, each added into `out` at `at` seconds.
function noiseBurst(out, rate, rand, { at = 0, dur, decay, type = "band", freq, q = 1, gain }) {
  const n = Math.min(out.length - Math.floor(at * rate), Math.floor(dur * rate));
  if (n <= 0) return;
  let buf = new Float32Array(n);
  for (let i = 0; i < n; i++) buf[i] = rand();
  buf = biquad(buf, type, freq, q, rate);
  const start = Math.floor(at * rate);
  for (let i = 0; i < n; i++) out[start + i] += buf[i] * gain * Math.exp(-i / rate / decay);
}
function tone(out, rate, { at = 0, freq, dur, decay, gain, attack = 0.0015, drop = 0 }) {
  const start = Math.floor(at * rate), n = Math.min(out.length - start, Math.floor(dur * rate));
  let ph = 0;
  for (let i = 0; i < n; i++) {
    const t = i / rate;
    const f = freq * (1 - drop * Math.min(1, t / Math.max(decay, 1e-3)));   // a thock falls a little in pitch
    ph += (2 * Math.PI * f) / rate;
    const env = Math.min(1, t / attack) * Math.exp(-t / decay);
    out[start + i] += Math.sin(ph) * gain * env;
  }
}

// How long each sound is, in seconds.
function length(set, kind) {
  if (kind === "bell") return 1.6;
  if (set === "typewriter" && kind === "enter") return 0.62;
  return kind === "space" || kind === "enter" ? 0.14 : 0.09;
}

export function render(set, kind, take = 0, rate = 44100) {
  const out = new Float32Array(Math.ceil(length(set, kind) * rate));
  const rand = rng(1 + SETS.indexOf(set) * 1000 + KINDS.indexOf(kind) * 100 + take * 7);
  const j = (spread) => 1 + rand() * spread;   // this take's small differences
  if (kind === "bell") {
    // A small brass bell: a bright fundamental with inharmonic partials, ringing out.
    for (const [f, g, d] of [[2380, 0.55, 0.9], [5730, 0.22, 0.35], [8460, 0.1, 0.18], [1190, 0.08, 0.6]]) tone(out, rate, { freq: f, gain: g, dur: 1.6, decay: d, attack: 0.0008 });
    noiseBurst(out, rate, rand, { dur: 0.01, decay: 0.002, type: "high", freq: 6000, gain: 0.25 });
  } else if (set === "typewriter") {
    if (kind === "enter") {
      // The carriage return: the lever's ratchet, the carriage sliding back, and the stop.
      for (let i = 0; i < 9; i++) noiseBurst(out, rate, rand, { at: 0.02 + i * 0.035 * j(0.08), dur: 0.01, decay: 0.0018, freq: 2900 * j(0.1), q: 3, gain: 0.35 });
      noiseBurst(out, rate, rand, { at: 0.04, dur: 0.4, decay: 0.16, freq: 1400, q: 0.6, gain: 0.07 });
      tone(out, rate, { at: 0.44, freq: 120, dur: 0.15, decay: 0.04, gain: 0.55, drop: 0.2 });
      noiseBurst(out, rate, rand, { at: 0.44, dur: 0.05, decay: 0.01, type: "low", freq: 1200, gain: 0.5 });
    } else if (kind === "space") {
      // The space bar: no typebar, just the carriage stepping on.
      noiseBurst(out, rate, rand, { dur: 0.02, decay: 0.004, freq: 2500 * j(0.1), q: 2.5, gain: 0.4 });
      tone(out, rate, { at: 0.002, freq: 170 * j(0.05), dur: 0.08, decay: 0.025, gain: 0.3 });
    } else {
      // A typebar striking the platen: a hard transient, a short metallic ring and the body's thud.
      noiseBurst(out, rate, rand, { dur: 0.008, decay: 0.0015, type: "high", freq: 2500, gain: 0.9 });
      for (const [f, g, d] of [[1820, 0.18, 0.03], [2730, 0.12, 0.022], [4310, 0.06, 0.012]]) tone(out, rate, { freq: f * j(0.03), gain: g, dur: 0.09, decay: d, attack: 0.0005 });
      tone(out, rate, { at: 0.002, freq: (kind === "backspace" ? 180 : 135) * j(0.05), dur: 0.09, decay: 0.03, gain: 0.55, drop: 0.15 });
      noiseBurst(out, rate, rand, { at: 0.003, dur: 0.04, decay: 0.008, freq: 3200, q: 1.5, gain: 0.25 });   // the carriage's escapement
    }
  }
  // A short fade at the end, and a ceiling so nothing clips.
  const fade = Math.min(out.length, Math.floor(0.004 * rate));
  for (let i = 0; i < fade; i++) out[out.length - 1 - i] *= i / fade;
  let peak = 0;
  for (const v of out) peak = Math.max(peak, Math.abs(v));
  if (peak > 0.95) for (let i = 0; i < out.length; i++) out[i] *= 0.95 / peak;
  return out;
}

// Which sound a key makes, or "" for none (arrows, shortcuts, modifiers).
export function kindOf(e) {
  if (e.metaKey || e.altKey) return "";
  if (e.ctrlKey) {   // shortcuts sound too (0.181): deleting and undoing like Backspace, paste like Space, the rest a letter
    const k = typeof e.key === "string" ? e.key.toLowerCase() : "";
    if (k === "backspace" || k === "delete" || k === "z" || k === "y" || k === "x") return "backspace";
    if (k === "v") return "space";
    if (k === "c" || k === "b" || k === "i" || k === "u") return "letter";
    return "";
  }
  if (e.key === " ") return "space";
  if (e.key === "Enter") return "enter";
  if (e.key === "Backspace" || e.key === "Delete") return "backspace";
  if (typeof e.key === "string" && [...e.key].length === 1) return "letter";
  return "";
}

// ---------------------------------------------------------------- playing
let ctx = null;
const cache = new Map();   // "set|kind|take" -> AudioBuffer (the made-in-code bell and return)
const recorded = new Map();   // set -> {letter: [AudioBuffer], space: [...], enter: [...], backspace: [...]}
const loading = new Map();    // set -> Promise
let manifest = null;

function context() {
  if (!ctx) {
    try { ctx = new (window.AudioContext || window.webkitAudioContext)({ latencyHint: "interactive" }); } catch { ctx = null; }
  }
  return ctx;
}

// Fetches and decodes a set's recordings (once). Called when a set is chosen or the page loads with one.
export function prepare(set) {
  set = setName(set);
  if (!SETS.includes(set) || recorded.has(set) || loading.has(set)) return loading.get(set) || Promise.resolve();
  const c = context();
  if (!c) return Promise.resolve();
  const p = (manifest ? Promise.resolve(manifest) : fetch("sounds/sounds.json").then((r) => r.json()).then((m) => (manifest = m)))
    .then((m) => {
      const kinds = (m && m[set]) || {};
      const out = {};
      return Promise.all(Object.entries(kinds).map(([kind, files]) =>
        Promise.all(files.map((f) => fetch(f).then((r) => r.arrayBuffer()).then((b) => c.decodeAudioData(b)).catch(() => null)))
          .then((bufs) => { out[kind] = bufs.filter(Boolean); })))
        .then(() => { recorded.set(set, out); });
    })
    .catch(() => {})
    .finally(() => loading.delete(set));
  loading.set(set, p);
  return p;
}

function madeInCode(set, kind) {
  const take = Math.floor(Math.random() * TAKES);
  const k = set + "|" + kind + "|" + take;
  if (!cache.has(k)) {
    const data = render(set, kind, take, ctx.sampleRate);
    const b = ctx.createBuffer(1, data.length, ctx.sampleRate);
    b.copyToChannel(data, 0);
    cache.set(k, b);
  }
  return cache.get(k);
}

// The buffer for a key in a set: one of its recordings at random, or the typewriter's bell and carriage return.
function pickBuffer(set, kind, opts) {
  if (set === "typewriter" && kind === "bell") return madeInCode("typewriter", "bell");
  if (set === "typewriter" && kind === "enter") {
    if (opts && opts.carriageReturn === false) kind = "space";
    else return madeInCode("typewriter", "enter");
  }
  const r = recorded.get(set);
  if (!r) return null;
  let list = r[kind];
  if (!list || !list.length) list = r.letter || [];
  if (!list.length) return null;
  return list[Math.floor(Math.random() * list.length)];
}

// Plays one key's sound at `volume` (0 to 1), straight away. Quietly does nothing where audio isn't available.
export function play(set, kind, volume, opts) {
  set = setName(set);
  if (!SETS.includes(set) || !KINDS.includes(kind) || !(volume > 0)) return;
  try {
    const c = context();
    if (!c) return;
    if (c.state === "suspended") c.resume();
    if (!recorded.has(set)) { prepare(set); if (!(set === "typewriter" && (kind === "bell" || kind === "enter"))) return; }
    const buf = pickBuffer(set, kind, opts);
    if (!buf) return;
    const src = c.createBufferSource();
    src.buffer = buf;
    const made = set === "typewriter" && (kind === "bell" || (kind === "enter" && !(opts && opts.carriageReturn === false)));
    src.playbackRate.value = made ? 1 : 1 + (Math.random() * 2 - 1) * 0.04;
    const g = c.createGain();
    // A level that follows the ear; recordings are levelled at -6 dB, so they're lifted a little to match.
    g.gain.value = volume * volume * (0.85 + Math.random() * 0.3) * (kind === "bell" ? 0.6 : made ? 1 : 1.6);
    src.connect(g).connect(c.destination);
    src.start();
  } catch { /* no audio device, or audio not allowed: typing goes on silently */ }
}
