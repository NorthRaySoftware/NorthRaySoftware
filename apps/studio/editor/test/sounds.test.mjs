import test from "node:test";
import assert from "node:assert/strict";
import { SETS, KINDS, render, kindOf } from "../src/sounds.js";

test("every typing sound is made, audible, unclipped and ends in silence (0.128)", () => {
  for (const set of SETS)
    for (const kind of KINDS)
      for (const take of [0, 1, 2, 3]) {
        const s = render(set, kind, take, 44100);
        const what = `${set} ${kind} ${take}`;
        assert.ok(s.length > 1000, what + ": has length");
        let peak = 0, energy = 0;
        for (const v of s) { assert.ok(Number.isFinite(v), what + ": a number"); peak = Math.max(peak, Math.abs(v)); energy += v * v; }
        assert.ok(peak > 0.05, `${what}: audible (${peak.toFixed(3)})`);
        assert.ok(peak <= 0.951, `${what}: not clipped (${peak.toFixed(3)})`);
        assert.ok(Math.abs(s[s.length - 1]) < 1e-3, what + ": ends in silence");
        assert.ok(energy > 0, what);
      }
});

test("takes differ, so repeated keys don't sound like a loop", () => {
  for (const set of SETS) {
    const a = render(set, "letter", 0), b = render(set, "letter", 1);
    let diff = 0;
    for (let i = 0; i < Math.min(a.length, b.length); i++) diff += Math.abs(a[i] - b[i]);
    assert.ok(diff > 1, set);
  }
  // The same take is the same every time it's made.
  assert.deepEqual(render("keyboard", "space", 2), render("keyboard", "space", 2));
});

test("the typewriter's return is a long sound and its bell rings out; keys map to sounds", () => {
  assert.ok(render("typewriter", "enter").length / 44100 > 0.5);
  assert.ok(render("typewriter", "bell").length / 44100 > 1.2);
  assert.equal(kindOf({ key: "a" }), "letter");
  assert.equal(kindOf({ key: "É" }), "letter");
  assert.equal(kindOf({ key: " " }), "space");
  assert.equal(kindOf({ key: "Enter" }), "enter");
  assert.equal(kindOf({ key: "Backspace" }), "backspace");
  assert.equal(kindOf({ key: "Delete" }), "backspace");
  assert.equal(kindOf({ key: "v", ctrlKey: true }), "");   // paste
  assert.equal(kindOf({ key: "z", ctrlKey: true }), "");   // undo
  assert.equal(kindOf({ key: "ArrowLeft" }), "");
  assert.equal(kindOf({ key: "Shift" }), "");
});
