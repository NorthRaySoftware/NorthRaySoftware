import test from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const web = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../web/");
globalThis.fetch = async (u) => ({ text: async () => fs.readFileSync(web + u, "utf8"), json: async () => JSON.parse(fs.readFileSync(web + u, "utf8")) });
const sp = await import("../src/spell.js");
await new Promise((r) => sp.load("en-GB", r));

test("suggestions reach words several letters off", () => {
  assert.equal(sp.suggestions("skelingtons")[0], "skeletons");
  assert.equal(sp.suggestions("definately")[0], "definitely");
  assert.equal(sp.suggestions("Skelington")[0], "Skeleton");
});

test("the size-70 British dictionary and NorthRay's lists (0.126)", () => {
  // Words the old size-60 list didn't have: rarer standard words, Scots, genre, names and modern words.
  for (const w of ["dreich", "glaive", "pauldron", "barbican", "wendigo", "cantrip", "bosun", "livestream", "doomscroll",
    "wyvern", "scrying", "Siobhan", "Aberdonians", "hyperdrive", "eejit", "thou", "betwixt", "organize", "organise"])
    assert.equal(sp.misspelt(w).length, 0, w);
  // American spellings are mistakes in a British book, with the British one first.
  for (const [us, gb] of [["color", "colour"], ["Colors", "Colours"], ["catalog", "catalogue"], ["jewelry", "jewellery"], ["traveling", "travelling"]]) {
    assert.equal(sp.misspelt(us).length, 1, us);
    assert.equal(sp.suggestions(us)[0], gb);
  }
  assert.equal(sp.otherSpelling("color"), "colour");
  // Problem words kept out: real words that are nearly always a misspelling.
  for (const w of ["calender", "irregardless"]) assert.equal(sp.misspelt(w).length, 1, w);
});

test("thesaurus: words and phrases, in the word's form", async () => {
  globalThis.fetch = async (u) => ({ text: async () => fs.readFileSync(web + u, "utf8"), json: async () => JSON.parse(fs.readFileSync(web + u, "utf8")) });
  await new Promise((r) => sp.loadThesaurus(r));
  assert.ok(sp.synonyms("cave").includes("cavern"));
  assert.ok(sp.synonyms("Caves").includes("Caverns"));
  assert.ok(sp.synonyms("died").includes("perished"));
  assert.ok(sp.synonyms("died").some((s) => s.includes(" ")));              // phrases too ("passed away", ...)
  assert.ok(sp.synonyms("pass away").includes("die"));                        // a phrase looked up
  assert.ok(sp.synonyms("loud").includes("deafening"));
});

test("words with apostrophes added to the dictionary match either apostrophe", () => {
  sp.setExtraWords(["Zah'mes", "Brennick’s"]);
  assert.equal(sp.misspelt("Zah’mes and Zah'mes met Brennick's guard.").length, 0);
  sp.setExtraWords([]);
});
