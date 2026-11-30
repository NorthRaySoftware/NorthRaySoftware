// Inner text as it's pasted (0.146): text marked by hand in a draft (*asterisks*, <angle brackets>, ‘single quotes’,
// a run of italics...) becomes the book's inner-text style as it comes in, when the book says to (Typesetting › Inner
// text › When pasting). Words inside dialogue are skipped, and anything that could be read two ways is left as it is
// for Review › Inner text, which shows each place. The same rules as the app's converter (studio/innertext), kept
// to the sure cases.
import { Slice } from "prosemirror-model";
import { Transform } from "prosemirror-transform";

// The pairs each marking uses. `custom` and `note` take their marks from the options.
const PAIRS = {
  asterisks: ["*", "*"], underscores: ["_", "_"], angle: ["<", ">"], square: ["[", "]"], curly: ["{", "}"],
  "single quotes": ["‘", "’"],
};

const isWordChar = (c) => !!c && /[\p{L}\p{N}]/u.test(c);

// The ranges of a paragraph's text that are speech: between double quotes (curly, or straight in pairs), and between
// single ones too when the book's dialogue uses them.
export function speechRanges(text, dialogueSingle) {
  const out = [];
  const scan = (open, close) => {
    let at = -1;
    for (let i = 0; i < text.length; i++) {
      const c = text[i];
      if (at < 0 && c === open) at = i;
      else if (at >= 0 && c === close) {
        // A closing single quote inside a word is an apostrophe, not the end of the speech.
        if (close === "’" && isWordChar(text[i - 1]) && isWordChar(text[i + 1])) continue;
        out.push([at, i + 1]);
        at = -1;
      }
    }
    if (at >= 0) out.push([at, text.length]);   // speech running on to the next paragraph
  };
  scan("“", "”");
  if (dialogueSingle) scan("‘", "’");
  // Straight double quotes, in pairs.
  let at = -1;
  for (let i = 0; i < text.length; i++)
    if (text[i] === '"') { if (at < 0) at = i; else { out.push([at, i + 1]); at = -1; } }
  return out;
}

// Matches in one paragraph's text: [start, end, innerStart, innerEnd] for each, sure ones only.
export function findMarked(text, opts) {
  const marking = opts.marking;
  const pair = marking === "custom" || marking === "note" ? [opts.open || "", opts.close || ""] : PAIRS[marking];
  if (!pair || !pair[0] || !pair[1]) return [];
  if (marking === "single quotes" && opts.dialogueSingle) return [];   // single quotes are the book's speech
  const speech = speechRanges(text, opts.dialogueSingle);
  const inSpeech = (i) => speech.some(([a, b]) => i >= a && i < b);
  const [open, close] = pair;
  const out = [];
  let i = 0;
  while (i < text.length) {
    const s = text.indexOf(open, i);
    if (s < 0) break;
    let e = text.indexOf(close, s + open.length);
    // A closing single quote inside a word ("can’t") isn't the end.
    while (e >= 0 && marking === "single quotes" && isWordChar(text[e - 1]) && isWordChar(text[e + 1])) e = text.indexOf(close, e + 1);
    if (e < 0) break;
    const inner = text.slice(s + open.length, e);
    const before = text[s - 1], after = text[e + close.length];
    const sure =
      inner.trim().length > 0 && inner.length <= 600 && inner === inner.trim() &&
      !inSpeech(s) && !(open === close && open.length === 1 && (inner.includes(open))) &&
      // A doubled marker ("**bold**") is something else.
      !(open.length === 1 && (text[s + 1] === open || before === open)) &&
      // The marks sit at word edges: not inside a word (snake_case, "can’t").
      !isWordChar(before) && !isWordChar(after) &&
      // Single quotes: the opening one starts a word.
      (marking !== "single quotes" || isWordChar(inner[0]) || /[\p{P}]/u.test(inner[0]));
    if (sure) { out.push([s, e + close.length, s + open.length, e]); i = e + close.length; }
    else i = s + open.length;
  }
  return out;
}

// The slice with the marked runs turned into inner text (or notes to self, `style` "note"). Returns { slice, count }.
export function convertSlice(slice, schema, opts) {
  if (!opts || !opts.marking) return { slice, count: 0 };
  let doc;
  // Words pasted inside a paragraph come as text alone: put in a paragraph to work on, and taken out again after.
  const inline = slice.content.firstChild && slice.content.firstChild.isInline;
  try {
    doc = schema.node("doc", null, inline ? [schema.node("paragraph", null, slice.content)] : slice.content);
    doc.check();
  } catch { return { slice, count: 0 }; }
  const markOf = opts.style === "note" ? schema.marks.draft.create() : schema.marks.inner.create({ style: opts.style || "thought" });
  const tr = new Transform(doc);
  const edits = [];   // [from, to, innerFrom, innerTo] in doc positions
  doc.descendants((node, pos) => {
    if (!node.isTextblock || node.type.spec.code) return true;
    if (opts.marking === "italics") {
      // A run of three or more words in italics (shorter ones are often a title or a word stressed).
      const em = schema.marks.em;
      let start = -1, words = "";
      const flushRun = (end) => {
        if (start >= 0 && words.trim().split(/\s+/).length >= 3) edits.push([start, end, start, end, true]);
        start = -1; words = "";
      };
      node.forEach((child, offset) => {
        const at = pos + 1 + offset;
        if (child.isText && em.isInSet(child.marks)) { if (start < 0) start = at; words += child.text; }
        else flushRun(at);
      });
      flushRun(pos + 1 + node.content.size);
      return false;
    }
    let text = "";
    node.forEach((child) => { text += child.isText ? child.text : "￼"; });
    for (const [s, e, is, ie] of findMarked(text, opts)) edits.push([pos + 1 + s, pos + 1 + e, pos + 1 + is, pos + 1 + ie, false]);
    return false;
  });
  if (!edits.length) return { slice, count: 0 };
  // From the end, so earlier positions stay put.
  for (const [s, e, is, ie, italics] of edits.reverse()) {
    if (italics) {
      tr.removeMark(s, e, schema.marks.em);
      tr.addMark(s, e, markOf);
      continue;
    }
    if (opts.keepMarks) { tr.addMark(s, e, markOf); continue; }
    tr.delete(ie, e);
    tr.addMark(is, ie, markOf);
    tr.delete(s, is);
  }
  return { slice: new Slice(inline ? tr.doc.firstChild.content : tr.doc.content, slice.openStart, slice.openEnd), count: edits.length };
}
