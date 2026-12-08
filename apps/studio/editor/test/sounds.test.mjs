import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { SETS, MADE, render, kindOf, setName } from "../src/sounds.js";

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../web/");

// A 16-bit mono WAV's samples, as numbers from -1 to 1.
function samples(file) {
  const b = fs.readFileSync(web + file);
  assert.equal(b.toString("ascii", 0, 4), "RIFF", file);
  assert.equal(b.readUInt16LE(22), 1, file + ": mono");
  assert.equal(b.readUInt32LE(24), 44100, file + ": 44.1 kHz");
  const data = b.indexOf("data") + 8;
  const out = [];
  for (let i = data; i + 1 < b.length; i += 2) out.push(b.readInt16LE(i) / 32768);
  return out;
}

test("the recorded sets: every kind has several presses, each short, audible and ending in silence (0.132)", () => {
  const m = JSON.parse(fs.readFileSync(web + "sounds/sounds.json", "utf8"));
  assert.deepEqual(Object.keys(m).sort(), [...SETS].sort());
  for (const set of SETS) {
    for (const kind of ["letter", "space", "backspace", "enter"]) {
      const files = m[set][kind] || [];
      if (set === "typewriter" && kind === "enter") { assert.equal(files.length, 0); continue; }   // the return is made in code
      assert.ok(files.length >= (kind === "letter" ? 8 : 2), `${set} ${kind}: ${files.length}`);
      for (const f of files) {
        const s = samples(f);
        const peak = Math.max(...s.map(Math.abs));
        assert.ok(s.length / 44100 < 0.4, f + ": short");
        assert.ok(peak > 0.2 && peak < 0.99, f + ": audible, not clipped");
        assert.ok(Math.abs(s[s.length - 1]) < 0.01, f + ": ends in silence");
      }
    }
  }
});

test("the typewriter's bell and carriage return, made in code, are long, unclipped and end in silence", () => {
  for (const [set, kind] of MADE)
    for (const take of [0, 1, 2, 3]) {
      const s = render(set, kind, take, 44100);
      let peak = 0;
      for (const v of s) { assert.ok(Number.isFinite(v)); peak = Math.max(peak, Math.abs(v)); }
      assert.ok(peak > 0.05 && peak <= 0.951, `${kind} ${take}`);
      assert.ok(Math.abs(s[s.length - 1]) < 1e-3);
    }
  assert.ok(render("typewriter", "enter").length / 44100 > 0.5);
  assert.ok(render("typewriter", "bell").length / 44100 > 1.2);
});

test("keys map to sounds, and the old made-in-code sets map to recorded ones", () => {
  assert.equal(kindOf({ key: "a" }), "letter");
  assert.equal(kindOf({ key: "É" }), "letter");
  assert.equal(kindOf({ key: " " }), "space");
  assert.equal(kindOf({ key: "Enter" }), "enter");
  assert.equal(kindOf({ key: "Backspace" }), "backspace");
  assert.equal(kindOf({ key: "Delete" }), "backspace");
  assert.equal(kindOf({ key: "v", ctrlKey: true }), "space");
  assert.equal(kindOf({ key: "z", ctrlKey: true }), "backspace");
  assert.equal(kindOf({ key: "Backspace", ctrlKey: true }), "backspace");
  assert.equal(kindOf({ key: "b", ctrlKey: true }), "letter");
  assert.equal(kindOf({ key: "a", ctrlKey: true }), "");
  assert.equal(kindOf({ key: "z", ctrlKey: true, altKey: true }), "");
  assert.equal(kindOf({ key: "ArrowLeft" }), "");
  assert.equal(setName("keyboard"), "mechanical");
  assert.equal(setName("laptop"), "soft");
  assert.equal(setName("pencil"), "soft");
  assert.equal(setName("typewriter"), "typewriter");
});
