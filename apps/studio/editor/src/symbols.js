// NorthRay Writing Studio (0.182): typing shortcuts for symbols. As you type, a short run of characters turns into the
// symbol it stands for; Backspace straight afterwards puts back what you typed. The built-in list is here; a world adds
// its own (World page, Typing shortcuts), kept in the library and sent with the view. Pure, so they can be tested.

// Replaced the moment the last character is typed: [what is typed (the end of the text before the cursor), the symbol].
export const IMMEDIATE = [
  ["?!", "‽"], ["!?", "‽"],            // interrobang
  ["+-", "±"], ["!=", "≠"], ["<=", "≤"], [">=", "≥"],
  ["->", "→"], ["<-", "←"], ["=>", "⇒"],
  ["(c)", "©"], ["(r)", "®"], ["(tm)", "™"], ["(deg)", "°"],
  ["(sec)", "§"], ["(par)", "¶"], ["(bullet)", "•"], ["(ast)", "⁂"],
];
// Replaced when a space follows, so 1/20 isn't turned into a half and a nought.
export const AFTER_SPACE = [["1/2", "½"], ["1/3", "⅓"], ["2/3", "⅔"], ["1/4", "¼"], ["3/4", "¾"]];

// The text before the cursor and a typed character: the rule that fires, {length of what's replaced, text}, or null.
// `custom` is [{from, to}] from the world; a custom shortcut wins over a built-in one.
export function replacement(before, typed, custom = []) {
  const text = before + typed;
  for (const c of custom) {
    if (c && typeof c.from === "string" && c.from.length >= 2 && typeof c.to === "string" && c.to && text.endsWith(c.from)) return { length: c.from.length - typed.length, text: c.to, typed: c.from };
  }
  if (typed === " ") {
    for (const [from, to] of AFTER_SPACE) {
      const b = before;
      if (b.endsWith(from) && (b.length === from.length || /[\s([{"“‘]/.test(b[b.length - from.length - 1]))) return { length: from.length, text: to + " ", typed: from + " " };
    }
    const m = /(\d)\s?x\s?(\d)$/.exec(before);   // "3 x 4" keeps its spaces: 3 × 4 (the closing digit isn't typed yet here)
    void m;
    return null;
  }
  for (const [from, to] of IMMEDIATE) {
    if (text.endsWith(from)) return { length: from.length - typed.length, text: to, typed: from };
  }
  // 3 x 4 -> 3 × 4, once the second number's first digit is typed.
  if (/\d/.test(typed)) {
    const m = /(\d) x $/.exec(before);
    if (m) return { length: 3, text: " × " + typed, typed: " x " + typed };
  }
  return null;
}
