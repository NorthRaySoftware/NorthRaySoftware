// Writing Studio 0.125: name ideas (studio/namegen.hpp).
#include "studio/namegen.hpp"

#include "studio/phono.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <random>
#include <set>

namespace studio::namegen {

namespace {

// UTF-8 to code points and back.
std::u32string toU32(const std::string& s) {
    std::u32string o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        char32_t cp = c;
        size_t n = 1;
        if (c >= 0xF0 && i + 3 < s.size()) { cp = ((c & 7) << 18) | ((s[i + 1] & 63) << 12) | ((s[i + 2] & 63) << 6) | (s[i + 3] & 63); n = 4; }
        else if (c >= 0xE0 && i + 2 < s.size()) { cp = ((c & 15) << 12) | ((s[i + 1] & 63) << 6) | (s[i + 2] & 63); n = 3; }
        else if (c >= 0xC0 && i + 1 < s.size()) { cp = ((c & 31) << 6) | (s[i + 1] & 63); n = 2; }
        o += cp;
        i += n;
    }
    return o;
}
std::string toU8(const std::u32string& s) {
    std::string o;
    for (char32_t c : s) {
        if (c < 0x80) o += (char)c;
        else if (c < 0x800) { o += (char)(0xC0 | (c >> 6)); o += (char)(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char)(0xE0 | (c >> 12)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
        else { o += (char)(0xF0 | (c >> 18)); o += (char)(0x80 | ((c >> 12) & 63)); o += (char)(0x80 | ((c >> 6) & 63)); o += (char)(0x80 | (c & 63)); }
    }
    return o;
}
char32_t lowerCp(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
    if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F) {
        const bool evenUpper = (c < 0x138) || (c > 0x149 && c < 0x179);
        if (evenUpper ? (c % 2 == 0) : (c % 2 == 1)) return c + 1;
    }
    return c;
}
char32_t upperCp(char32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
    if (c >= 0x100 && c <= 0x17F && c != 0x130 && c != 0x131 && c != 0x138 && c != 0x149 && c != 0x17F) {
        const bool evenUpper = (c < 0x138) || (c > 0x149 && c < 0x179);
        if (evenUpper ? (c % 2 == 1) : (c % 2 == 0)) return c - 1;
    }
    return c;
}
std::string lowerU8(const std::string& s) {
    std::u32string u = toU32(s);
    for (auto& c : u) c = lowerCp(c);
    return toU8(u);
}
bool isLetter(char32_t c) { return (c >= 'a' && c <= 'z') || c == '\'' || c >= 0xC0; }

bool startsWith(const std::string& s, const std::string& p) { return p.empty() || lowerU8(s).rfind(lowerU8(p), 0) == 0; }
bool endsWith(const std::string& s, const std::string& p) {
    if (p.empty()) return true;
    const std::string a = lowerU8(s), b = lowerU8(p);
    return a.size() >= b.size() && a.compare(a.size() - b.size(), b.size(), b) == 0;
}

struct Picker {
    std::set<std::string> seen;
    std::vector<Idea> out;
    const Options& o;
    explicit Picker(const Options& opts, const std::vector<std::string>& taken) : o(opts) {
        for (auto& t : taken) seen.insert(lowerU8(t));
    }
    bool full() const { return (int)out.size() >= o.count; }
    void offer(const std::string& raw, const std::string& sayIt, const std::string& meaning) {
        if (raw.empty() || full()) return;
        const std::string name = capitalised(raw);
        if (!startsWith(name, o.startsWith) || !endsWith(name, o.endsWith)) return;
        if (!seen.insert(lowerU8(name)).second) return;
        out.push_back({name, sayIt, meaning});
    }
};

}  // namespace

std::string capitalised(const std::string& utf8) {
    std::u32string u = toU32(utf8);
    if (!u.empty()) u[0] = upperCp(u[0]);
    return toU8(u);
}

bool languageCanMakeNames(const conlang::Language& lang) {
    int joinable = 0;
    for (auto& w : lang.words)
        if (!w.word.empty() && w.word.find(' ') == std::string::npos && w.word.front() != '-' && w.word.back() != '-') ++joinable;
    return (!lang.vowels.empty() && !lang.shapes.empty()) || joinable >= 2;
}

std::vector<Idea> fromLanguage(const conlang::Language& lang, const Options& o, const std::vector<std::string>& taken) {
    Picker pick(o, taken);
    std::mt19937 rng(o.seed * 2654435761u + 17);
    const bool place = o.kind == "place";
    // Compounds: two of its words, or a word and an ending, with their meanings.
    std::vector<const conlang::Word*> stems, endings;
    for (auto& w : lang.words) {
        if (w.word.empty() || w.word.find(' ') != std::string::npos) continue;
        if (w.word.front() == '-' && w.word.size() > 1) endings.push_back(&w);
        else if (w.word.back() != '-') stems.push_back(&w);
    }
    // Nouns and adjectives make the best names; other words only when there are few of those.
    std::vector<const conlang::Word*> good;
    for (auto* w : stems) {
        const std::string p = lowerU8(w->part);
        if (p.empty() || p.rfind("n", 0) == 0 || p.rfind("adj", 0) == 0 || p.find("name") != std::string::npos) good.push_back(w);
    }
    if (good.size() < 4) good = stems;
    const int maxLetters = o.length == 0 ? 7 : o.length == 1 ? 10 : 14, minLetters = o.length == 0 ? 3 : o.length == 1 ? 5 : 8;
    auto compound = [&]() {
        if (good.size() < 2 && (good.empty() || endings.empty())) return;
        const auto* a = good[rng() % good.size()];
        std::string name = a->word, meaning = a->meaning.empty() ? a->word : a->meaning;
        if (!endings.empty() && (rng() % 3 == 0 || good.size() < 2)) {
            const auto* e = endings[rng() % endings.size()];
            name += e->word.substr(1);
            meaning += " + " + (e->meaning.empty() ? e->word : e->meaning);
        } else {
            const auto* b = good[rng() % good.size()];
            if (b == a) return;
            std::string bw = b->word;
            // The same letter where they meet is written once (kalar + rassa: kalarassa).
            if (!name.empty() && !bw.empty() && name.back() == bw.front()) bw.erase(0, 1);
            name += bw;
            meaning += " + " + (b->meaning.empty() ? b->word : b->meaning);
        }
        const size_t letters = toU32(name).size();
        if ((int)letters < minLetters - 1 || (int)letters > maxLetters + 2) return;
        pick.offer(name, "", meaning);
    };
    // Made words: of its syllable shapes and sounds.
    std::vector<phono::Generated> made;
    if (!lang.vowels.empty() && !lang.shapes.empty()) {
        phono::GenOptions g;
        g.minSyllables = o.length == 0 ? 1 : o.length == 1 ? 2 : 3;
        g.maxSyllables = o.length == 0 ? 2 : o.length == 1 ? 3 : 4;
        if (place) { ++g.minSyllables; ++g.maxSyllables; }
        g.count = o.count * 6;
        g.seed = o.seed;
        g.avoidExisting = true;
        made = phono::generate(lang, g);
    }
    // Interleaved: mostly made words for people, more compounds for places.
    const int compoundEvery = !o.fromWords ? 0 : place ? 2 : 4;
    size_t mi = 0;
    for (int tries = 0; tries < o.count * 40 && !pick.full(); ++tries) {
        const bool doCompound = compoundEvery && (mi >= made.size() || tries % compoundEvery == 0);
        if (doCompound) compound();
        else if (mi < made.size()) {
            const auto& m = made[mi++];
            if ((int)toU32(m.spelling).size() >= std::max(2, minLetters - 2)) pick.offer(m.spelling, m.respelling, "");
        } else if (!compoundEvery) break;
    }
    return pick.out;
}

std::vector<Idea> fromNames(const std::vector<std::string>& names, const Options& o, const std::vector<std::string>& taken) {
    // Which letter follows each pair of letters (^ before a name, $ after it), from the names' single words.
    std::vector<std::u32string> words;
    for (const auto& n : names) {
        std::u32string cur;
        for (char32_t c : toU32(lowerU8(n)) + U" ") {
            if (isLetter(c)) cur += c;
            else {
                if (cur.size() >= 2) words.push_back(cur);
                cur.clear();
            }
        }
    }
    std::vector<std::string> all = taken;
    for (const auto& n : names) all.push_back(n);
    for (const auto& wd : words) all.push_back(toU8(wd));
    Picker pick(o, all);
    if (words.size() < 3) return {};
    std::map<std::u32string, std::map<char32_t, int>> next;
    for (const auto& wd : words) {
        const std::u32string s = U"^^" + wd + U"$";
        for (size_t i = 2; i < s.size(); ++i) next[s.substr(i - 2, 2)][s[i]]++;
    }
    const int minLetters = o.length == 0 ? 3 : o.length == 1 ? 5 : 7;
    const int maxLetters = (o.length == 0 ? 6 : o.length == 1 ? 8 : 11) + (o.kind == "place" ? 2 : 0);
    std::mt19937 rng(o.seed * 2246822519u + 3);
    for (int tries = 0; tries < o.count * 200 && !pick.full(); ++tries) {
        std::u32string s = U"^^";
        while ((int)s.size() < maxLetters + 3) {
            auto it = next.find(s.substr(s.size() - 2));
            if (it == next.end()) break;
            int total = 0;
            for (auto& [c, n] : it->second) total += n;
            int r = (int)(rng() % (unsigned)total);
            char32_t chosen = U'$';
            for (auto& [c, n] : it->second) {
                if (r < n) { chosen = c; break; }
                r -= n;
            }
            if (chosen == U'$') break;
            s += chosen;
        }
        const std::u32string name = s.substr(2);
        if ((int)name.size() < minLetters || (int)name.size() > maxLetters) continue;
        // Not a name with one of the bible's names inside it whole ("Annabel" from "Anna").
        bool copy = false;
        for (const auto& wd : words) copy = copy || (wd.size() >= 4 && name.find(wd) != std::u32string::npos);
        if (copy) continue;
        pick.offer(toU8(name), "", "");
    }
    return pick.out;
}

}  // namespace studio::namegen
