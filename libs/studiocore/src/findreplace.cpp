// Writing Studio 0.118: find and replace across books, and charts (studio/findreplace.hpp).
#include "studio/findreplace.hpp"

#include "studio/document.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace studio::findreplace {

namespace {
bool wordByte(unsigned char c) { return std::isalnum(c) || c == '_' || c >= 0x80; }
bool same(char a, char b, bool matchCase) {
    return matchCase ? a == b : std::tolower((unsigned char)a) == std::tolower((unsigned char)b);
}
}  // namespace

std::vector<std::size_t> findIn(const std::string& text, const std::string& what, const Options& o) {
    std::vector<std::size_t> out;
    if (what.empty() || what.size() > text.size()) return out;
    for (std::size_t i = 0; i + what.size() <= text.size();) {
        bool ok = true;
        for (std::size_t k = 0; k < what.size() && ok; ++k) ok = same(text[i + k], what[k], o.matchCase);
        if (ok && o.wholeWords) {
            const bool startWord = wordByte((unsigned char)what.front()), endWord = wordByte((unsigned char)what.back());
            if (startWord && i > 0 && wordByte((unsigned char)text[i - 1])) ok = false;
            if (endWord && i + what.size() < text.size() && wordByte((unsigned char)text[i + what.size()])) ok = false;
        }
        if (ok) {
            out.push_back(i);
            i += what.size();
        } else {
            ++i;
        }
    }
    return out;
}

std::string replaceIn(const std::string& text, const std::string& what, const std::string& with, const Options& o, int& count) {
    const auto at = findIn(text, what, o);
    if (at.empty()) return text;
    std::string out;
    std::size_t from = 0;
    for (std::size_t p : at) {
        out += text.substr(from, p - from);
        out += with;
        from = p + what.size();
        ++count;
    }
    out += text.substr(from);
    return out;
}

namespace {
void eachText(const nlohmann::json& n, const std::function<void(const std::string&)>& f) {
    if (n.is_object()) {
        if (n.contains("text") && n["text"].is_string()) f(n["text"].get<std::string>());
        if (n.contains("content")) eachText(n["content"], f);
    } else if (n.is_array()) {
        for (auto& c : n) eachText(c, f);
    }
}
void replaceText(nlohmann::json& n, const std::string& what, const std::string& with, const Options& o, int& count) {
    if (n.is_object()) {
        if (n.contains("text") && n["text"].is_string()) n["text"] = replaceIn(n["text"].get<std::string>(), what, with, o, count);
        if (n.contains("content")) replaceText(n["content"], what, with, o, count);
    } else if (n.is_array()) {
        for (auto& c : n) replaceText(c, what, with, o, count);
    }
}
// Cut at a character's start (never inside a UTF-8 sequence).
std::size_t charStart(const std::string& s, std::size_t i) {
    while (i > 0 && i < s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) --i;
    return i;
}
}  // namespace

std::vector<Hit> find(const Library& lib, const std::vector<Id>& books, const std::string& what, const Options& o) {
    std::vector<Hit> out;
    if (what.empty()) return out;
    for (const Id& b : books)
        for (const ManuscriptNode* n : lib.manuscriptOf(b)) {
            if (!n || n->deleted) continue;
            const nlohmann::json doc = nlohmann::json::parse(lib.nodeContent(n->id), nullptr, false);
            if (doc.is_discarded()) continue;
            Hit h;
            h.bookId = b;
            h.nodeId = n->id;
            eachText(doc, [&](const std::string& t) {
                const auto at = findIn(t, what, o);
                if (at.empty()) return;
                if (h.count == 0) {
                    const std::size_t a = charStart(t, at[0] > 60 ? at[0] - 60 : 0), e = charStart(t, std::min(t.size(), at[0] + what.size() + 60));
                    h.snippet = (a > 0 ? "\xE2\x80\xA6" : "") + t.substr(a, e - a) + (e < t.size() ? "\xE2\x80\xA6" : "");
                    h.at = at[0] - a + (a > 0 ? 3 : 0);
                    h.len = what.size();
                }
                h.count += (int)at.size();
            });
            if (h.count) out.push_back(h);
        }
    return out;
}

int replace(Library& lib, const std::vector<Id>& nodes, const std::string& what, const std::string& with, const Options& o,
            std::map<Id, std::string>* before) {
    int total = 0;
    if (what.empty()) return 0;
    for (const Id& id : nodes) {
        const std::string src = lib.nodeContent(id);
        nlohmann::json doc = nlohmann::json::parse(src, nullptr, false);
        if (doc.is_discarded()) continue;
        int count = 0;
        replaceText(doc, what, with, o, count);
        if (!count) continue;
        if (lib.restoreNodeText(id, doc.dump())) {
            total += count;
            if (before) (*before)[id] = src;
        }
    }
    return total;
}

}  // namespace studio::findreplace

namespace studio::charts {

std::vector<int> sentenceLengths(const std::string& plain) {
    std::vector<int> out;
    int words = 0;
    bool inWord = false;
    std::string word;   // the word so far, to tell "Mr." from a sentence's end
    auto endWord = [&]() {
        if (inWord) ++words;
        inWord = false;
    };
    auto endSentence = [&]() {
        endWord();
        if (words > 0) out.push_back(words);
        words = 0;
    };
    static const char* kAbbrev[] = {"mr", "mrs", "ms", "dr", "st", "mt", "sr", "jr", "vs", "etc", "prof", "capt", "lt", "gen", "rev"};
    for (std::size_t i = 0; i < plain.size(); ++i) {
        const unsigned char c = (unsigned char)plain[i];
        if (c == '\n') {   // a paragraph's end (blank line) ends a sentence
            if (i + 1 < plain.size() && plain[i + 1] == '\n') endSentence();
            else endWord();
            word.clear();
            continue;
        }
        const bool ellipsis = c == 0xE2 && i + 2 < plain.size() && (unsigned char)plain[i + 1] == 0x80 && (unsigned char)plain[i + 2] == 0xA6;
        if (c == '.' || c == '!' || c == '?' || ellipsis) {
            const std::size_t next = ellipsis ? i + 3 : i + 1;
            // Closing quotes and brackets after the mark belong to the sentence.
            std::size_t j = next;
            while (j < plain.size() && (plain[j] == '"' || plain[j] == '\'' || plain[j] == ')' ||
                                        ((unsigned char)plain[j] == 0xE2 && j + 2 < plain.size() && (unsigned char)plain[j + 1] == 0x80 &&
                                         ((unsigned char)plain[j + 2] == 0x9D || (unsigned char)plain[j + 2] == 0x99))))
                j += (unsigned char)plain[j] == 0xE2 ? 3 : 1;
            const bool atEnd = j >= plain.size() || plain[j] == ' ' || plain[j] == '\n';
            std::string lw = word;
            for (auto& ch : lw) ch = (char)std::tolower((unsigned char)ch);
            bool abbrev = c == '.' && (lw.size() == 1 || std::any_of(std::begin(kAbbrev), std::end(kAbbrev), [&](const char* a) { return lw == a; }));
            if (atEnd && !abbrev) {
                endSentence();
                word.clear();
                i = j - 1;
                continue;
            }
            if (ellipsis) i += 2;
            continue;
        }
        if (std::isspace(c)) {
            endWord();
            word.clear();
        } else {
            inWord = true;
            if (std::isalpha(c)) word += (char)c;
        }
    }
    endSentence();
    return out;
}

std::vector<int> histogram(const std::vector<int>& lengths, int width, int buckets) {
    std::vector<int> out((size_t)std::max(1, buckets), 0);
    for (int n : lengths) {
        const int b = std::min(buckets - 1, std::max(0, (n - 1) / std::max(1, width)));
        ++out[(size_t)b];
    }
    return out;
}

int countWholeWord(const std::string& text, const std::string& word) {
    findreplace::Options o;
    o.matchCase = true;
    o.wholeWords = true;
    return (int)findreplace::findIn(text, word, o).size();
}

}  // namespace studio::charts
