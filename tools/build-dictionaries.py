#!/usr/bin/env python3
# NorthRay Writing Studio: builds the spell checker's dictionaries (apps/studio/web/dict/).
#
#   python3 -I tools/build-dictionaries.py <ESDB/SCOWL checkout> [size]
#
# Reads the English Speller Database's data files (github.com/en-wl/wordlist, MIT-like licence) as text;
# it doesn't run any of the database's own scripts. For each of British (-ise and -ize, "B" and "Z")
# and American ("A") it keeps every word form of size <= `size` (70, SCOWL's "large") whose spelling
# belongs to that English and whose variant level is common enough, then adds NorthRay's own lists
# (tools/dict-extra/*.txt). Writes:
#   en-GB.dic, en-US.dic       one word a line (no affix flags), read by nspell with the .aff beside it
#   en-GB.alt.json             American spelling -> British, so "color" suggests "colour" first
#   en-US.alt.json             British spelling -> American
#   en-common.txt              lower-case words of size 50 or less, suggested first among equally close ones
# The .aff files and the ordinal-number lines at the top of the old .dic files are kept as they are.

import json, os, re, sys

SRC = sys.argv[1]
SIZE = int(sys.argv[2]) if len(sys.argv) > 2 else 70
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "apps", "studio", "web", "dict")
EXTRA = os.path.join(HERE, "dict-extra")

LEVEL = {"": 0, ".": 1, "=": 2, "?": 3, "v": 4, "~": 5, "V": 6, "@": 7, "-": 8, "x": 9}
MAX_LEVEL = 5
COMMON_SIZE = 50          # words this common are suggested before rarer ones as close
common = set()
ALLOWED = {"GB": set("BZ_"), "US": set("A_")}
NOSUGGEST = ("offensive-1", "offensive-2", "vulgar-1")
VARTOK = re.compile(r"^([ABZCD_]?)([.=?v~V\-@x]?)$")


def parse_variants(text):
    """'A Cv DV' -> [(code, level)], or None if this isn't variant info."""
    toks = text.split()
    out = []
    for t in toks:
        if t == "+":
            out.append(("+", 0))
            continue
        m = VARTOK.match(t)
        if not m or not t:
            return None
        out.append((m.group(1), LEVEL[m.group(2)]))
    return out


def variant_ok(variants, lang):
    if not variants:
        return True
    for code, level in variants:
        if code == "+":
            return True
        if code == "" and level <= MAX_LEVEL:
            return True
        if code in ALLOWED[lang] and level <= MAX_LEVEL:
            return True
    return False


def clean_word(w):
    """The word without annotations, or None if it shouldn't be in a speller."""
    w = w.strip().replace("†", "")
    if not w or w == "-":
        return None
    lead = ""
    if w[0] in "-@!" and len(w) > 1 and w[1] != "-":
        lead, w = w[0], w[1:]
    trail = ""
    while w and w[-1] in "*-@~!":
        trail += w[-1]
        w = w[:-1]
    if "!" in lead + trail or "~" in trail:
        return None
    if not w or " " in w or "." in w:
        return None
    if w.endswith("'s") or w.endswith("s'") or w.endswith("’s"):
        return None   # possessives: the checker takes 's off by itself
    if not re.search(r"[A-Za-z]", w):
        return None
    return w


def split_entries(text):
    out, depth, cur = [], 0, ""
    for ch in text:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    return [e.strip() for e in out]


def derived_words(entry, lang):
    if entry.startswith("(") and entry.endswith(")"):
        words = []
        for opt in entry[1:-1].split("|"):
            opt = opt.strip()
            variants = None
            if ": " in opt:
                head, word = opt.split(": ", 1)
                variants = parse_variants(head)
                if variants is None:
                    word = opt
            else:
                word = opt
            if variants is not None and not variant_ok(variants, lang):
                continue
            w = clean_word(word)
            if w:
                words.append(w)
        return words
    w = clean_word(entry)
    return [w] if w else []


def read_lines(path):
    with open(path, encoding="utf-8") as f:
        for raw in f:
            line = raw.rstrip("\n")
            if "#" in line:
                line = line.split("#", 1)[0].rstrip()
            if line.strip():
                yield line


def excluded_lemmas(path):
    out = set()
    if not os.path.exists(path):
        return out
    for line in read_lines(path):
        if line.startswith("=") or ":" in line:
            continue
        out.add(line.split(" <")[0].split(" (")[0].strip())
    return out


def build(lang, files, excluded, alt_pairs):
    words = {}            # word -> nosuggest
    group_variants = []   # within a run of lines, (variants, lemma) for the American/British map
    for path in files:
        last_lemma = None
        for line in read_lines(path):
            if ": " not in line:
                continue
            info, rest = line.split(": ", 1)
            # "50 [name] 60 US [town] 70 [moby]": each size may be for one region only.
            sizes, itoks = [], info.split()
            for i, t in enumerate(itoks):
                if t.isdigit():
                    reg = itoks[i + 1] if i + 1 < len(itoks) and itoks[i + 1] in ("US", "GB", "CA", "AU") else ""
                    if not reg or reg == lang:
                        sizes.append(int(t))
            if not sizes:
                continue
            size = min(sizes)
            variants = []
            if ": " in rest:
                head, tail = rest.split(": ", 1)
                v = parse_variants(head)
                if v is not None and "<" not in head:
                    variants, rest = v, tail
            if ": " in rest:
                lemma_info, derived = rest.split(": ", 1)
            else:
                lemma_info, derived = rest, ""
            lemma = re.split(r" [<{(]", lemma_info, maxsplit=1)[0].strip()
            usage = re.search(r"\(([^)]*)\)\s*$", lemma_info)
            nosug = bool(usage and any(n in usage.group(1) for n in NOSUGGEST))
            if lemma == "-":
                lemma = last_lemma
            else:
                last_lemma = lemma
            if lemma is None or lemma.lstrip("-@!") in excluded:
                continue
            # Spelling pairs (color/colour) for suggestions, from the lemma lines of a group.
            if variants and lemma:
                gbok = any(c in "BZ" and l <= MAX_LEVEL for c, l in variants)
                usok = any(c == "A" and l <= MAX_LEVEL for c, l in variants)
                codes = ("U" if usok else "") + ("G" if gbok else "")
                raw = [lemma.lstrip("-@!")] + [re.sub(r"^\(|\|.*$", "", e).strip().rstrip("*-@~!") for e in split_entries(derived)]
                group_variants.append((codes, raw))
            else:
                group_variants.append(("", []))
            if size > SIZE:
                continue
            if not variant_ok(variants, lang):
                continue
            forms = []
            lw = clean_word(lemma)
            if lw and rest.split(": ")[0].split(" <")[0].strip() != "-":
                forms.append(lw)
            if derived:
                for e in split_entries(derived):
                    forms.extend(derived_words(e, lang))
            for f in forms:
                words[f] = words.get(f, False) or nosug
                if size <= COMMON_SIZE and f.islower():
                    common.add(f)
        # pairs: consecutive lemma lines where one is American-only and the next British
        for (c1, f1), (c2, f2) in zip(group_variants, group_variants[1:]):
            if not f1 or not f2 or len(f1) != len(f2):
                continue
            # (American, British): one line American and not British, the other British; or the reverse
            if c1 == "U" and "G" in c2 or c2 == "G" and "U" in c1:
                pairs = list(zip(f1, f2))
            elif c2 == "U" and "G" in c1 or c1 == "G" and "U" in c2:
                pairs = list(zip(f2, f1))
            else:
                pairs = []
            for a, b in pairs:
                if a and b and a != "-" and b != "-" and a != b:
                    alt_pairs.add((a, b))
        group_variants = []
    return words


def extra_words(lang):
    out = {}
    if not os.path.isdir(EXTRA):
        return out
    for name in sorted(os.listdir(EXTRA)):
        if not name.endswith(".txt"):
            continue
        if name.startswith("gb-") and lang != "GB":
            continue
        if name.startswith("us-") and lang != "US":
            continue
        for line in read_lines(os.path.join(EXTRA, name)):
            for w in line.split():
                out[w] = False
    return out


def keep_header(path):
    """The old .dic's ordinal-number lines (digits with compound flags)."""
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")[1:]
    return [l for l in lines if l and re.match(r"^[0-9]", l)]


def main():
    data = os.path.join(SRC, "data")
    files = [os.path.join(data, n) for n in ("scowl-pre.txt", "basic", "extra", "signature") if os.path.exists(os.path.join(data, n))]
    excluded = excluded_lemmas(os.path.join(data, "exclude"))
    pairs = set()
    for lang, tag in (("GB", "en-GB"), ("US", "en-US")):
        words = build(lang, files, excluded, pairs)
        words.update({k: v for k, v in extra_words(lang).items() if k not in words})
        header = keep_header(os.path.join(OUT, tag + ".dic"))
        body = sorted(words, key=lambda w: (w.lower(), w))
        lines = header + [w + ("/!" if words[w] else "") for w in body]
        with open(os.path.join(OUT, tag + ".dic"), "w", encoding="utf-8") as f:
            f.write(str(len(lines)) + "\n" + "\n".join(lines) + "\n")
        print(tag, len(body), "words")
        globals()["WORDS_" + lang] = words
    gb, us = globals()["WORDS_GB"], globals()["WORDS_US"]
    to_gb = {a: b for a, b in sorted(pairs) if a in us and b in gb and a not in gb}
    to_us = {b: a for a, b in sorted(pairs) if a in us and b in gb and b not in us}
    with open(os.path.join(OUT, "en-GB.alt.json"), "w", encoding="utf-8") as f:
        json.dump(to_gb, f, ensure_ascii=False, separators=(",", ":"), sort_keys=True)
    with open(os.path.join(OUT, "en-US.alt.json"), "w", encoding="utf-8") as f:
        json.dump(to_us, f, ensure_ascii=False, separators=(",", ":"), sort_keys=True)
    print("pairs", len(to_gb), len(to_us))
    with open(os.path.join(OUT, "en-common.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(sorted(common)) + "\n")
    print("common", len(common))


main()
