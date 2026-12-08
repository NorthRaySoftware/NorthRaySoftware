#include "studio/readaloud.hpp"
#include <algorithm>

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

}  // namespace studio::readaloud
