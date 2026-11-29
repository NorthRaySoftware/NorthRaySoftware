// Pasting (0.110): every paste is tidied, including words pasted inside a paragraph with no paragraph round them.
import { test } from "node:test";
import assert from "node:assert/strict";
import { Schema, Fragment, Slice } from "prosemirror-model";
import { tidySlice, typographic } from "../src/paste.js";

const schema = new Schema({
  nodes: {
    doc: { content: "block+" }, text: { group: "inline" },
    paragraph: { group: "block", content: "inline*" },
    hard_break: { group: "inline", inline: true },
  },
  marks: { strong: {}, code: {} },
});

test("typographic quotes, dashes and ellipses", () => {
  assert.equal(typographic(`She said "it's fine," and left...`, ""), "She said “it’s fine,” and left…");
  assert.equal(typographic("well--yes", ""), "well—yes");
  assert.equal(typographic("a---b", ""), "a---b");
  assert.equal(typographic(`"x"`, "a"), "”x”");   // after a letter: closing
});

test("words pasted inside a paragraph (inline only) are tidied", () => {
  const frag = Fragment.from([schema.text(`She said `), schema.text(`"it's fine,"`, [schema.marks.strong.create()]), schema.text(` and left.`)]);
  const out = tidySlice(new Slice(frag, 0, 0), schema, " ");
  assert.equal(out.content.textBetween(0, out.content.size), "She said “it’s fine,” and left.");
  assert.equal(out.content.child(1).marks.length, 1);   // bold kept
});

test("code keeps straight quotes", () => {
  const frag = Fragment.from([schema.text(`x = "a"`, [schema.marks.code.create()])]);
  const out = tidySlice(new Slice(frag, 0, 0), schema, "");
  assert.equal(out.content.textBetween(0, out.content.size), `x = "a"`);
});

test("a paragraph pasted whole is tidied", () => {
  const frag = Fragment.from(schema.nodes.paragraph.create(null, schema.text(`"Yes," he said.`)));
  const out = tidySlice(new Slice(frag, 1, 1), schema, "");
  assert.equal(out.content.firstChild.textContent, "“Yes,” he said.");
});
