import { test } from "node:test";
import assert from "node:assert/strict";
import { setSymbols, codeBefore, wholeCode, matching, allSymbols } from "../src/shortcodes.js";

const list = [
  { c: "", n: "crossed-swords", name: "Crossed Swords", set: "Isle Marks" },
  { c: "", n: "wave", name: "Wave", set: "Isle Marks" },
  { c: "", n: "sword-and-moon", name: "Sword and Moon", set: "Night" },
  { c: "", n: "tidewater", name: "Tidewater", set: "Night" },
];

test("codes start after a space, a bracket, a quote or the start, not inside words or times", () => {
  assert.deepEqual(codeBefore("He drew :cro"), { query: "cro", length: 4 });
  assert.deepEqual(codeBefore(":w"), { query: "w", length: 2 });
  assert.deepEqual(codeBefore("(“:Wave"), { query: "wave", length: 5 });
  assert.equal(codeBefore("at 10:30"), null);       // a time
  assert.equal(codeBefore("Note:this"), null);      // inside a word
  assert.equal(codeBefore("He said: "), null);      // a colon in prose
  assert.equal(codeBefore("He said :"), null);      // nothing after it yet
});

test("a whole code turns into its symbol", () => {
  setSymbols(list);
  assert.deepEqual(wholeCode("The :wave"), { symbol: list[1], length: 5 });
  assert.deepEqual(wholeCode(":crossed-swords"), { symbol: list[0], length: 15 });
  assert.equal(wholeCode("The :waves"), null);
  assert.equal(wholeCode("10:wave"), null);
});

test("the list: names starting with it, then a word starting with it, then containing it", () => {
  setSymbols(list);
  assert.deepEqual(matching("sw").map((s) => s.n), ["sword-and-moon", "crossed-swords"]);
  assert.deepEqual(matching("wa").map((s) => s.n), ["wave", "tidewater"]);
  assert.deepEqual(matching("moon").map((s) => s.n), ["sword-and-moon"]);
  assert.deepEqual(matching(""), []);
  assert.equal(matching("a", 2).length, 2);
});

test("bad entries are left out", () => {
  setSymbols([...list, { c: "", n: "empty" }, { c: "x", n: "has space" }, null, { c: "y" }]);
  assert.equal(allSymbols().length, 4);
  setSymbols("nonsense");
  assert.equal(allSymbols().length, 0);
});
