import test from "node:test";
import assert from "node:assert/strict";
import { replacement } from "../src/symbols.js";

test("the interrobang", () => {
  assert.deepEqual(replacement("What", "?", []), null);
  const r = replacement("What?", "!", []);
  assert.equal(r.text, "‽"); assert.equal(r.length, 1);
  assert.equal(replacement("No!", "?", []).text, "‽");
});
test("maths and marks", () => {
  assert.equal(replacement("5 +", "-", []).text, "±");
  assert.equal(replacement("a -", ">", []).text, "→");
  assert.equal(replacement("Smith (c", ")", []).text, "©");
  assert.equal(replacement("5 x ", "3", []).text, " × 3");
  assert.equal(replacement("tax", "3", []), null);
});
test("fractions wait for the space", () => {
  assert.equal(replacement("1/2", "0", []), null);
  assert.equal(replacement("1/2", " ", []).text, "½ ");
  assert.equal(replacement("at 3/4", " ", []).text, "¾ ");
  assert.equal(replacement("11/2", " ", []), null);   // 11/2 is not a half
});
test("a world's own shortcuts win", () => {
  const custom = [{ from: "ae", to: "æ" }, { from: "?!", to: "?!" }];
  assert.equal(replacement("Ælfr, ", "a", custom), null);
  assert.equal(replacement("ca", "e", custom).text, "æ");
  assert.equal(replacement("Hi?", "!", custom).text, "?!");   // overrides the built-in
  assert.equal(replacement("x", "y", [{ from: "a", to: "b" }]), null);   // too short to be a shortcut
});
