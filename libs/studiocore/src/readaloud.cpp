#include "studio/readaloud.hpp"
#include <algorithm>
#include <set>
#include <nlohmann/json.hpp>

namespace studio::readaloud {
namespace {

// The code point at s[i] and its length.
unsigned decode(const std::string& s, size_t i, size_t& len) {
    const unsigned char c = (unsigned char)s[i];
    len = 1;
    if (c < 0x80) return c;
    unsigned cp = 0;
    size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (n == 1 || i + n > s.size()) return c;
    cp = c & (0xFFu >> (n + 1));
    for (size_t k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
    len = n;
    return cp;
}

bool apostrophe(unsigned cp);
bool letter(unsigned cp) {
    if (apostrophe(cp)) return false;
    if (cp < 0x80) return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
    if (cp < 0xC0) return false;                     // Latin-1 punctuation and signs
    if (cp == 0xD7 || cp == 0xF7) return false;
    if (cp >= 0x2000 && cp <= 0x2BFF) return false;  // general punctuation, symbols, arrows
    if (cp >= 0x3000 && cp <= 0x303F) return false;
    return true;
}

bool apostrophe(unsigned cp);
bool joiner(unsigned cp) { return apostrophe(cp) || cp == '-'; }

bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

bool apostrophe(unsigned cp) { return cp == '\'' || cp == 0x2019 || cp == 0x2018 || cp == 0x2BC || cp == 0x2BB || cp == 0x2B9 || cp == '`' || cp == 0xB4; }

}  // namespace

std::string key(const std::string& word) {
    std::string out;
    for (size_t i = 0; i < word.size();) {
        size_t len = 0;
        const unsigned cp = decode(word, i, len);
        if (apostrophe(cp)) out += '\'';
        else if (cp >= 'A' && cp <= 'Z') out += (char)(cp - 'A' + 'a');
        else out.append(word, i, len);
        i += len;
    }
    return out;
}

std::vector<Part> split(const std::string& text, const std::map<std::string, std::string>& words) {
    std::vector<Part> parts;
    std::string run;
    auto flush = [&] {
        if (!blank(run)) parts.push_back({true, run, {}});
        run.clear();
    };
    size_t i = 0;
    while (i < text.size()) {
        size_t len = 0;
        unsigned cp = decode(text, i, len);
        if (!letter(cp)) { run.append(text, i, len); i += len; continue; }
        size_t j = i;
        while (j < text.size()) {
            size_t l2 = 0;
            const unsigned c2 = decode(text, j, l2);
            if (letter(c2)) { j += l2; continue; }
            if (joiner(c2) && j + l2 < text.size()) {   // an apostrophe or hyphen inside a word
                size_t l3 = 0;
                if (letter(decode(text, j + l2, l3))) { j += l2; continue; }
            }
            break;
        }
        // The word, with an apostrophe or glottal mark just before or after it if the language has one there ('ael, sael').
        size_t from = i, to = j;
        auto it = words.find(key(text.substr(i, j - i)));
        if (it == words.end()) {
            size_t lb = 0, la = 0;
            if (j < text.size()) { decode(text, j, la); if (!apostrophe(decode(text, j, la))) la = 0; }
            // the character before i, if it is an apostrophe: step back over a UTF-8 sequence
            size_t k = i;
            while (k > 0 && ((unsigned char)text[k - 1] & 0xC0) == 0x80) --k;
            if (k > 0) { size_t l0 = 0; const unsigned c0 = decode(text, k - 1, l0); if (l0 == 1 && apostrophe(c0)) lb = 1; else if (k >= 1) {
                size_t st = k - 1; while (st > 0 && ((unsigned char)text[st] & 0xC0) == 0x80) --st;
                size_t l1 = 0; if (apostrophe(decode(text, st, l1)) && st + l1 == i) lb = l1; } }
            if (lb && run.size() >= lb) {
                auto w2 = words.find(key(text.substr(i - lb, j - i + lb)));
                if (w2 != words.end()) { it = w2; from = i - lb; run.erase(run.size() - lb); }
            }
            if (it == words.end() && la) {
                auto w3 = words.find(key(text.substr(i, j - i + la)));
                if (w3 != words.end()) { it = w3; to = j + la; }
            }
        }
        if (it == words.end()) run += text.substr(i, j - i);
        else {
            flush();   // a word of a language: its own stretch
            if (!it->second.empty()) parts.push_back({false, {}, it->second});
        }
        (void)from;
        i = to;
    }
    flush();
    return parts;
}


std::string wordIpa(const conlang::Language& lang, const conlang::Word& word) {
    auto trim = [](std::string t) {
        auto bad = [](unsigned char c) { return c == '/' || c == '[' || c == ']' || c == ' ' || c == '.'; };
        while (!t.empty() && bad((unsigned char)t.front())) t.erase(t.begin());
        while (!t.empty() && bad((unsigned char)t.back())) t.pop_back();
        return t;
    };
    if (const std::string given = trim(word.pronunciation); !given.empty()) return given;
    // letters -> sounds: every sound's spelling in the first system (or its IPA when it has none)
    struct Pair { std::string spelling, ipa; };
    std::vector<Pair> table;
    for (const auto* set : {&lang.consonants, &lang.vowels})
        for (const auto& p : *set) {
            std::string sp = !p.spellings.empty() && !p.spellings.front().empty() ? p.spellings.front() : p.ipa;
            if (!sp.empty() && !p.ipa.empty()) table.push_back({key(sp), p.ipa});
        }
    std::stable_sort(table.begin(), table.end(), [](const Pair& a, const Pair& b) { return a.spelling.size() > b.spelling.size(); });
    const std::string w = key(word.word);
    std::string out;
    for (size_t i = 0; i < w.size();) {
        bool hit = false;
        for (const auto& p : table)
            if (w.compare(i, p.spelling.size(), p.spelling) == 0) { out += p.ipa; i += p.spelling.size(); hit = true; break; }
        if (hit) continue;
        if (w[i] == '\'' || w[i] == '-') { ++i; continue; }   // a glottal mark or hyphen with no sound of its own
        return {};
    }
    return out;
}

std::string sapiPhonemes(const std::string& ipa) {
    static const std::vector<std::pair<std::string, std::string>> map = {
        {"tʃ", "ch"}, {"dʒ", "jh"}, {"ʃ", "sh"}, {"ʒ", "zh"}, {"θ", "th"}, {"ð", "dh"}, {"ŋ", "ng"}, {"ɲ", "n y"}, {"ʎ", "l y"},
        {"j", "y"}, {"ɹ", "r"}, {"ɾ", "d"}, {"r", "r"}, {"ʁ", "r"}, {"ɡ", "g"}, {"g", "g"}, {"x", "h"}, {"χ", "h"}, {"ç", "h"}, {"ħ", "h"},
        {"β", "b"}, {"ɣ", "g"}, {"ɬ", "l"}, {"ɫ", "l"}, {"ʋ", "v"}, {"ɸ", "f"}, {"ʍ", "w"}, {"ɱ", "m"}, {"ɳ", "n"}, {"ɖ", "d"}, {"ʈ", "t"},
        {"ɛ", "eh"}, {"ɪ", "ih"}, {"ʊ", "uh"}, {"ɔ", "ao"}, {"ɑ", "aa"}, {"æ", "ae"}, {"ə", "ax"}, {"ɐ", "ax"}, {"ʌ", "ah"}, {"ɜ", "er"}, {"ɝ", "er"},
        {"ɯ", "uw"}, {"ø", "ey"}, {"œ", "eh"}, {"ɒ", "ao"}, {"ɨ", "ih"}, {"ʉ", "uw"}, {"y", "iy"}, {"i", "iy"}, {"e", "ey"}, {"o", "ow"},
        {"u", "uw"}, {"a", "aa"}, {"b", "b"}, {"d", "d"}, {"f", "f"}, {"h", "h"}, {"k", "k"}, {"l", "l"}, {"m", "m"}, {"n", "n"}, {"p", "p"},
        {"s", "s"}, {"t", "t"}, {"v", "v"}, {"w", "w"}, {"z", "z"}, {"c", "k"}, {"q", "k"}};
    static const std::string vowels = "aa ae ah ao aw ax ay eh er ey ih iy ow oy uh uw";
    auto isVowel = [&](const std::string& c) {
        for (size_t i = 0; i + c.size() <= vowels.size(); i += 3) if (vowels.compare(i, c.size(), c) == 0 && c.size() == 2) return true;
        return false;
    };
    std::vector<std::string> codes;
    bool stress = false;
    for (size_t i = 0; i < ipa.size();) {
        if (ipa.compare(i, 2, "ˈ") == 0) { stress = true; i += 2; continue; }   // 2 bytes in UTF-8
        bool hit = false;
        for (const auto& [from, to] : map)
            if (ipa.compare(i, from.size(), from) == 0) {
                size_t pos = 0;
                while (pos < to.size()) {
                    size_t sp = to.find(' ', pos);
                    std::string c = to.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos);
                    if (stress && isVowel(c)) { c += " 1"; stress = false; }
                    codes.push_back(c);
                    if (sp == std::string::npos) break;
                    pos = sp + 1;
                }
                i += from.size();
                hit = true;
                break;
            }
        if (hit) continue;
        size_t len = 0;
        decode(ipa, i, len);
        i += len;   // a length mark, tie, space, stress we don't use...
    }
    std::string out;
    for (auto& c : codes) out += (out.empty() || c == "1" ? "" : " ") + c;
    return out;
}

// ---------------------------------------------------------------- 0.184: sentences, speakers, places

namespace {
using json = nlohmann::json;

void blockText(const json& n, std::string& out) {
    if (!n.is_object()) return;
    const std::string t = n.value("type", "");
    if (t == "text") { out += n.value("text", ""); return; }
    if (t == "hard_break") { out += '\n'; return; }
    if (n.contains("content") && n["content"].is_array())
        for (auto& c : n["content"]) blockText(c, out);
}
void collectBlocks(const json& n, std::vector<Block>& out) {
    if (!n.is_object()) return;
    const std::string t = n.value("type", "");
    if (t == "paragraph" || t == "heading") {
        Block b;
        blockText(n, b.text);
        b.heading = t == "heading";
        if (n.contains("attrs") && n["attrs"].is_object() && n["attrs"].contains("speaker") && n["attrs"]["speaker"].is_string())
            b.speaker = n["attrs"]["speaker"].get<std::string>();
        out.push_back(std::move(b));
        return;
    }
    if (n.contains("content") && n["content"].is_array())
        for (auto& c : n["content"]) collectBlocks(c, out);
}

int units16(unsigned cp) { return cp >= 0x10000 ? 2 : 1; }

bool spaceCp(unsigned cp) { return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0xA0 || cp == 0x2009 || cp == 0x200A || cp == 0x202F; }
bool dashCp(unsigned cp) { return cp == '-' || cp == 0x2013 || cp == 0x2014 || cp == 0x2015; }
bool closerCp(unsigned cp) { return cp == '"' || cp == 0x201D || cp == 0x2019 || cp == ')' || cp == ']' || cp == 0xBB || cp == '\''; }
bool endCp(unsigned cp) { return cp == '.' || cp == '!' || cp == '?' || cp == 0x2026 || cp == 0x203D; }

// Short words a full stop follows without ending the sentence.
bool abbreviation(const std::string& word) {
    static const std::set<std::string> a{"mr", "mrs", "ms", "mx", "dr", "st", "prof", "sr", "jr", "capt", "col", "gen", "lt", "sgt", "rev",
                                         "fr", "mt", "vs", "etc", "eg", "ie", "no", "vol", "ch", "e.g", "i.e"};
    std::string l;
    for (char c : word) l += (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    return a.count(l) > 0 || (word.size() == 1 && word[0] >= 'A' && word[0] <= 'Z');   // an initial: "J. Holt"
}

struct Cp { size_t at, len; unsigned cp; };
std::vector<Cp> cps(const std::string& s) {
    std::vector<Cp> v;
    for (size_t i = 0; i < s.size();) {
        size_t len = 0;
        const unsigned c = decode(s, i, len);
        v.push_back({i, len, c});
        i += len;
    }
    return v;
}

// Byte ranges of the sentences of a block's text.
std::vector<std::pair<size_t, size_t>> sentenceRanges(const std::string& t) {
    const auto v = cps(t);
    std::vector<std::pair<size_t, size_t>> out;
    size_t start = 0;
    auto push = [&](size_t end) {
        size_t a = start, b = end;
        while (a < b && (t[a] == ' ' || t[a] == '\n' || t[a] == '\t')) ++a;
        while (b > a && (t[b - 1] == ' ' || t[b - 1] == '\n' || t[b - 1] == '\t')) --b;
        if (b > a) out.push_back({a, b});
        start = end;
    };
    for (size_t k = 0; k < v.size(); ++k) {
        if (v[k].cp == '\n') { push(v[k].at); continue; }   // a line break ends a line of verse or a letter's line
        if (!endCp(v[k].cp)) continue;
        size_t m = k + 1;
        while (m < v.size() && (endCp(v[m].cp) || closerCp(v[m].cp))) ++m;
        if (m < v.size() && !spaceCp(v[m].cp)) continue;    // "3.5", "e.g.x", or a stop inside a word
        if (v[k].cp == '.') {   // the word before the stop
            size_t w0 = k;
            while (w0 > 0 && letter(v[w0 - 1].cp)) --w0;
            const std::string word = t.substr(v[w0].at, v[k].at - v[w0].at);
            if (!word.empty() && abbreviation(word)) continue;
        }
        // A closing quote then a small letter ("Wait!" she said) doesn't end the sentence.
        if (m < v.size()) {
            size_t n = m;
            while (n < v.size() && spaceCp(v[n].cp)) ++n;
            if (n < v.size() && v[n].cp >= 'a' && v[n].cp <= 'z' && m > k + 1) continue;
        }
        push(m < v.size() ? v[m].at : t.size());
    }
    push(t.size());
    return out;
}

// Byte ranges inside quotation marks (the marks included).
std::vector<std::pair<size_t, size_t>> quoteRanges(const std::string& t) {
    const auto v = cps(t);
    bool dbl = false, sgl = false;
    for (size_t k = 0; k < v.size(); ++k) {
        if (v[k].cp == '"' || v[k].cp == 0x201C || v[k].cp == 0x201D || v[k].cp == 0xAB) dbl = true;
        if (v[k].cp == 0x2018 && (k == 0 || spaceCp(v[k - 1].cp) || dashCp(v[k - 1].cp) || v[k - 1].cp == '(')) sgl = true;
    }
    std::vector<std::pair<size_t, size_t>> out;
    bool in = false;
    size_t from = 0;
    for (size_t k = 0; k < v.size(); ++k) {
        const unsigned c = v[k].cp;
        bool open = false, close = false;
        if (dbl) {
            if (c == 0x201C || c == 0xAB) open = !in;
            else if (c == 0x201D || c == 0xBB) close = in;
            else if (c == '"') { open = !in; close = in; }
        } else if (sgl) {
            if (c == 0x2018 && !in && (k == 0 || spaceCp(v[k - 1].cp) || dashCp(v[k - 1].cp) || v[k - 1].cp == '(')) open = true;
            else if (c == 0x2019 && in && (k + 1 == v.size() || !letter(v[k + 1].cp))) close = true;
        }
        if (open) { in = true; from = v[k].at; }
        else if (close) { in = false; out.push_back({from, v[k].at + v[k].len}); }
    }
    if (in) out.push_back({from, t.size()});   // a quote running on to the next paragraph
    return out;
}

const std::set<std::string>& speechVerbs() {
    static const std::set<std::string> v{
        "said", "says", "say", "asked", "asks", "ask", "replied", "replies", "answered", "answers", "whispered", "whispers", "shouted",
        "shouts", "called", "calls", "cried", "cries", "muttered", "mutters", "murmured", "murmurs", "added", "adds", "snapped", "snaps",
        "yelled", "yells", "began", "begins", "continued", "continues", "insisted", "insists", "agreed", "agrees", "laughed", "laughs",
        "sighed", "sighs", "breathed", "admitted", "admits", "demanded", "demands", "explained", "explains", "warned", "warns", "hissed",
        "hisses", "growled", "growls", "offered", "offers", "repeated", "repeats", "protested", "suggested", "suggests", "wondered",
        "mumbled", "mumbles", "screamed", "screams", "exclaimed", "told", "tells", "called out", "pleaded", "begged", "chuckled",
        "groaned", "sobbed", "stammered", "stuttered", "announced", "declared", "corrected", "interrupted", "promised", "teased",
        "joked", "lied", "objected", "observed", "noted", "remarked", "responded", "retorted", "shrieked", "sang", "spat", "urged",
        "conceded", "countered", "prompted", "pressed", "ventured", "went on", "called back", "barked", "roared", "purred", "rasped",
        "signed", "thought"};
    return v;
}
std::string lowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

struct Word { size_t from, to; std::string text; };
std::vector<Word> wordsOf(const std::string& t, size_t from, size_t to) {
    std::vector<Word> out;
    size_t i = from;
    while (i < to) {
        size_t len = 0;
        const unsigned c = decode(t, i, len);
        if (!letter(c)) { i += len; continue; }
        size_t j = i;
        while (j < to) {
            size_t l2 = 0;
            const unsigned c2 = decode(t, j, l2);
            if (letter(c2)) { j += l2; continue; }
            if ((apostrophe(c2) || c2 == '-') && j + l2 < to) { size_t l3 = 0; if (letter(decode(t, j + l2, l3))) { j += l2; continue; } }
            break;
        }
        std::string wd = t.substr(i, j - i);
        // "Ada's" names Ada
        for (const char* tail : {"'s", "\xE2\x80\x99s"}) {
            const size_t n = std::string(tail).size();
            if (wd.size() > n && wd.compare(wd.size() - n, n, tail) == 0) wd.erase(wd.size() - n);
        }
        out.push_back({i, j, wd});
        i = j;
    }
    return out;
}

}  // namespace

std::vector<Block> blocks(const std::string& docJson) {
    std::vector<Block> out;
    const json d = json::parse(docJson, nullptr, false);
    if (d.is_object()) collectBlocks(d, out);
    return out;
}

std::string pronounFromDetails(const std::string& details) {
    std::string pron, gender;
    size_t at = 0;
    while (at < details.size()) {
        size_t nl = details.find('\n', at);
        if (nl == std::string::npos) nl = details.size();
        const std::string line = details.substr(at, nl - at);
        at = nl + 1;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string label = lowerAscii(line.substr(0, colon));
        while (!label.empty() && label.back() == ' ') label.pop_back();
        while (!label.empty() && label.front() == ' ') label.erase(0, 1);
        std::string v = lowerAscii(line.substr(colon + 1));
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(0, 1);
        if (label == "pronouns" || label == "pronoun") pron = v;
        else if (label == "gender" || label == "sex" || label == "gender/sex" || label == "gender or sex") gender = v;
    }
    if (!pron.empty()) {
        if (pron.rfind("she", 0) == 0) return "she";
        if (pron.rfind("he", 0) == 0) return "he";
        if (pron.rfind("they", 0) == 0) return "they";
    }
    auto has = [&](const char* w) { return gender.find(w) != std::string::npos; };
    if (has("female") || has("woman") || has("girl")) return "she";
    if (has("non-binary") || has("nonbinary") || has("agender") || has("genderfluid")) return "they";
    if (has("male") || has("man") || has("boy")) return "he";
    return {};
}

int utf16Length(const std::string& text) {
    int n = 0;
    for (size_t i = 0; i < text.size();) {
        size_t len = 0;
        n += units16(decode(text, i, len));
        i += len;
    }
    return n;
}

std::vector<Stretch> stretches(const std::vector<Block>& blocks, const std::vector<Person>& people) {
    // Names, longest first so "Ada Holt" is tried before "Ada".
    std::map<std::string, int> byName;
    size_t longest = 1;
    for (size_t p = 0; p < people.size(); ++p)
        for (const std::string& n : people[p].names) {
            if (n.empty()) continue;
            byName.emplace(n, (int)p);
            longest = std::max<size_t>(longest, (size_t)std::count(n.begin(), n.end(), ' ') + 1);
        }
    longest = std::min<size_t>(longest, 4);
    // The person named by the words from k (how many words it took in `used`), or -1.
    auto nameAt = [&](const std::vector<Word>& ws, size_t k, size_t& used) -> int {
        for (size_t n = std::min(longest, ws.size() - k); n >= 1; --n) {
            std::string joined;
            for (size_t m = 0; m < n; ++m) joined += (m ? " " : "") + ws[k + m].text;
            const auto it = byName.find(joined);
            if (it != byName.end()) { used = n; return it->second; }
            if (n == 1) break;
        }
        used = 1;
        return -1;
    };
    std::map<std::string, int> lastByPronoun;   // "she" -> the person last named who goes by it
    std::string prevSpeaker, prevPrevSpeaker;   // the last two dialogue paragraphs' speakers, in a run of them
    std::vector<Stretch> out;
    for (size_t bi = 0; bi < blocks.size(); ++bi) {
        const Block& b = blocks[bi];
        const std::string& t = b.text;
        const auto quotes = b.heading ? std::vector<std::pair<size_t, size_t>>{} : quoteRanges(t);
        // Words outside the quotes: who is named, and the tag.
        std::vector<std::pair<size_t, size_t>> narr;
        {
            size_t at = 0;
            for (auto& q : quotes) { if (q.first > at) narr.push_back({at, q.first}); at = q.second; }
            if (at < t.size()) narr.push_back({at, t.size()});
        }
        std::string speaker;
        bool known = false;
        if (!quotes.empty()) {
            if (!b.speaker.empty()) { speaker = b.speaker == "-" ? std::string() : b.speaker; known = true; }
            // A tag beside a quote: the narration straight after a quote, or straight before one.
            if (!known)
                for (auto& [nf, nt] : narr) {
                    const bool afterQuote = std::any_of(quotes.begin(), quotes.end(), [&](auto& q) { return q.second == nf; });
                    const bool beforeQuote = std::any_of(quotes.begin(), quotes.end(), [&](auto& q) { return q.first == nt; });
                    if (!afterQuote && !beforeQuote) continue;
                    auto ws = wordsOf(t, nf, nt);
                    // Only the words nearest the quote: the first few after it, the last few before it.
                    std::vector<Word> near;
                    if (afterQuote) for (size_t k = 0; k < ws.size() && k < 6; ++k) near.push_back(ws[k]);
                    if (beforeQuote && !afterQuote) for (size_t k = ws.size() > 6 ? ws.size() - 6 : 0; k < ws.size(); ++k) near.push_back(ws[k]);
                    for (size_t k = 0; k < near.size() && !known; ++k) {
                        const std::string lw = lowerAscii(near[k].text);
                        if (!speechVerbs().count(lw)) continue;
                        // "Ada said", "Ada Holt said", "she said"
                        for (size_t back = std::min<size_t>(k, longest); back >= 1 && !known; --back) {
                            size_t used = 0;
                            const int p = nameAt(near, k - back, used);
                            if (p >= 0 && used == back) { speaker = people[p].id; known = true; }
                        }
                        if (!known && k >= 1) {
                            const std::string pr = lowerAscii(near[k - 1].text);
                            if (pr == "he" || pr == "she" || pr == "they" || pr == "i") {
                                auto it = lastByPronoun.find(pr);
                                if (it != lastByPronoun.end()) { speaker = people[it->second].id; known = true; }
                            }
                        }
                        // "said Ada"
                        if (!known && k + 1 < near.size()) {
                            size_t used = 0;
                            const int p = nameAt(near, k + 1, used);
                            if (p >= 0) { speaker = people[p].id; known = true; }
                        }
                    }
                    if (known) break;
                }
            // One person named in the paragraph's own words: an action beat.
            if (!known) {
                std::set<int> named;
                for (auto& [nf, nt] : narr) {
                    auto ws = wordsOf(t, nf, nt);
                    for (size_t k = 0; k < ws.size();) {
                        size_t used = 1;
                        const int p = nameAt(ws, k, used);
                        if (p >= 0) named.insert(p);
                        k += used;
                    }
                }
                if (named.size() == 1) { speaker = people[*named.begin()].id; known = true; }
            }
            // An exchange: the one who didn't speak last.
            if (!known && !prevSpeaker.empty() && !prevPrevSpeaker.empty() && prevSpeaker != prevPrevSpeaker) speaker = prevPrevSpeaker;
            prevPrevSpeaker = prevSpeaker;
            prevSpeaker = speaker;
        } else {
            prevSpeaker.clear();
            prevPrevSpeaker.clear();
        }
        // Who's been named, for "she said" later on (the speaker counts as named too).
        for (auto& [nf, nt] : narr) {
            auto ws = wordsOf(t, nf, nt);
            for (size_t k = 0; k < ws.size();) {
                size_t used = 1;
                const int p = nameAt(ws, k, used);
                if (p >= 0 && !people[p].pronoun.empty()) lastByPronoun[people[p].pronoun] = p;
                k += used;
            }
        }
        if (!speaker.empty())
            for (size_t p = 0; p < people.size(); ++p)
                if (people[p].id == speaker && !people[p].pronoun.empty()) lastByPronoun[people[p].pronoun] = (int)p;
        // The sentences, cut where quotes start and end.
        for (auto& [sf, st] : sentenceRanges(t)) {
            const int f16 = utf16Length(t.substr(0, sf)), t16 = f16 + utf16Length(t.substr(sf, st - sf));
            std::vector<size_t> cuts{sf, st};
            for (auto& q : quotes) {
                if (q.first > sf && q.first < st) cuts.push_back(q.first);
                if (q.second > sf && q.second < st) cuts.push_back(q.second);
            }
            std::sort(cuts.begin(), cuts.end());
            cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
            for (size_t c = 0; c + 1 < cuts.size(); ++c) {
                const size_t a = cuts[c], z = cuts[c + 1];
                std::string piece = t.substr(a, z - a);
                if (blank(piece)) continue;
                const bool q = std::any_of(quotes.begin(), quotes.end(), [&](auto& r) { return a >= r.first && z <= r.second; });
                Stretch s{(int)bi, f16, t16, piece, q, q ? speaker : std::string()};
                // A stretch of only punctuation (a closing comma after a quote) joins the one before.
                bool wordy = false;
                for (size_t i = 0; i < piece.size();) { size_t len = 0; if (letter(decode(piece, i, len))) { wordy = true; break; } i += len; }
                if (!wordy && !out.empty() && out.back().block == (int)bi && out.back().from16 == f16) { out.back().text += piece; continue; }
                if (!wordy) continue;
                out.push_back(std::move(s));
            }
        }
    }
    return out;
}

}  // namespace studio::readaloud
