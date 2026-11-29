// NorthRay Writing Studio (0.113): NorthRay Glyph's symbols by short code. Typing a colon and a letter lists the symbols
// whose names fit (the book's world's sets first, then every world's: the app sends them in that order); Enter or Tab
// puts the chosen one in. Typing a symbol's whole code, as :crossed-swords:, turns into it at the closing colon.
// The pure parts are here so they can be tested; the editor shows the list.

// The symbols: [{c: the character, n: its code ("crossed-swords"), name, set}], as the app sent them.
let symbols = [];
export function setSymbols(list) {
  symbols = (Array.isArray(list) ? list : []).filter((s) => s && typeof s.c === "string" && s.c && typeof s.n === "string" && /^[\p{L}\p{N}-]{1,60}$/u.test(s.n));
}
export function allSymbols() { return symbols; }

// The start of a code just before the cursor: ":" after a space, an opening bracket or quote, or the paragraph's start,
// then a letter or digit and more of them or dashes. {query, length} (length includes the colon), or null.
export function codeBefore(textBefore) {
  const m = /(^|[\s([{"'“‘—–])(:([\p{L}\p{N}][\p{L}\p{N}-]{0,40}))$/u.exec(textBefore);
  return m ? { query: m[3].toLocaleLowerCase(), length: m[2].length } : null;
}

// A whole code ending in the colon just typed: the symbol and how much text it replaces (without the new colon), or null.
export function wholeCode(textBefore) {
  const at = codeBefore(textBefore);
  if (!at) return null;
  const s = symbols.find((x) => x.n === at.query);
  return s ? { symbol: s, length: at.length } : null;
}

// Symbols fitting a query: names starting with it first, then those with a word starting with it, then containing it.
export function matching(query, limit = 8) {
  const q = String(query || "").toLocaleLowerCase();
  if (!q) return [];
  const starts = [], words = [], has = [];
  for (const s of symbols) {
    if (s.n.startsWith(q)) starts.push(s);
    else if (s.n.split("-").some((w) => w.startsWith(q))) words.push(s);
    else if (s.n.includes(q)) has.push(s);
  }
  return [...starts, ...words, ...has].slice(0, limit);
}
