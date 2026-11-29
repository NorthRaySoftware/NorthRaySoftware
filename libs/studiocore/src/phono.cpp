#include "studio/phono.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <random>
#include <set>

namespace studio::phono {

using conlang::Language;

// ------------------------------------------------------------------ the chart

const std::vector<Sound>& chart() {
    using K = Kind;
    static const std::vector<Sound> s = {
        // Plosives
        {"p", "voiceless bilabial plosive", K::Consonant, "bilabial", "plosive", false, "the p in spin", "p"},
        {"b", "voiced bilabial plosive", K::Consonant, "bilabial", "plosive", true, "the b in bat", "b"},
        {"t", "voiceless alveolar plosive", K::Consonant, "alveolar", "plosive", false, "the t in stop", "t"},
        {"d", "voiced alveolar plosive", K::Consonant, "alveolar", "plosive", true, "the d in dog", "d"},
        {"ʈ", "voiceless retroflex plosive", K::Consonant, "retroflex", "plosive", false, "a t with the tongue curled back, as in Hindi", "t"},
        {"ɖ", "voiced retroflex plosive", K::Consonant, "retroflex", "plosive", true, "a d with the tongue curled back, as in Hindi", "d"},
        {"c", "voiceless palatal plosive", K::Consonant, "palatal", "plosive", false, "a k made against the roof of the mouth, like Hungarian ty", "ky"},
        {"ɟ", "voiced palatal plosive", K::Consonant, "palatal", "plosive", true, "a g made against the roof of the mouth, like Hungarian gy", "gy"},
        {"k", "voiceless velar plosive", K::Consonant, "velar", "plosive", false, "the k in skin", "k"},
        {"ɡ", "voiced velar plosive", K::Consonant, "velar", "plosive", true, "the g in go", "g"},
        {"q", "voiceless uvular plosive", K::Consonant, "uvular", "plosive", false, "a k made far back in the throat, as in Arabic qāf", "q"},
        {"ɢ", "voiced uvular plosive", K::Consonant, "uvular", "plosive", true, "a g made far back in the throat", "g"},
        {"ʔ", "glottal stop", K::Consonant, "glottal", "plosive", false, "the catch in uh-oh", "'"},
        // Nasals
        {"m", "bilabial nasal", K::Consonant, "bilabial", "nasal", true, "the m in man", "m"},
        {"ɱ", "labiodental nasal", K::Consonant, "labiodental", "nasal", true, "the m in comfort, lips on teeth", "m"},
        {"n", "alveolar nasal", K::Consonant, "alveolar", "nasal", true, "the n in no", "n"},
        {"ɳ", "retroflex nasal", K::Consonant, "retroflex", "nasal", true, "an n with the tongue curled back", "n"},
        {"ɲ", "palatal nasal", K::Consonant, "palatal", "nasal", true, "the ny in canyon (Spanish ñ)", "ny"},
        {"ŋ", "velar nasal", K::Consonant, "velar", "nasal", true, "the ng in sing", "ng"},
        {"ɴ", "uvular nasal", K::Consonant, "uvular", "nasal", true, "an ng made far back in the throat", "ng"},
        // Trills and taps
        {"ʙ", "bilabial trill", K::Consonant, "bilabial", "trill", true, "a lip trill, like brr when it's cold", "br"},
        {"r", "alveolar trill", K::Consonant, "alveolar", "trill", true, "a rolled r, as in Spanish perro", "r"},
        {"ʀ", "uvular trill", K::Consonant, "uvular", "trill", true, "an r rolled at the back of the throat", "r"},
        {"ⱱ", "labiodental flap", K::Consonant, "labiodental", "tap", true, "a quick flick of the lower lip against the teeth", "v"},
        {"ɾ", "alveolar tap", K::Consonant, "alveolar", "tap", true, "the tt in American better, a tapped r", "r"},
        {"ɽ", "retroflex flap", K::Consonant, "retroflex", "tap", true, "a tapped r with the tongue curled back", "r"},
        // Fricatives
        {"ɸ", "voiceless bilabial fricative", K::Consonant, "bilabial", "fricative", false, "blowing out a candle", "f"},
        {"β", "voiced bilabial fricative", K::Consonant, "bilabial", "fricative", true, "a soft b with the lips not quite closed, as in Spanish haba", "v"},
        {"f", "voiceless labiodental fricative", K::Consonant, "labiodental", "fricative", false, "the f in fan", "f"},
        {"v", "voiced labiodental fricative", K::Consonant, "labiodental", "fricative", true, "the v in van", "v"},
        {"θ", "voiceless dental fricative", K::Consonant, "dental", "fricative", false, "the th in thin", "th"},
        {"ð", "voiced dental fricative", K::Consonant, "dental", "fricative", true, "the th in this", "dh"},
        {"s", "voiceless alveolar fricative", K::Consonant, "alveolar", "fricative", false, "the s in sun", "s"},
        {"z", "voiced alveolar fricative", K::Consonant, "alveolar", "fricative", true, "the z in zoo", "z"},
        {"ʃ", "voiceless postalveolar fricative", K::Consonant, "postalveolar", "fricative", false, "the sh in ship", "sh"},
        {"ʒ", "voiced postalveolar fricative", K::Consonant, "postalveolar", "fricative", true, "the s in measure", "zh"},
        {"ʂ", "voiceless retroflex fricative", K::Consonant, "retroflex", "fricative", false, "an sh with the tongue curled back", "sh"},
        {"ʐ", "voiced retroflex fricative", K::Consonant, "retroflex", "fricative", true, "a zh with the tongue curled back", "zh"},
        {"ç", "voiceless palatal fricative", K::Consonant, "palatal", "fricative", false, "the h in huge", "hy"},
        {"ʝ", "voiced palatal fricative", K::Consonant, "palatal", "fricative", true, "a buzzing y", "y"},
        {"x", "voiceless velar fricative", K::Consonant, "velar", "fricative", false, "the ch in Scottish loch", "kh"},
        {"ɣ", "voiced velar fricative", K::Consonant, "velar", "fricative", true, "a soft gargled g, as in Spanish lago", "gh"},
        {"χ", "voiceless uvular fricative", K::Consonant, "uvular", "fricative", false, "a rough ch from the back of the throat, as in Dutch g", "kh"},
        {"ʁ", "voiced uvular fricative", K::Consonant, "uvular", "fricative", true, "the French r", "r"},
        {"ħ", "voiceless pharyngeal fricative", K::Consonant, "pharyngeal", "fricative", false, "a breathy h squeezed in the throat, as in Arabic ḥ", "h"},
        {"ʕ", "voiced pharyngeal fricative", K::Consonant, "pharyngeal", "fricative", true, "a voiced squeeze in the throat, as in Arabic ʿayn", "'"},
        {"h", "voiceless glottal fricative", K::Consonant, "glottal", "fricative", false, "the h in hat", "h"},
        {"ɦ", "voiced glottal fricative", K::Consonant, "glottal", "fricative", true, "the h in ahead, said with voice", "h"},
        {"ɬ", "voiceless alveolar lateral fricative", K::Consonant, "alveolar", "lateral fricative", false, "the ll in Welsh llan", "hl"},
        {"ɮ", "voiced alveolar lateral fricative", K::Consonant, "alveolar", "lateral fricative", true, "a buzzing l", "zl"},
        // Approximants
        {"ʋ", "labiodental approximant", K::Consonant, "labiodental", "approximant", true, "a v so soft it's almost a w, as in Dutch w", "v"},
        {"ɹ", "alveolar approximant", K::Consonant, "alveolar", "approximant", true, "the r in red", "r"},
        {"ɻ", "retroflex approximant", K::Consonant, "retroflex", "approximant", true, "an r with the tongue curled back", "r"},
        {"j", "palatal approximant", K::Consonant, "palatal", "approximant", true, "the y in yes", "y"},
        {"ɰ", "velar approximant", K::Consonant, "velar", "approximant", true, "a w with spread lips", "w"},
        {"w", "labial-velar approximant", K::Consonant, "velar", "approximant", true, "the w in we", "w"},
        {"l", "alveolar lateral approximant", K::Consonant, "alveolar", "lateral approximant", true, "the l in let", "l"},
        {"ɭ", "retroflex lateral approximant", K::Consonant, "retroflex", "lateral approximant", true, "an l with the tongue curled back", "l"},
        {"ʎ", "palatal lateral approximant", K::Consonant, "palatal", "lateral approximant", true, "the gl in Italian figlio", "ly"},
        {"ʟ", "velar lateral approximant", K::Consonant, "velar", "lateral approximant", true, "an l made at the back of the mouth", "l"},
        // Affricates
        {"ts", "voiceless alveolar affricate", K::Consonant, "alveolar", "affricate", false, "the ts in cats", "ts"},
        {"dz", "voiced alveolar affricate", K::Consonant, "alveolar", "affricate", true, "the ds in kids", "dz"},
        {"tʃ", "voiceless postalveolar affricate", K::Consonant, "postalveolar", "affricate", false, "the ch in church", "ch"},
        {"dʒ", "voiced postalveolar affricate", K::Consonant, "postalveolar", "affricate", true, "the j in judge", "j"},
        {"pf", "voiceless labiodental affricate", K::Consonant, "labiodental", "affricate", false, "the pf in German Pferd", "pf"},
        // Vowels (rounded: `voiced` true)
        {"i", "close front unrounded vowel", K::Vowel, "front", "close", false, "the ee in see", "ee"},
        {"y", "close front rounded vowel", K::Vowel, "front", "close", true, "ee said with rounded lips, as in French lune", "ew"},
        {"ɨ", "close central unrounded vowel", K::Vowel, "central", "close", false, "between ee and oo, as in Russian ы", "ih"},
        {"ʉ", "close central rounded vowel", K::Vowel, "central", "close", true, "the oo in some British goose", "ew"},
        {"ɯ", "close back unrounded vowel", K::Vowel, "back", "close", false, "oo said with spread lips, as in Japanese u", "oo"},
        {"u", "close back rounded vowel", K::Vowel, "back", "close", true, "the oo in food", "oo"},
        {"ɪ", "near-close front unrounded vowel", K::Vowel, "front", "near-close", false, "the i in sit", "i"},
        {"ʏ", "near-close front rounded vowel", K::Vowel, "front", "near-close", true, "the ü in German hübsch", "ew"},
        {"ʊ", "near-close back rounded vowel", K::Vowel, "back", "near-close", true, "the oo in book", "uu"},
        {"e", "close-mid front unrounded vowel", K::Vowel, "front", "close-mid", false, "a pure ay, as in French été", "ay"},
        {"ø", "close-mid front rounded vowel", K::Vowel, "front", "close-mid", true, "the eu in French peu", "ur"},
        {"ɘ", "close-mid central unrounded vowel", K::Vowel, "central", "close-mid", false, "a tense uh", "uh"},
        {"ɵ", "close-mid central rounded vowel", K::Vowel, "central", "close-mid", true, "a rounded uh, as in Swedish dum", "ur"},
        {"ɤ", "close-mid back unrounded vowel", K::Vowel, "back", "close-mid", false, "oh said with spread lips", "uh"},
        {"o", "close-mid back rounded vowel", K::Vowel, "back", "close-mid", true, "a pure oh, as in French eau", "oh"},
        {"ə", "mid central vowel (schwa)", K::Vowel, "central", "mid", false, "the a in about", "uh"},
        {"ɛ", "open-mid front unrounded vowel", K::Vowel, "front", "open-mid", false, "the e in bed", "e"},
        {"œ", "open-mid front rounded vowel", K::Vowel, "front", "open-mid", true, "the eu in French peur", "ur"},
        {"ɜ", "open-mid central unrounded vowel", K::Vowel, "central", "open-mid", false, "the ir in British bird", "ur"},
        {"ɞ", "open-mid central rounded vowel", K::Vowel, "central", "open-mid", true, "a rounded ur", "ur"},
        {"ʌ", "open-mid back unrounded vowel", K::Vowel, "back", "open-mid", false, "the u in cup", "u"},
        {"ɔ", "open-mid back rounded vowel", K::Vowel, "back", "open-mid", true, "the aw in British law", "aw"},
        {"æ", "near-open front unrounded vowel", K::Vowel, "front", "near-open", false, "the a in cat", "a"},
        {"ɐ", "near-open central vowel", K::Vowel, "central", "near-open", false, "the u in British cut, said quickly", "uh"},
        {"a", "open front unrounded vowel", K::Vowel, "front", "open", false, "the a in Spanish casa", "ah"},
        {"ɶ", "open front rounded vowel", K::Vowel, "front", "open", true, "a said with rounded lips", "ah"},
        {"ɑ", "open back unrounded vowel", K::Vowel, "back", "open", false, "the a in father", "ah"},
        {"ɒ", "open back rounded vowel", K::Vowel, "back", "open", true, "the o in British lot", "o"},
    };
    return s;
}

const Sound* find(const std::string& ipa) {
    for (const Sound& s : chart()) if (ipa == s.ipa) return &s;
    return nullptr;
}

const std::vector<std::string>& places() {
    static const std::vector<std::string> v{"bilabial", "labiodental", "dental", "alveolar", "postalveolar", "retroflex", "palatal", "velar", "uvular", "pharyngeal", "glottal"};
    return v;
}
const std::vector<std::string>& manners() {
    static const std::vector<std::string> v{"plosive", "nasal", "trill", "tap", "fricative", "lateral fricative", "approximant", "lateral approximant", "affricate"};
    return v;
}
const std::vector<std::string>& vowelHeights() {
    static const std::vector<std::string> v{"close", "near-close", "close-mid", "mid", "open-mid", "near-open", "open"};
    return v;
}
const std::vector<std::string>& vowelBacks() {
    static const std::vector<std::string> v{"front", "central", "back"};
    return v;
}

// ------------------------------------------------------------------ sounds and syllables

namespace {
// One code point's bytes at `i`.
std::size_t cpLen(const std::string& s, std::size_t i) {
    const unsigned char b = (unsigned char)s[i];
    std::size_t n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 1;
    return std::min(n, s.size() - i);
}
std::uint32_t cpAt(const std::string& s, std::size_t i) {
    const std::size_t n = cpLen(s, i);
    const unsigned char b = (unsigned char)s[i];
    if (n == 1) return b;
    if (n == 2) return ((b & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu);
    if (n == 3) return ((b & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3Fu);
    return ((b & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) | ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3Fu);
}
bool isStressMark(std::uint32_t c) { return c == 0x02C8 || c == 0x02CC || c == '\''; }
bool isBreak(std::uint32_t c) { return c == '.' || c == ' ' || c == '-' || c == '/' || c == '[' || c == ']'; }
// Marks that belong to the sound before: combining accents, modifier letters (ʰ ʷ ʲ ː ...), tie bars.
bool attaches(std::uint32_t c) {
    if (c >= 0x0300 && c <= 0x036F) return true;
    if (c >= 0x02B0 && c <= 0x02FF && !isStressMark(c)) return true;
    if (c == 0x1D5D || c == 0x1D50 || c == 0x207F) return true;   // ᵝ ᵐ ⁿ
    return false;
}
bool isTie(std::uint32_t c) { return c == 0x0361 || c == 0x035C; }

std::vector<std::string> knownSounds(const Language& lang) {
    std::vector<std::string> v;
    for (auto& p : lang.consonants) v.push_back(p.ipa);
    for (auto& p : lang.vowels) v.push_back(p.ipa);
    for (auto& s : chart()) v.push_back(s.ipa);
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

// Tokens of a pronunciation: sounds, with "ˈ" before a stressed syllable and "." at a syllable break kept as markers.
std::vector<std::string> tokens(const Language& lang, const std::string& ipa) {
    std::vector<std::string> out;
    const std::vector<std::string> known = knownSounds(lang);
    std::size_t i = 0;
    while (i < ipa.size()) {
        const std::uint32_t c = cpAt(ipa, i);
        if (isStressMark(c)) { out.push_back(c == 0x02CC ? "ˌ" : "ˈ"); i += cpLen(ipa, i); continue; }
        if (isBreak(c) || c == '\t') { if (c == '.' || c == '-') out.push_back("."); i += cpLen(ipa, i); continue; }
        if (attaches(c) && !out.empty() && out.back() != "." && out.back() != "ˈ" && out.back() != "ˌ") {
            const std::size_t n = cpLen(ipa, i);
            out.back() += ipa.substr(i, n);
            i += n;
            if (isTie(c) && i < ipa.size()) { const std::size_t m = cpLen(ipa, i); out.back() += ipa.substr(i, m); i += m; }
            continue;
        }
        std::string best;
        for (const std::string& k : known)
            if (!k.empty() && ipa.compare(i, k.size(), k) == 0) { best = k; break; }
        if (best.empty()) best = ipa.substr(i, cpLen(ipa, i));
        // A known sound a longer run would split wrongly is still taken whole (known is longest first).
        out.push_back(best);
        i += best.size();
    }
    return out;
}

std::string lowerAscii(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
// The base of a sound (without its marks), for the chart.
std::string base(const std::string& snd) {
    if (snd.empty()) return snd;
    std::size_t n = 0;
    while (n < snd.size()) {
        const std::uint32_t c = cpAt(snd, n);
        if (n > 0 && attaches(c)) break;
        n += cpLen(snd, n);
        if (n > 0 && n < snd.size() && !attaches(cpAt(snd, n)) && find(snd.substr(0, n))) {
            // stop at the longest chart sound (ts, tʃ...)
            std::size_t m = n;
            while (m < snd.size() && !attaches(cpAt(snd, m))) {
                const std::size_t k = m + cpLen(snd, m);
                if (find(snd.substr(0, k))) m = k;
                else break;
            }
            return snd.substr(0, m);
        }
    }
    return snd.substr(0, n);
}
}  // namespace

std::vector<std::string> segment(const Language& lang, const std::string& ipa) {
    std::vector<std::string> out;
    for (auto& t : tokens(lang, ipa)) if (t != "." && t != "ˈ" && t != "ˌ") out.push_back(t);
    return out;
}

bool isVowel(const Language& lang, const std::string& snd) {
    for (auto& p : lang.vowels) if (p.ipa == snd) return true;
    for (auto& p : lang.consonants) if (p.ipa == snd) return false;
    if (const Sound* s = find(snd)) return s->kind == Kind::Vowel;
    if (const Sound* s = find(base(snd))) return s->kind == Kind::Vowel;
    return false;
}

std::vector<std::string> classSounds(const Language& lang, char letter) {
    std::vector<std::string> v;
    if (auto it = lang.classes.find(std::string(1, letter)); it != lang.classes.end()) {
        for (auto& s : tokens(lang, it->second)) if (s != "." && s != "ˈ" && s != "ˌ") v.push_back(s);
        return v;
    }
    if (letter == 'C') for (auto& p : lang.consonants) v.push_back(p.ipa);
    if (letter == 'V') for (auto& p : lang.vowels) v.push_back(p.ipa);
    return v;
}

std::vector<std::string> expandShapes(const std::vector<std::string>& shapes) {
    std::set<std::string> out;
    for (const std::string& raw : shapes) {
        std::string s;
        for (char c : raw) if (!std::isspace((unsigned char)c)) s += c;
        // Optional parts: every combination of in or out.
        std::vector<std::string> results{""};
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '(') {
                const std::size_t close = s.find(')', i);
                if (close == std::string::npos) break;
                const std::string opt = s.substr(i + 1, close - i - 1);
                std::vector<std::string> more;
                for (auto& r : results) { more.push_back(r); more.push_back(r + opt); }
                results = more;
                i = close;
            } else if (std::isupper((unsigned char)s[i])) {
                for (auto& r : results) r += s[i];
            }
        }
        for (auto& r : results) if (!r.empty()) out.insert(r);
    }
    return {out.begin(), out.end()};
}

namespace {
bool inClass(const Language& lang, char letter, const std::string& snd) {
    if (letter == 'C' && !lang.classes.count("C")) return !isVowel(lang, snd);
    if (letter == 'V' && !lang.classes.count("V")) return isVowel(lang, snd);
    const auto v = classSounds(lang, letter);
    return std::find(v.begin(), v.end(), snd) != v.end();
}
// The language's syllables over `snds`, by its shapes: the split with the fewest syllables (each one shape). Empty when
// none fits.
std::vector<std::vector<std::string>> byShapes(const Language& lang, const std::vector<std::string>& snds) {
    const auto shapes = expandShapes(lang.shapes);
    const std::size_t n = snds.size();
    std::vector<int> best(n + 1, 1 << 20), from(n + 1, -1);
    best[0] = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (best[i] >= (1 << 20)) continue;
        for (const std::string& sh : shapes) {
            if (i + sh.size() > n) continue;
            bool ok = true;
            for (std::size_t k = 0; k < sh.size() && ok; ++k) ok = inClass(lang, sh[k], snds[i + k]);
            if (ok && best[i] + 1 < best[i + sh.size()]) { best[i + sh.size()] = best[i] + 1; from[i + sh.size()] = (int)i; }
        }
    }
    if (n == 0 || best[n] >= (1 << 20)) return {};
    std::vector<std::vector<std::string>> out;
    for (std::size_t at = n; at > 0; at = (std::size_t)from[at]) out.insert(out.begin(), std::vector<std::string>(snds.begin() + from[at], snds.begin() + at));
    return out;
}
// Round each run of vowels: one consonant between two vowels starts the next syllable; of more, the first ends this one.
std::vector<std::vector<std::string>> byVowels(const Language& lang, const std::vector<std::string>& snds) {
    std::vector<std::vector<std::string>> out;
    std::vector<std::size_t> nuclei;
    for (std::size_t i = 0; i < snds.size(); ++i)
        if (isVowel(lang, snds[i]) && (i == 0 || !isVowel(lang, snds[i - 1]))) nuclei.push_back(i);
    if (nuclei.size() <= 1) { if (!snds.empty()) out.push_back(snds); return out; }
    std::size_t start = 0;
    for (std::size_t k = 0; k + 1 < nuclei.size(); ++k) {
        std::size_t endV = nuclei[k];
        while (endV + 1 < snds.size() && isVowel(lang, snds[endV + 1])) ++endV;
        const std::size_t next = nuclei[k + 1];
        const std::size_t cons = next - endV - 1;
        const std::size_t cut = cons <= 1 ? endV + 1 : endV + 2;
        out.emplace_back(snds.begin() + start, snds.begin() + cut);
        start = cut;
    }
    out.emplace_back(snds.begin() + start, snds.end());
    return out;
}
}  // namespace

std::vector<Syllable> syllables(const Language& lang, const std::string& ipa) {
    std::vector<Syllable> out;
    // Marked breaks and stresses split the word first; each piece is split further.
    std::vector<std::string> piece;
    bool stressNext = false, pieceStressed = false;
    auto flush = [&] {
        if (piece.empty()) return;
        auto parts = lang.shapes.empty() ? byVowels(lang, piece) : byShapes(lang, piece);
        if (parts.empty()) parts = byVowels(lang, piece);
        for (std::size_t i = 0; i < parts.size(); ++i) out.push_back({parts[i], i == 0 && pieceStressed});
        piece.clear();
        pieceStressed = false;
    };
    for (const std::string& t : tokens(lang, ipa)) {
        if (t == "." || t == "ˈ" || t == "ˌ") {
            flush();
            if (t == "ˈ") stressNext = true;
            continue;
        }
        if (piece.empty()) { pieceStressed = stressNext; stressNext = false; }
        piece.push_back(t);
    }
    flush();
    bool any = false;
    for (auto& s : out) any = any || s.stressed;
    if (!any && out.size() > 1) {
        std::size_t at = out.size();
        if (lang.stress == "first") at = 0;
        else if (lang.stress == "second") at = 1;
        else if (lang.stress == "penult") at = out.size() - 2;
        else if (lang.stress == "antepenult") at = out.size() >= 3 ? out.size() - 3 : 0;
        else if (lang.stress == "last") at = out.size() - 1;
        else if (lang.stress == "weight")   // the second to last when it's heavy, else the third to last (as in Latin)
            at = heavy(lang, out[out.size() - 2]) || out.size() < 3 ? out.size() - 2 : out.size() - 3;
        if (at < out.size()) out[at].stressed = true;
    }
    return out;
}

bool heavy(const Language& lang, const Syllable& s) {
    if (s.sounds.empty()) return false;
    if (!isVowel(lang, s.sounds.back())) return true;   // closed
    int vowels = 0;
    for (auto& x : s.sounds) {
        if (isVowel(lang, x)) ++vowels;
        if (x.find("ː") != std::string::npos) return true;   // long
    }
    return vowels >= 2;
}

int bannedAt(const Language& lang, const std::vector<std::string>& snds, std::string* which) {
    for (const std::string& b : lang.banned) {
        std::vector<std::string> seq;
        for (auto& t : tokens(lang, b)) if (t != "." && t != "ˈ" && t != "ˌ") seq.push_back(t);
        if (seq.empty() || seq.size() > snds.size()) continue;
        for (std::size_t i = 0; i + seq.size() <= snds.size(); ++i) {
            bool ok = true;
            for (std::size_t k = 0; k < seq.size() && ok; ++k) {
                const std::string& want = seq[k];
                ok = want.size() == 1 && std::isupper((unsigned char)want[0]) ? inClass(lang, want[0], snds[i + k]) : want == snds[i + k];
            }
            if (ok) {
                if (which) *which = b;
                return (int)i;
            }
        }
    }
    return -1;
}

std::vector<std::size_t> brokenWords(const Language& lang) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < lang.words.size(); ++i)
        if (!lang.words[i].pronunciation.empty() && !check(lang, lang.words[i].pronunciation).empty()) out.push_back(i);
    return out;
}

std::vector<Problem> check(const Language& lang, const std::string& ipa) {
    std::vector<Problem> out;
    const auto snds = segment(lang, ipa);
    if (snds.empty()) return out;
    {
        std::string which;
        if (bannedAt(lang, snds, &which) >= 0) out.push_back({"It has " + which + ", which the language doesn't allow."});
    }
    if (!lang.consonants.empty() || !lang.vowels.empty()) {
        std::set<std::string> have, said;
        for (auto& p : lang.consonants) have.insert(p.ipa);
        for (auto& p : lang.vowels) have.insert(p.ipa);
        for (auto& s : snds)
            if (!have.count(s) && said.insert(s).second) out.push_back({"[" + s + "] isn't one of the language's sounds."});
    }
    if (!lang.shapes.empty()) {
        // Each marked piece must split into the shapes.
        std::vector<std::string> piece;
        auto test = [&] {
            if (piece.empty()) return;
            if (byShapes(lang, piece).empty()) {
                std::string w;
                for (auto& s : piece) w += s;
                out.push_back({"No syllable shape fits [" + w + "] (the shapes are " + [&] {
                                   std::string list;
                                   for (std::size_t i = 0; i < lang.shapes.size(); ++i) list += (i ? ", " : "") + lang.shapes[i];
                                   return list;
                               }() + ")."});
            }
            piece.clear();
        };
        for (const std::string& t : tokens(lang, ipa)) {
            if (t == "." || t == "ˈ" || t == "ˌ") { test(); continue; }
            piece.push_back(t);
        }
        test();
    }
    return out;
}

// ------------------------------------------------------------------ writing and saying

namespace {
const conlang::Phoneme* phonemeOf(const Language& lang, const std::string& snd) {
    for (auto& p : lang.consonants) if (p.ipa == snd) return &p;
    for (auto& p : lang.vowels) if (p.ipa == snd) return &p;
    return nullptr;
}
}  // namespace

std::string spell(const Language& lang, const std::string& ipa, std::size_t system) {
    std::string out;
    for (const std::string& t : tokens(lang, ipa)) {
        if (t == "." || t == "ˈ" || t == "ˌ") continue;
        const conlang::Phoneme* p = phonemeOf(lang, t);
        if (p && system < p->spellings.size() && !p->spellings[system].empty()) out += p->spellings[system];
        else if (p && system > 0 && !p->spellings.empty() && !p->spellings[0].empty()) out += p->spellings[0];
        else out += t;
    }
    return out;
}

std::string guideSpelling(const Language& lang, const std::string& snd, int style) {
    if (style < 0) style = lang.guide;
    if (const conlang::Phoneme* p = phonemeOf(lang, snd); p && style >= 0 && (std::size_t)style < p->guides.size() && !p->guides[(std::size_t)style].empty())
        return p->guides[(std::size_t)style];
    const Sound* c = find(snd);
    if (!c) c = find(base(snd));
    return c ? c->respell : snd;
}

std::string respell(const Language& lang, const std::string& ipa, int style) {
    const auto syl = syllables(lang, ipa);
    std::string out;
    for (std::size_t i = 0; i < syl.size(); ++i) {
        std::string part;
        // A long sound (ː) is shown once: "ah", not "ahah".
        for (const std::string& s : syl[i].sounds) part += guideSpelling(lang, s, style);
        if (syl[i].stressed && syl.size() > 1) {
            std::string up;
            for (char ch : part) up += (char)std::toupper((unsigned char)ch);
            part = up;
        }
        out += (i ? "-" : "") + part;
    }
    return out;
}

Unspelled unspell(const Language& lang, const std::string& wordIn, std::size_t system) {
    Unspelled u;
    // Every sound's letters in this system, longest first, so "sh" is read before "s".
    std::vector<std::pair<std::string, std::string>> letters;   // (letters, sound)
    for (const auto* list : {&lang.consonants, &lang.vowels})
        for (const auto& p : *list) {
            std::string sp = system < p.spellings.size() && !p.spellings[system].empty() ? p.spellings[system]
                             : !p.spellings.empty() && !p.spellings[0].empty()        ? p.spellings[0]
                                                                                      : p.ipa;
            letters.push_back({lowerAscii(sp), p.ipa});
        }
    std::stable_sort(letters.begin(), letters.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    const std::string word = lowerAscii(wordIn);
    std::size_t i = 0;
    while (i < word.size()) {
        if (word[i] == ' ' || word[i] == '-' || word[i] == '\'') { ++i; continue; }
        bool found = false;
        for (const auto& [l, snd] : letters)
            if (!l.empty() && word.compare(i, l.size(), l) == 0) { u.ipa += snd; i += l.size(); found = true; break; }
        if (found) continue;
        const std::size_t n = cpLen(word, i);
        if (u.unread.find(word.substr(i, n)) == std::string::npos) u.unread += (u.unread.empty() ? "" : " ") + word.substr(i, n);
        i += n;
    }
    return u;
}

std::vector<SuggestedSound> suggestSounds(const Language& lang) {
    // Common letters and pairs of letters in invented languages, read as their usual sounds. Pairs first.
    static const std::vector<std::pair<std::string, std::string>> table = {
        {"ch", "tʃ"}, {"sh", "ʃ"}, {"zh", "ʒ"}, {"th", "θ"}, {"dh", "ð"}, {"ng", "ŋ"}, {"kh", "x"}, {"gh", "ɣ"}, {"ph", "f"},
        {"ts", "ts"}, {"dz", "dz"}, {"ny", "ɲ"}, {"aa", "aː"}, {"ee", "eː"}, {"ii", "iː"}, {"oo", "oː"}, {"uu", "uː"},
        {"á", "aː"}, {"à", "aː"}, {"â", "aː"}, {"ā", "aː"}, {"é", "eː"}, {"è", "ɛ"}, {"ê", "eː"}, {"ē", "eː"}, {"í", "iː"},
        {"î", "iː"}, {"ī", "iː"}, {"ó", "oː"}, {"ô", "oː"}, {"ō", "oː"}, {"ú", "uː"}, {"û", "uː"}, {"ū", "uː"}, {"ä", "æ"},
        {"ö", "ø"}, {"ü", "y"}, {"æ", "æ"}, {"ø", "ø"}, {"ð", "ð"}, {"þ", "θ"}, {"ñ", "ɲ"},
        {"a", "a"}, {"b", "b"}, {"c", "k"}, {"d", "d"}, {"e", "e"}, {"f", "f"}, {"g", "ɡ"}, {"h", "h"}, {"i", "i"}, {"j", "j"},
        {"k", "k"}, {"l", "l"}, {"m", "m"}, {"n", "n"}, {"o", "o"}, {"p", "p"}, {"q", "q"}, {"r", "r"}, {"s", "s"}, {"t", "t"},
        {"u", "u"}, {"v", "v"}, {"w", "w"}, {"x", "x"}, {"y", "j"}, {"z", "z"},
    };
    std::map<std::string, SuggestedSound> found;   // by letters
    for (const auto& w : lang.words) {
        const std::string word = lowerAscii(w.word);
        std::set<std::string> inWord;
        std::size_t i = 0;
        while (i < word.size()) {
            bool hit = false;
            for (const auto& [l, snd] : table)
                if (word.compare(i, l.size(), l) == 0) {
                    auto& s = found[l];
                    s.spelling = l;
                    s.ipa = snd;
                    if (inWord.insert(l).second) ++s.count;
                    i += l.size();
                    hit = true;
                    break;
                }
            if (!hit) i += cpLen(word, i);
        }
    }
    std::vector<SuggestedSound> out;
    std::set<std::string> have;
    for (auto& p : lang.consonants) have.insert(p.ipa);
    for (auto& p : lang.vowels) have.insert(p.ipa);
    for (auto& [l, s] : found) {
        if (have.count(s.ipa)) continue;
        SuggestedSound x = s;
        x.vowel = isVowel(lang, x.ipa);
        out.push_back(x);
    }
    std::stable_sort(out.begin(), out.end(), [](const SuggestedSound& a, const SuggestedSound& b) { return a.count > b.count; });
    return out;
}

// ------------------------------------------------------------------ the generator

std::vector<std::pair<std::string, int>> weightedShapes(const std::vector<std::string>& raw) {
    std::map<std::string, int> w;
    for (const std::string& r : raw) {
        int weight = 1;
        std::string body = r;
        if (const std::size_t star = r.find('*'); star != std::string::npos) {
            body = r.substr(0, star);
            int n = 0;
            for (std::size_t i = star + 1; i < r.size() && std::isdigit((unsigned char)r[i]); ++i) n = n * 10 + (r[i] - '0');
            weight = std::clamp(n, 1, 99);
        }
        for (auto& e : expandShapes({body})) w[e] += weight;
    }
    return {w.begin(), w.end()};
}

namespace {
// Edit distance between two runs of sounds, stopping early past `most`.
int soundDistance(const std::vector<std::string>& a, const std::vector<std::string>& b, int most) {
    if ((int)a.size() - (int)b.size() > most || (int)b.size() - (int)a.size() > most) return most + 1;
    std::vector<int> prev(b.size() + 1), cur(b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) prev[j] = (int)j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        cur[0] = (int)i;
        int best = cur[0];
        for (std::size_t j = 1; j <= b.size(); ++j) {
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
            best = std::min(best, cur[j]);
        }
        if (best > most) return most + 1;
        std::swap(prev, cur);
    }
    return prev[b.size()];
}
}  // namespace

std::vector<Generated> generate(const Language& lang, const GenOptions& o) {
    std::vector<Generated> out;
    const auto wshapes = weightedShapes(lang.shapes.empty() ? std::vector<std::string>{"CV", "CVC", "V"} : lang.shapes);
    std::vector<std::string> shapes;
    std::vector<double> shapeW;
    for (auto& [s, w] : wshapes) { shapes.push_back(s); shapeW.push_back(w); }
    if (shapes.empty()) return out;
    std::mt19937 rng(o.seed);
    std::map<char, std::vector<std::string>> cls;
    for (auto& sh : shapes)
        for (char c : sh)
            if (!cls.count(c)) cls[c] = classSounds(lang, c);
    for (auto& [c, v] : cls)
        if (v.empty()) return out;   // a shape uses a class with no sounds: nothing can be made
    // A sound's own weight (1..9) when it has one; else earlier sounds of a class a little more often (languages favour
    // some sounds), from 5 for the first down.
    auto weightOf = [&](const std::string& snd) {
        for (const auto* list : {&lang.consonants, &lang.vowels})
            for (auto& p : *list) if (p.ipa == snd) return p.weight;
        return 0;
    };
    auto pick = [&](const std::vector<std::string>& v) {
        std::vector<double> w(v.size());
        for (std::size_t i = 0; i < v.size(); ++i) {
            const int own = weightOf(v[i]);
            w[i] = own > 0 ? own : 5.0 / std::sqrt((double)i + 1.0);
        }
        std::discrete_distribution<std::size_t> d(w.begin(), w.end());
        return v[d(rng)];
    };
    std::set<std::string> existing, made;
    std::vector<std::vector<std::string>> existingSounds;   // for "nor one sound away"
    if (o.avoidExisting || o.avoidSimilar)
        for (auto& w : lang.words) {
            existing.insert(lowerAscii(w.word));
            if (!w.pronunciation.empty()) {
                std::string flat;
                auto snds = segment(lang, w.pronunciation);
                for (auto& s : snds) flat += s;
                existing.insert(flat);
                if (o.avoidSimilar && existingSounds.size() < 20000) existingSounds.push_back(std::move(snds));
            }
        }
    auto matchesEdge = [&](const std::string& want, const std::string& snd) {
        if (want.empty()) return true;
        if (want == "vowel") return isVowel(lang, snd);
        if (want == "consonant") return !isVowel(lang, snd);
        return snd == want;
    };
    const int lo = std::max(1, o.minSyllables), hi = std::max(lo, o.maxSyllables);
    std::uniform_int_distribution<int> nSyl(lo, hi);
    std::discrete_distribution<std::size_t> nShape(shapeW.begin(), shapeW.end());
    for (int tries = 0; tries < o.count * 400 && (int)out.size() < o.count; ++tries) {
        const int n = nSyl(rng);
        std::vector<std::string> snds;
        std::string ipa;
        for (int k = 0; k < n; ++k) {
            const std::string& sh = shapes[nShape(rng)];
            std::string syl;
            for (char c : sh) { const std::string s = pick(cls[c]); snds.push_back(s); syl += s; }
            ipa += (k ? "." : "") + syl;
        }
        if (snds.empty() || !matchesEdge(o.startsWith, snds.front()) || !matchesEdge(o.endsWith, snds.back())) continue;
        if (!o.contains.empty() && std::find(snds.begin(), snds.end(), o.contains) == snds.end()) continue;
        std::string flat;
        for (auto& s : snds) flat += s;
        // Two of the same vowel or consonant meeting at a syllable edge reads oddly: try again.
        bool doubled = false;
        for (std::size_t i = 1; i < snds.size(); ++i) if (snds[i] == snds[i - 1]) doubled = true;
        if (doubled) continue;
        if (bannedAt(lang, snds) >= 0) continue;
        if (made.count(flat) || existing.count(flat)) continue;
        if (o.avoidSimilar) {
            bool near = false;
            for (const auto& e : existingSounds) if (soundDistance(snds, e, 1) <= 1) { near = true; break; }
            if (near) continue;
        }
        // Stress by the language's rule, marked in the pronunciation.
        Language tmp = lang;
        const auto syl = syllables(tmp, ipa);
        std::string marked;
        for (std::size_t i = 0; i < syl.size(); ++i) {
            if (syl[i].stressed && syl.size() > 1) marked += "ˈ";
            else if (i) marked += ".";
            for (auto& s : syl[i].sounds) marked += s;
        }
        const std::string spelling = spell(lang, marked);
        if (o.avoidExisting && existing.count(lowerAscii(spelling))) continue;
        made.insert(flat);
        out.push_back({marked, spelling, respell(lang, marked)});
    }
    return out;
}

// ------------------------------------------------------------------ inflection

namespace {
bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }
// Does the written word end in a vowel? By the language's vowels' spellings (longest first), else plain a e i o u y.
bool endsInVowel(const Language& lang, const std::string& word) {
    std::vector<std::string> v;
    for (auto& p : lang.vowels) {
        if (!p.spellings.empty() && !p.spellings[0].empty()) v.push_back(p.spellings[0]);
        v.push_back(p.ipa);
    }
    if (v.empty()) v = {"a", "e", "i", "o", "u", "y"};
    const std::string w = lowerAscii(word);
    for (auto& x : v) if (!x.empty() && endsWith(w, lowerAscii(x))) return true;
    return false;
}
// The written vowels: the language's vowels' spellings (longest first), else a e i o u y.
std::vector<std::string> writtenVowels(const Language& lang) {
    std::vector<std::string> v;
    for (auto& p : lang.vowels) {
        if (!p.spellings.empty() && !p.spellings[0].empty()) v.push_back(lowerAscii(p.spellings[0]));
        v.push_back(lowerAscii(p.ipa));
    }
    if (v.empty()) v = {"a", "e", "i", "o", "u", "y"};
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
    return v;
}
// Where the word's first written vowel starts (or its length).
std::size_t firstVowel(const Language& lang, const std::string& word) {
    const auto v = writtenVowels(lang);
    const std::string w = lowerAscii(word);
    for (std::size_t i = 0; i < w.size(); i += cpLen(w, i))
        for (auto& x : v) if (!x.empty() && w.compare(i, x.size(), x) == 0) return i;
    return word.size();
}
// Vowel harmony: each harmony letter in `text` becomes its vowel for the group of the word's last vowel.
std::string harmonise(const Language& lang, const std::string& word, const std::string& text) {
    if (lang.harmony.empty() || lang.harmonyLetters.empty()) return text;
    // The group of the last vowel in the word that's in a group.
    int group = -1;
    std::size_t bestAt = 0;
    const std::string w = lowerAscii(word);
    for (std::size_t g = 0; g < lang.harmony.size(); ++g) {
        std::size_t i = 0;
        const std::string& list = lang.harmony[g];
        while (i < list.size()) {
            while (i < list.size() && list[i] == ' ') ++i;
            std::size_t j = list.find(' ', i);
            if (j == std::string::npos) j = list.size();
            const std::string v = lowerAscii(list.substr(i, j - i));
            if (!v.empty())
                for (std::size_t at = w.rfind(v); at != std::string::npos;) {
                    if (group < 0 || at + v.size() > bestAt) { group = (int)g; bestAt = at + v.size(); }
                    break;
                }
            i = j;
        }
    }
    if (group < 0) group = 0;
    std::string out;
    for (std::size_t i = 0; i < text.size(); i += cpLen(text, i)) {
        const std::string ch = text.substr(i, cpLen(text, i));
        auto it = lang.harmonyLetters.find(ch);
        if (it == lang.harmonyLetters.end()) { out += ch; continue; }
        std::vector<std::string> opts;
        std::size_t a = 0;
        const std::string& l = it->second;
        while (a < l.size()) {
            while (a < l.size() && l[a] == ' ') ++a;
            std::size_t b = l.find(' ', a);
            if (b == std::string::npos) b = l.size();
            if (b > a) opts.push_back(l.substr(a, b - a));
            a = b;
        }
        out += opts.empty() ? ch : opts[std::min<std::size_t>((std::size_t)group, opts.size() - 1)];
    }
    return out;
}

std::string applyOne(const Language& lang, const std::string& word, std::string pat) {
    pat = trim(pat);
    if (pat.empty() || pat == "~" || pat == "-") return word;
    std::string stem = word;
    pat = harmonise(lang, word, pat);
    // {i>a}: the word's last i becomes a (several may follow each other).
    for (std::size_t open; (open = pat.find('{')) != std::string::npos;) {
        const std::size_t close = pat.find('}', open);
        if (close == std::string::npos) break;
        const std::string body = pat.substr(open + 1, close - open - 1);
        pat.erase(open, close - open + 1);
        const std::size_t gt = body.find('>');
        if (gt == std::string::npos) continue;
        const std::string a = trim(body.substr(0, gt)), b = trim(body.substr(gt + 1));
        if (a.empty()) continue;
        if (const std::size_t at = stem.rfind(a); at != std::string::npos) stem.replace(at, a.size(), b);
    }
    // <um>: put inside, before the first vowel, or after n letters with <um>@n.
    if (const std::size_t open = pat.find('<'); open != std::string::npos) {
        const std::size_t close = pat.find('>', open);
        if (close != std::string::npos) {
            const std::string infix = pat.substr(open + 1, close - open - 1);
            std::size_t end = close + 1, at = firstVowel(lang, stem);
            if (end < pat.size() && pat[end] == '@') {
                std::size_t n = 0, k = end + 1;
                while (k < pat.size() && std::isdigit((unsigned char)pat[k])) n = n * 10 + (std::size_t)(pat[k++] - '0');
                // n letters (whole characters, not bytes)
                at = 0;
                for (std::size_t c = 0; c < n && at < stem.size(); ++c) at += cpLen(stem, at);
                end = k;
            }
            stem.insert(std::min(at, stem.size()), infix);
            pat.erase(open, end - open);
            if (trim(pat).empty()) return stem;
        }
    }
    pat = trim(pat);
    if (pat.empty()) return stem;
    if (pat == "~~") return stem + stem;
    if (pat == "~-~") return stem + "-" + stem;
    if (pat.rfind("@~", 0) == 0) {   // the first syllable doubled: up to and including the first vowel
        const auto v = writtenVowels(lang);
        std::size_t at = firstVowel(lang, stem);
        const std::string w = lowerAscii(stem);
        for (auto& x : v) if (at < w.size() && w.compare(at, x.size(), x) == 0) { at += x.size(); break; }
        return stem.substr(0, std::min(at, stem.size())) + stem + pat.substr(2);
    }
    if (const std::size_t gt = pat.find('>'); gt != std::string::npos) {
        const std::string strip = trim(pat.substr(0, gt));
        pat = trim(pat.substr(gt + 1));
        if (!strip.empty() && endsWith(stem, strip)) stem.erase(stem.size() - strip.size());
    }
    if (const std::size_t t = pat.find('~'); t != std::string::npos) return pat.substr(0, t) + stem + pat.substr(t + 1);
    if (pat.size() > 1 && pat.front() == '-') return stem + pat.substr(1);
    if (pat.size() > 1 && pat.back() == '-') return pat.substr(0, pat.size() - 1) + stem;
    return pat;   // a form of its own
}
}  // namespace

std::string inflect(const Language& lang, const std::string& word, const std::string& pattern) {
    std::string rest = pattern;
    while (true) {
        const std::size_t bar = rest.find('|');
        std::string alt = trim(rest.substr(0, bar));
        const std::size_t colon = alt.find(':');
        if (colon != std::string::npos && colon < alt.find('~')) {
            const std::string cond = trim(alt.substr(0, colon));
            const std::string body = alt.substr(colon + 1);
            bool ok = false;
            if (cond == "V") ok = endsInVowel(lang, word);
            else if (cond == "C") ok = !endsInVowel(lang, word);
            else ok = endsWith(lowerAscii(word), lowerAscii(cond));
            if (ok || bar == std::string::npos) return ok ? applyOne(lang, word, body) : word;
        } else {
            return applyOne(lang, word, alt);   // no condition: this one
        }
        rest = rest.substr(bar + 1);
    }
}

std::vector<std::vector<std::string>> table(const Language& lang, const conlang::Paradigm& p, const conlang::Word& w) {
    std::vector<std::vector<std::string>> t;
    const std::vector<std::string> rows = p.rows.empty() ? std::vector<std::string>{""} : p.rows;
    const std::vector<std::string> cols = p.cols.empty() ? std::vector<std::string>{""} : p.cols;
    for (auto& r : rows) {
        std::vector<std::string> line;
        for (auto& c : cols) {
            const std::string key = r + "|" + c;
            if (auto own = w.forms.find(p.id + "|" + key); own != w.forms.end() && !own->second.empty()) { line.push_back(own->second); continue; }
            const auto cell = p.cells.find(key);
            line.push_back(inflect(lang, w.word, cell == p.cells.end() ? std::string() : cell->second));
        }
        t.push_back(std::move(line));
    }
    return t;
}

// ------------------------------------------------------------------ sound changes

namespace {
bool isNothing(const std::string& s) { return s == "Ø" || s == "∅" || s == "0" || s == "ø̸"; }
bool isClassLetter(const std::string& s) { return s.size() == 1 && std::isupper((unsigned char)s[0]); }
}  // namespace

Rule parseRule(const Language& lang, const std::string& text) {
    Rule r;
    std::string t = text;
    // "→" as ">".
    for (std::size_t at; (at = t.find("→")) != std::string::npos;) t.replace(at, std::string("→").size(), ">");
    // "stressed" / "unstressed" (0.1.1): only in, or only out of, the stressed syllable.
    for (const char* word : {"unstressed", "stressed"}) {
        const std::size_t at = t.find(word);
        if (at == std::string::npos) continue;
        r.stress = std::string(word) == "stressed" ? 1 : -1;
        t.erase(at, std::string(word).size());
        break;
    }
    const std::size_t gt = t.find('>');
    if (gt == std::string::npos) { r.error = "A rule needs > between what changes and what it becomes (p > f)."; return r; }
    const std::size_t slash = t.find('/', gt);
    const std::string from = trim(t.substr(0, gt)), to = trim(t.substr(gt + 1, slash == std::string::npos ? std::string::npos : slash - gt - 1));
    const std::string env = slash == std::string::npos ? "_" : trim(t.substr(slash + 1));
    auto items = [&](const std::string& s) {
        std::vector<std::vector<std::string>> v;
        std::size_t i = 0;
        while (i < s.size()) {
            while (i < s.size() && s[i] == ' ') ++i;
            std::size_t j = s.find(' ', i);
            if (j == std::string::npos) j = s.size();
            const std::string w = s.substr(i, j - i);
            if (!w.empty()) {
                if (isNothing(w)) v.push_back({});
                else if (isClassLetter(w)) v.push_back({w});
                else v.push_back(segment(lang, w));
            }
            i = j;
        }
        return v;
    };
    r.from = items(from);
    r.to = items(to);
    if (r.from.empty() || (r.from.size() == 1 && r.from[0].empty())) { r.error = "Say what changes, before the >."; return r; }
    if (r.to.empty()) r.to.push_back({});   // nothing after > : it disappears
    if (r.to.size() != 1 && r.to.size() != r.from.size()) {
        r.error = "There are " + std::to_string(r.from.size()) + " sounds before the > and " + std::to_string(r.to.size()) + " after: give one, or as many.";
        return r;
    }
    const std::size_t us = env.find('_');
    if (us == std::string::npos) { r.error = "The setting after / needs _ where the sound is (V_V, #_, _#)."; return r; }
    auto envItems = [&](const std::string& s) {
        std::vector<std::string> v;
        std::size_t i = 0;
        while (i < s.size()) {
            if (s[i] == ' ') { ++i; continue; }
            if (s[i] == '#') { v.push_back("#"); ++i; continue; }
            if (std::isupper((unsigned char)s[i])) { v.push_back(std::string(1, s[i])); ++i; continue; }
            std::size_t j = i;
            while (j < s.size() && s[j] != ' ' && s[j] != '#' && !std::isupper((unsigned char)s[j])) ++j;
            for (auto& x : segment(lang, s.substr(i, j - i))) v.push_back(x);
            i = j;
        }
        return v;
    };
    r.before = envItems(env.substr(0, us));
    r.after = envItems(env.substr(us + 1));
    r.valid = true;
    return r;
}

namespace {
bool matchOne(const Language& lang, const std::string& want, const std::string& snd) {
    if (isClassLetter(want)) return inClass(lang, want[0], snd);
    return want == snd;
}
// `stressed` says, for each sound, whether it's in the stressed syllable; it's carried along with the sounds.
std::vector<std::string> applyRule(const Language& lang, const Rule& r, const std::vector<std::string>& in, std::vector<bool>& stressed) {
    std::vector<std::string> out;
    std::vector<bool> outStress;
    const std::size_t n = in.size();
    if (stressed.size() != n) stressed.assign(n, false);
    std::size_t i = 0;
    while (i < n) {
        bool done = false;
        for (std::size_t k = 0; k < r.from.size() && !done; ++k) {
            const auto& f = r.from[k];
            if (f.empty() || i + f.size() > n) continue;
            if (r.stress == 1 && !stressed[i]) continue;
            if (r.stress == -1 && stressed[i]) continue;
            bool ok = true;
            for (std::size_t m = 0; m < f.size() && ok; ++m) ok = matchOne(lang, f[m], in[i + m]);
            if (!ok) continue;
            // The setting before (right to left) and after.
            std::size_t p = i;
            for (auto it = r.before.rbegin(); it != r.before.rend() && ok; ++it) {
                if (*it == "#") { ok = p == 0; continue; }
                if (p == 0) { ok = false; break; }
                ok = matchOne(lang, *it, in[p - 1]);
                --p;
            }
            std::size_t q = i + f.size();
            for (auto it = r.after.begin(); it != r.after.end() && ok; ++it) {
                if (*it == "#") { ok = q == n; continue; }
                if (q >= n) { ok = false; break; }
                ok = matchOne(lang, *it, in[q]);
                ++q;
            }
            if (!ok) continue;
            const auto& to = r.to.size() == 1 ? r.to[0] : r.to[k];
            const bool st = stressed[i];
            bool letters = false;
            for (auto& x : to) letters = letters || isClassLetter(x);
            if (to.size() == 1 && isClassLetter(to[0]) && std::find(f.begin(), f.end(), to[0]) == f.end()) {
                // A class letter alone: the sounds stay as they are.
                for (std::size_t m = 0; m < f.size(); ++m) { out.push_back(in[i + m]); outStress.push_back(stressed[i + m]); }
            } else if (letters) {
                // Class letters stand for the sounds they matched: "VC > CV" swaps them round.
                std::map<std::string, int> seen;
                for (const std::string& x : to) {
                    if (!isClassLetter(x)) { out.push_back(x); outStress.push_back(st); continue; }
                    const int want = seen[x]++;
                    int count = 0;
                    bool placed = false;
                    for (std::size_t m = 0; m < f.size(); ++m)
                        if (f[m] == x && count++ == want) { out.push_back(in[i + m]); outStress.push_back(stressed[i + m]); placed = true; break; }
                    if (!placed) { out.push_back(x); outStress.push_back(st); }
                }
            } else {
                for (auto& x : to) { out.push_back(x); outStress.push_back(st); }
            }
            i += f.size();
            done = true;
        }
        if (!done) { out.push_back(in[i]); outStress.push_back(stressed[i]); ++i; }
    }
    stressed = std::move(outStress);
    return out;
}
std::string joined(const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += x; return s; }
}  // namespace

Changed applyChanges(const Language& classesFrom, const std::vector<std::string>& rules, const std::string& ipa) {
    Changed c;
    std::vector<std::string> snds = segment(classesFrom, ipa);
    // Which sounds are in the stressed syllable (by the older language's rule where none is marked).
    std::vector<bool> stressed;
    const auto syl = syllables(classesFrom, ipa);
    for (const auto& one : syl) for (std::size_t k = 0; k < one.sounds.size(); ++k) stressed.push_back(one.stressed || syl.size() == 1);
    for (const std::string& text : rules) {
        const Rule r = parseRule(classesFrom, text);
        if (!r.valid) continue;
        auto next = applyRule(classesFrom, r, snds, stressed);
        if (next != snds) {
            snds = std::move(next);
            c.steps.push_back({text, joined(snds)});
        }
    }
    c.ipa = joined(snds);
    return c;
}

std::vector<conlang::Word> derive(const Language& parent, const Language& child) {
    // The older language's sounds and the child's own classes stand for C, V and the rest.
    Language classes = parent;
    for (auto& [k, v] : child.classes) classes.classes.emplace(k, v);
    std::vector<conlang::Word> out;
    for (const auto& w : parent.words) {
        if (w.word.empty()) continue;
        const std::string src = w.pronunciation.empty() ? w.word : w.pronunciation;
        const Changed c = applyChanges(classes, child.changes, src);
        conlang::Word d;
        d.pronunciation = c.ipa;
        d.word = spell(child, c.ipa);
        d.meaning = w.meaning;
        d.part = w.part;
        d.from = w.word;
        d.history.push_back(joined(segment(classes, src)));
        for (auto& [rule, form] : c.steps) d.history.push_back(form);
        d.made = madeKey(d);
        out.push_back(std::move(d));
    }
    return out;
}

std::string madeKey(const conlang::Word& w) {
    std::string k = w.word + "|" + w.pronunciation + "|" + w.meaning + "|" + w.part + "|" + w.notes + "|";
    for (auto& [cell, form] : w.forms) k += cell + "=" + form + ";";
    return k;
}

bool editedSinceMade(const conlang::Word& w) { return !w.made.empty() && madeKey(w) != w.made; }

DerivePlan planDerive(const Language& parent, const Language& child) {
    DerivePlan plan;
    std::vector<conlang::Word> fresh = derive(parent, child);
    std::vector<bool> used(fresh.size(), false);
    auto findFresh = [&](const conlang::Word& w) -> int {
        for (std::size_t i = 0; i < fresh.size(); ++i) if (!used[i] && fresh[i].from == w.from && fresh[i].meaning == w.meaning) return (int)i;
        for (std::size_t i = 0; i < fresh.size(); ++i) if (!used[i] && fresh[i].from == w.from) return (int)i;
        return -1;
    };
    for (const conlang::Word& w : child.words) {
        if (w.from.empty()) { plan.words.push_back(w); continue; }   // the writer's own word
        const int f = findFresh(w);
        if (f >= 0) used[(std::size_t)f] = true;
        const bool unchangedResult = f >= 0 && fresh[(std::size_t)f].word == w.word && fresh[(std::size_t)f].pronunciation == w.pronunciation;
        // Changed by the writer since it was made: kept. A word from before 0.1.1 has no record, so it's kept unless
        // the changes give it as it is.
        const bool edited = w.made.empty() ? !unchangedResult : editedSinceMade(w);
        if (edited) {
            plan.words.push_back(w);
            plan.kept.push_back(w.word);
            continue;
        }
        if (f < 0) { plan.removed.push_back(w.word); continue; }
        const conlang::Word& n = fresh[(std::size_t)f];
        if (n.word == w.word && n.pronunciation == w.pronunciation && n.history == w.history) {
            conlang::Word same = w;
            if (same.made.empty()) same.made = madeKey(same);
            plan.words.push_back(same);
            ++plan.same;
        } else {
            plan.words.push_back(n);
            plan.changed.push_back(w.word + " → " + n.word);
        }
    }
    for (std::size_t i = 0; i < fresh.size(); ++i)
        if (!used[i]) {
            plan.words.push_back(fresh[i]);
            plan.added.push_back(fresh[i].word);
        }
    return plan;
}

}  // namespace studio::phono
