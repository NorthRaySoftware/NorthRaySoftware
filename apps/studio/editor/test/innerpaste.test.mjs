// Inner text as it's pasted (0.146): the book's draft marking becomes its inner-text style; dialogue and unsure cases
// are left alone.
import { test } from "node:test";
import assert from "node:assert/strict";
import { Schema, Fragment, Slice } from "prosemirror-model";
import { convertSlice, findMarked } from "../src/innerpaste.js";

const schema = new Schema({
  nodes: {
    doc: { content: "block+" }, text: { group: "inline" },
    paragraph: { group: "block", content: "inline*" },
  },
  marks: { inner: { attrs: { style: {} }, excludes: "inner" }, em: {}, draft: {} },
});
const p = (...runs) => schema.node("paragraph", null, runs);
const t = (s, marks) => schema.text(s, marks);
const runs = (slice) => {
  const out = [];
  slice.content.descendants((n) => { if (n.isText) out.push([n.text, n.marks.map((m) => m.type.name + (m.attrs.style ? ":" + m.attrs.style : "")).join(",")]); });
  return out;
};

test("asterisks become a thought, the marks taken out", () => {
  const s = new Slice(Fragment.from([p(t("She looked up. *Not again,* she thought."))]), 1, 1);
  const { slice, count } = convertSlice(s, schema, { marking: "asterisks", style: "thought" });
  assert.equal(count, 1);
  assert.deepEqual(runs(slice), [["She looked up. ", ""], ["Not again,", "inner:thought"], [" she thought.", ""]]);
});

test("inside dialogue, doubled marks and marks inside words are left", () => {
  assert.equal(findMarked("“Say *please*,” she said.", { marking: "asterisks" }).length, 0);
  assert.equal(findMarked("It was **bold** of her.", { marking: "asterisks" }).length, 0);
  assert.equal(findMarked("snake_case_name and _this one_.", { marking: "underscores" }).length, 1);
});

test("single quotes skip apostrophes, and aren't looked for when dialogue uses them", () => {
  const m = findMarked("He paused. ‘It can’t be right.’ The door shut.", { marking: "single quotes" });
  assert.equal(m.length, 1);
  assert.equal("He paused. ‘It can’t be right.’ The door shut.".slice(m[0][2], m[0][3]), "It can’t be right.");
  assert.equal(findMarked("‘Go,’ she said.", { marking: "single quotes", dialogueSingle: true }).length, 0);
});

test("words pasted inside a paragraph, and notes to self", () => {
  const s = new Slice(Fragment.from([t("then [check the tide table] and on")]), 0, 0);
  const { slice, count } = convertSlice(s, schema, { marking: "note", open: "[", close: "]", style: "note" });
  assert.equal(count, 1);
  assert.deepEqual(runs(slice), [["then ", ""], ["check the tide table", "draft"], [" and on", ""]]);
});

test("a run of italics of three words or more; shorter ones stay italic", () => {
  const em = [schema.marks.em.create()];
  const s = new Slice(Fragment.from([p(t("A title, "), t("Sea Charts", em), t(". Then: "), t("this cannot be happening", em), t("."))]), 1, 1);
  const { slice, count } = convertSlice(s, schema, { marking: "italics", style: "thought" });
  assert.equal(count, 1);
  assert.deepEqual(runs(slice), [["A title, ", ""], ["Sea Charts", "em"], [". Then: ", ""], ["this cannot be happening", "inner:thought"], [".", ""]]);
});

test("nothing marked: the slice comes back as it was", () => {
  const s = new Slice(Fragment.from([p(t("Plain words."))]), 1, 1);
  assert.equal(convertSlice(s, schema, { marking: "angle", style: "thought" }).slice, s);
});
