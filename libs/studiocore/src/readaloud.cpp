#include "studio/readaloud.hpp"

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

}  // namespace studio::readaloud
