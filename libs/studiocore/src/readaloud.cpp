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

bool letter(unsigned cp) {
    if (cp < 0x80) return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z');
    if (cp < 0xC0) return false;                     // Latin-1 punctuation and signs
    if (cp == 0xD7 || cp == 0xF7) return false;
    if (cp >= 0x2000 && cp <= 0x2BFF) return false;  // general punctuation, symbols, arrows
    if (cp >= 0x3000 && cp <= 0x303F) return false;
    return true;
}

bool joiner(unsigned cp) { return cp == '\'' || cp == 0x2019 || cp == '-'; }

bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

std::string lowerAscii(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

}  // namespace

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
        const std::string token = text.substr(i, j - i);
        const auto it = words.find(lowerAscii(token));
        if (it == words.end()) run += token;
        else {
            flush();   // a word of a language: its own stretch
            if (!it->second.empty()) parts.push_back({false, {}, it->second});
        }
        i = j;
    }
    flush();
    return parts;
}

}  // namespace studio::readaloud
