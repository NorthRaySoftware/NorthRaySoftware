#include "studio/innertext.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <functional>

namespace studio::innertext {

using json = nlohmann::json;

// ------------------------------------------------------------------ styles

std::vector<Style> builtInStyles() {
    auto s = [](const char* id, const char* name, bool italic, bool smallCaps, const char* key) {
        Style x;
        x.id = id;
        x.name = name;
        x.builtIn = true;
        x.italic = italic;
        x.smallCaps = smallCaps;
        x.key = key;
        return x;
    };
    return {s("thought", "Thought", true, false, "T"),     s("telepathy", "Telepathy", false, true, "P"),
            s("signed", "Signed", true, false, "S"),       s("remembered", "Remembered speech", true, false, "R"),
            s("written", "Written text", true, false, "W"), s("foreign", "Foreign words", true, false, "F")};
}

namespace {
json styleJson(const Style& s) {
    json o{{"id", s.id}, {"name", s.name}, {"italic", s.italic}, {"bold", s.bold}, {"smallCaps", s.smallCaps}, {"quotes", s.quotes}};
    if (!s.font.empty()) o["font"] = s.font;
    if (!s.colour.empty()) o["colour"] = s.colour;
    o["key"] = s.key;
    return o;
}
bool validId(const std::string& id) {
    return !id.empty() && id.size() <= 40 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos;
}
}  // namespace

std::string toJson(const Book& b) {
    json j = json::object();
    json st = json::array();
    for (const Style& s : b.styles) st.push_back(styleJson(s));
    j["styles"] = st;
    if (!b.dialogue.empty()) j["dialogue"] = b.dialogue;
    if (!b.noteOpen.empty()) { j["noteOpen"] = b.noteOpen; j["noteClose"] = b.noteClose; }
    if (b.pasteConvert) j["pasteConvert"] = true;
    if (!b.pasteMarking.empty()) j["pasteMarking"] = b.pasteMarking;
    if (!b.pasteStyle.empty()) j["pasteStyle"] = b.pasteStyle;
    return j.dump();
}

Book fromJson(const std::string& text) {
    Book b;
    b.styles = builtInStyles();
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return b;
    if (auto st = j.find("styles"); st != j.end() && st->is_array())
        for (const json& o : *st) {
            if (!o.is_object()) continue;
            const std::string id = o.value("id", "");
            if (!validId(id)) continue;
            Style* s = nullptr;
            for (auto& x : b.styles) if (x.id == id) s = &x;
            if (!s) {
                Style n;
                n.id = id;
                b.styles.push_back(n);
                s = &b.styles.back();
            }
            if (!s->builtIn || !o.value("name", "").empty()) s->name = o.value("name", s->name.empty() ? id : s->name);
            s->italic = o.value("italic", s->italic);
            s->bold = o.value("bold", s->bold);
            s->smallCaps = o.value("smallCaps", s->smallCaps);
            s->font = o.value("font", std::string());
            const std::string q = o.value("quotes", s->quotes);
            s->quotes = q == "single" || q == "double" ? q : "none";
            s->colour = o.value("colour", std::string());
            if (s->colour.size() != 7 || s->colour[0] != '#') s->colour.clear();
            s->key = o.value("key", s->key);
            if (s->key.size() > 1) s->key = s->key.substr(0, 1);
        }
    const std::string d = j.value("dialogue", "");
    b.dialogue = d == "single" || d == "double" ? d : "";
    b.noteOpen = j.value("noteOpen", "");
    b.noteClose = j.value("noteClose", "");
    b.pasteConvert = j.value("pasteConvert", false);
    b.pasteMarking = j.value("pasteMarking", "");
    b.pasteStyle = j.value("pasteStyle", "thought");
    return b;
}

Book bookSettings(const Library& lib, const Id& book) { return fromJson(lib.setting("innertext:" + book)); }
bool setBookSettings(Library& lib, const Id& book, const Book& b) { return lib.setSetting("innertext:" + book, toJson(b)); }

const Style* find(const Book& b, const std::string& id) {
    for (const Style& s : b.styles) if (s.id == id) return &s;
    return nullptr;
}

std::string editorCss(const Book& b) {
    std::string css;
    for (const Style& s : b.styles) {
        css += ".it-" + s.id + "{font-style:" + std::string(s.italic ? "italic" : "normal") + ";";
        if (s.bold) css += "font-weight:700;";
        if (s.smallCaps) css += "font-variant:small-caps;";
        if (!s.font.empty()) css += "font-family:\"NR F " + s.font + "\",var(--text-font,serif);";
        if (!s.colour.empty()) css += "color:" + s.colour + ";";
        css += "}";
        if (s.italic) css += ".it-" + s.id + " em{font-style:normal;}";
        if (s.quotes == "single") css += ".it-" + s.id + "::before{content:'\\2018'}.it-" + s.id + "::after{content:'\\2019'}";
        if (s.quotes == "double") css += ".it-" + s.id + "::before{content:'\\201C'}.it-" + s.id + "::after{content:'\\201D'}";
    }
    return css;
}

// ------------------------------------------------------------------ print

namespace {
std::string innerOf(const json& n) {
    if (!n.is_object() || !n.contains("marks") || !n["marks"].is_array()) return {};
    for (const json& m : n["marks"])
        if (m.is_object() && m.value("type", "") == "inner" && m.contains("attrs") && m["attrs"].is_object()) return m["attrs"].value("style", "");
    return {};
}
json lookMarks(const json& marks, const Style& s) {
    json out = json::array();
    bool em = false;
    for (const json& m : marks) {
        const std::string t = m.value("type", "");
        if (t == "em") { em = true; continue; }
        if ((t == "strong" && s.bold) || (t == "smallcaps" && s.smallCaps) || (t == "font" && !s.font.empty())) continue;
        out.push_back(m);
    }
    if (em != s.italic) out.push_back({{"type", "em"}});
    if (s.bold) out.push_back({{"type", "strong"}});
    if (s.smallCaps) out.push_back({{"type", "smallcaps"}});
    if (!s.font.empty()) out.push_back({{"type", "font"}, {"attrs", {{"family", s.font}}}});
    return out;
}
void printInline(json& content, const Book& b) {
    if (!content.is_array()) return;
    json out = json::array();
    std::string prev;
    json prevMarks;
    auto closeRun = [&](const std::string& st, const json& marks) {
        const Style* s = find(b, st);
        if (!s || s->quotes == "none") return;
        json q = {{"type", "text"}, {"text", s->quotes == "single" ? "\xE2\x80\x99" : "\xE2\x80\x9D"}};
        if (!marks.empty()) q["marks"] = marks;
        out.push_back(q);
    };
    for (json n : content) {
        const std::string st = n.value("type", "") == "text" ? innerOf(n) : std::string();
        if (st != prev && !prev.empty()) closeRun(prev, prevMarks);
        const Style* s = st.empty() ? nullptr : find(b, st);
        if (s) {
            n["marks"] = lookMarks(n["marks"], *s);
            if (n["marks"].empty()) n.erase("marks");
            if (st != prev && s->quotes != "none") {
                json q = {{"type", "text"}, {"text", s->quotes == "single" ? "\xE2\x80\x98" : "\xE2\x80\x9C"}};
                if (n.contains("marks")) q["marks"] = n["marks"];
                out.push_back(q);
            }
        }
        prevMarks = n.contains("marks") ? n["marks"] : json::array();
        prev = s ? st : std::string();
        out.push_back(std::move(n));
    }
    if (!prev.empty()) closeRun(prev, prevMarks);
    content = out;
}
void printWalk(json& n, const Book& b) {
    if (!n.is_object() || !n.contains("content") || !n["content"].is_array()) return;
    const std::string t = n.value("type", "");
    if (t == "paragraph" || t == "heading") { printInline(n["content"], b); return; }
    for (json& c : n["content"]) printWalk(c, b);
}
}  // namespace

std::string forPrint(const std::string& docJson, const Book& b) {
    if (docJson.find("\"inner\"") == std::string::npos) return docJson;
    json d = json::parse(docJson, nullptr, false);
    if (!d.is_object()) return docJson;
    printWalk(d, b);
    return d.dump();
}

// ------------------------------------------------------------------ the converter

const char* markingName(Marking m) {
    switch (m) {
        case Marking::SingleQuotes: return "single quotes";
        case Marking::DoubleWithTag: return "double quotes with a thought tag";
        case Marking::Asterisks: return "asterisks";
        case Marking::Underscores: return "underscores";
        case Marking::Italics: return "italics";
        case Marking::Angle: return "angle brackets";
        case Marking::Square: return "square brackets";
        case Marking::Curly: return "curly brackets";
        case Marking::TagOnly: return "a thought tag only";
        case Marking::Custom: return "your own markers";
    }
    return "";
}
bool markingFrom(const std::string& name, Marking& out) {
    for (int i = 0; i <= (int)Marking::Custom; ++i)
        if (name == markingName((Marking)i)) { out = (Marking)i; return true; }
    return false;
}

namespace {
// A paragraph flattened: its text (a hard break as "\n"), and each code point's node.
struct Unit { std::string s; json marks; bool br = false; };
struct Para { std::vector<Unit> units; std::string text; std::vector<std::size_t> at; json* node = nullptr; };

std::size_t cpLen(unsigned char c) { return c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1; }

Para flatten(json& p) {
    Para out;
    out.node = &p;
    if (!p.contains("content") || !p["content"].is_array()) return out;
    for (const json& n : p["content"]) {
        const std::string t = n.value("type", "");
        if (t == "hard_break") { out.units.push_back({"\n", json::array(), true}); continue; }
        if (t != "text") continue;
        const std::string s = n.value("text", "");
        const json marks = n.contains("marks") ? n["marks"] : json::array();
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t l = std::min(cpLen((unsigned char)s[i]), s.size() - i);
            out.units.push_back({s.substr(i, l), marks, false});
            i += l;
        }
    }
    for (const Unit& u : out.units) { out.at.push_back(out.text.size()); out.text += u.s; }
    out.at.push_back(out.text.size());
    return out;
}
void rebuild(Para& p) {
    json content = json::array();
    for (const Unit& u : p.units) {
        if (u.br) { content.push_back({{"type", "hard_break"}}); continue; }
        if (!content.empty() && content.back().value("type", "") == "text" &&
            (content.back().contains("marks") ? content.back()["marks"] : json::array()) == u.marks) {
            content.back()["text"] = content.back()["text"].get<std::string>() + u.s;
            continue;
        }
        json n = {{"type", "text"}, {"text", u.s}};
        if (!u.marks.empty()) n["marks"] = u.marks;
        content.push_back(n);
    }
    (*p.node)["content"] = content;
    if (content.empty()) p.node->erase("content");
}
// The unit at a byte offset.
std::size_t unitAt(const Para& p, std::size_t byte) {
    return (std::size_t)(std::lower_bound(p.at.begin(), p.at.end(), byte) - p.at.begin());
}
void collectParas(json& n, std::vector<json*>& out) {
    if (!n.is_object()) return;
    const std::string t = n.value("type", "");
    if (t == "paragraph") { out.push_back(&n); return; }
    if (n.contains("content") && n["content"].is_array())
        for (json& c : n["content"]) collectParas(c, out);
}

// Characters of the text, by bytes.
const std::string kLsq = "\xE2\x80\x98", kRsq = "\xE2\x80\x99", kLdq = "\xE2\x80\x9C", kRdq = "\xE2\x80\x9D";
bool at(const std::string& t, std::size_t i, const std::string& what) { return t.compare(i, what.size(), what) == 0; }
bool isLetter(const std::string& t, std::size_t i) {
    if (i >= t.size()) return false;
    const unsigned char c = (unsigned char)t[i];
    return std::isalnum(c) || c >= 0xC0;   // a letter of any script starts with a lead byte
}
bool letterBefore(const std::string& t, std::size_t i) {
    if (i == 0) return false;
    std::size_t j = i - 1;
    while (j > 0 && ((unsigned char)t[j] & 0xC0) == 0x80) --j;
    const unsigned char c = (unsigned char)t[j];
    return std::isalnum(c) || c >= 0xC0;
}
char charBefore(const std::string& t, std::size_t i) { return i == 0 ? ' ' : t[i - 1]; }
// Where an opening mark may stand: the start, after a space or line break, an opening bracket, a dash or another quote.
bool openingPlace(const std::string& t, std::size_t i) {
    if (i == 0) return true;
    const char c = t[i - 1];
    if (c == ' ' || c == '\n' || c == '\t' || c == '(' || c == '[' || c == '{') return true;
    if (i >= 3 && (at(t, i - 3, "\xE2\x80\x94") || at(t, i - 3, "\xE2\x80\x93") || at(t, i - 3, kLdq))) return true;   // — – “
    return false;
}
// Where a closing mark may stand: before a space, punctuation, a closing quote or the end; and not between letters.
bool closingPlace(const std::string& t, std::size_t i, std::size_t len) {
    const std::size_t j = i + len;
    if (letterBefore(t, i) && isLetter(t, j)) return false;   // can’t, the knight’s
    if (i == 0 || charBefore(t, i) == ' ') return false;
    if (j >= t.size()) return true;
    const char c = t[j];
    return c == ' ' || c == '\n' || c == '.' || c == ',' || c == ';' || c == ':' || c == '!' || c == '?' || c == ')' || at(t, j, kRdq) ||
           at(t, j, "\xE2\x80\x94") || at(t, j, "\xE2\x80\xA6");
}

// Which bytes are inside dialogue. `carry`: the speech left open at the end of the last paragraph (continued speech
// goes on only when this paragraph opens with a new opening mark).
std::vector<char> speechMask(const std::string& t, bool single, bool& carry) {
    std::vector<char> m(t.size() + 1, 0);
    std::size_t first = 0;
    while (first < t.size() && (t[first] == ' ' || t[first] == '\t')) ++first;
    bool in = false;
    if (carry) in = single ? (at(t, first, kLsq) || at(t, first, "'")) : (at(t, first, kLdq) || at(t, first, "\""));
    for (std::size_t i = 0; i < t.size();) {
        const std::size_t l = cpLen((unsigned char)t[i]);
        if (!single) {
            if (at(t, i, kLdq)) in = true;
            else if (at(t, i, "\"")) in = openingPlace(t, i) ? true : (in ? false : in);
            for (std::size_t k = i; k < i + l && k < m.size(); ++k) m[k] = in;
            if (at(t, i, kRdq) || (at(t, i, "\"") && !openingPlace(t, i))) in = false;
        } else {
            if ((at(t, i, kLsq) || at(t, i, "'")) && openingPlace(t, i)) in = true;
            for (std::size_t k = i; k < i + l && k < m.size(); ++k) m[k] = in;
            if ((at(t, i, kRsq) || at(t, i, "'")) && closingPlace(t, i, l) && !openingPlace(t, i)) in = false;
        }
        i += l;
    }
    carry = in;
    return m;
}

const char* kVerbs[] = {"thought", "wondered", "mused", "reflected", "realised", "realized", "decided", "hoped", "prayed", "worried",
                        "told herself", "told himself", "told themself", "told themselves", "told myself", "asked herself",
                        "asked himself", "asked themself", "asked myself", "thinks", "wonders"};
const char* kSubjects[] = {"she", "he", "i", "they", "we", "you", "it"};
std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
// A thought tag starting at `i` (after the closing mark or the comma): " she thought" / " Isla wondered"; its end, or 0.
std::size_t tagAt(const std::string& t, std::size_t i) {
    std::size_t j = i;
    while (j < t.size() && t[j] == ' ') ++j;
    if (j == i && i < t.size()) return 0;
    // The subject: a pronoun, or one or two capitalised words.
    std::size_t k = j;
    while (k < t.size() && isLetter(t, k)) ++k;
    if (k == j) return 0;
    const std::string w1 = lower(t.substr(j, k - j));
    bool subject = std::find(std::begin(kSubjects), std::end(kSubjects), w1) != std::end(kSubjects);
    if (!subject && std::isupper((unsigned char)t[j])) {
        subject = true;
        // A second capitalised word ("Isla Merrow").
        std::size_t k2 = k;
        if (k2 + 1 < t.size() && t[k2] == ' ' && std::isupper((unsigned char)t[k2 + 1])) {
            std::size_t e = k2 + 1;
            while (e < t.size() && isLetter(t, e)) ++e;
            const std::string w2 = lower(t.substr(k2 + 1, e - k2 - 1));
            bool verb = false;
            for (const char* v : kVerbs) verb = verb || std::string(v).rfind(w2, 0) == 0;
            if (!verb) k = e;
        }
    }
    if (!subject) return 0;
    if (k >= t.size() || t[k] != ' ') return 0;
    const std::string rest = lower(t.substr(k + 1, 24));
    for (const char* v : kVerbs) {
        const std::string vs = v;
        if (rest.rfind(vs, 0) == 0 && !isLetter(rest, vs.size())) return k + 1 + vs.size();
    }
    return 0;
}

void pairs(const std::string& t, const std::vector<char>& speech, const std::string& open, const std::string& close, bool wordEdges, int para,
           std::vector<Match>& out) {
    for (std::size_t i = 0; i < t.size();) {
        if (!at(t, i, open) || speech[i]) { i += cpLen((unsigned char)t[i]); continue; }
        const std::size_t is = i + open.size();
        if (is >= t.size() || t[is] == ' ' || (open == "*" && (at(t, is, "*") || charBefore(t, i) == '*')) || (wordEdges && letterBefore(t, i))) {
            i = is;
            continue;
        }
        std::size_t j = t.find(close, is);
        while (j != std::string::npos &&
               (charBefore(t, j) == ' ' || (wordEdges && isLetter(t, j + close.size())) || (close == "*" && (at(t, j + 1, "*") || charBefore(t, j) == '*'))))
            j = t.find(close, j + close.size());
        if (j == std::string::npos || j == is) { i = is; continue; }
        Match m;
        m.paragraph = para;
        m.start = i;
        m.innerStart = is;
        m.innerEnd = j;
        m.end = j + close.size();
        m.text = t;
        if (std::size_t e = tagAt(t, m.end + (m.end < t.size() && t[m.end] == ',' ? 1 : 0)); e) { m.tagStart = m.end; m.tagEnd = e; }
        out.push_back(m);
        i = m.end;
    }
}
}  // namespace

std::vector<Match> findIn(const std::string& docJson, const Find& f) {
    std::vector<Match> out;
    json d = json::parse(docJson, nullptr, false);
    if (!d.is_object()) return out;
    std::vector<json*> paras;
    collectParas(d, paras);
    bool carry = false;
    for (std::size_t pi = 0; pi < paras.size(); ++pi) {
        Para p = flatten(*paras[pi]);
        const std::string& t = p.text;
        const std::vector<char> speech = speechMask(t, f.dialogueSingle, carry);
        const int para = (int)pi;
        switch (f.marking) {
            case Marking::Asterisks: pairs(t, speech, "*", "*", false, para, out); break;
            case Marking::Underscores: pairs(t, speech, "_", "_", true, para, out); break;
            case Marking::Angle: pairs(t, speech, "<", ">", false, para, out); break;
            case Marking::Square: pairs(t, speech, "[", "]", false, para, out); break;
            case Marking::Curly: pairs(t, speech, "{", "}", false, para, out); break;
            case Marking::Custom:
                if (!f.open.empty() && !f.close.empty()) pairs(t, speech, f.open, f.close, false, para, out);
                break;
            case Marking::SingleQuotes: {
                if (f.dialogueSingle) break;   // single quotes are this book's dialogue
                for (std::size_t i = 0; i < t.size();) {
                    const bool curly = at(t, i, kLsq), straight = at(t, i, "'");
                    if (!(curly || straight) || speech[i] || !openingPlace(t, i)) { i += cpLen((unsigned char)t[i]); continue; }
                    const std::size_t ol = curly ? 3 : 1, is = i + ol;
                    // Closing candidates up to the next opening mark.
                    std::vector<std::size_t> cands;
                    std::size_t j = is;
                    for (; j < t.size(); j += cpLen((unsigned char)t[j])) {
                        if (j > is && (at(t, j, kLsq) || (at(t, j, "'") && openingPlace(t, j)))) break;
                        const bool c1 = at(t, j, kRsq), c2 = at(t, j, "'");
                        if ((c1 || c2) && closingPlace(t, j, c1 ? 3 : 1)) cands.push_back(j);
                    }
                    if (cands.empty()) { i = is; continue; }
                    Match m;
                    m.paragraph = para;
                    m.start = i;
                    m.innerStart = is;
                    m.text = t;
                    std::size_t close = cands.front();
                    if (cands.size() > 1) {
                        // Unclear (a plural possessive inside?): the one after a sentence's punctuation, else the last.
                        close = cands.back();
                        for (std::size_t c : cands) {
                            const char b = charBefore(t, c);
                            if (b == '.' || b == '!' || b == '?' || b == ',') { close = c; break; }
                        }
                        m.unsure = true;
                        m.why = "More than one ’ could close it (an apostrophe after a plural?)";
                    }
                    m.innerEnd = close;
                    m.end = close + (at(t, close, kRsq) ? 3 : 1);
                    if (std::size_t e = tagAt(t, m.end + (m.end < t.size() && t[m.end] == ',' ? 1 : 0)); e) { m.tagStart = m.end; m.tagEnd = e; }
                    out.push_back(m);
                    i = m.end;
                }
                break;
            }
            case Marking::DoubleWithTag: {
                for (std::size_t i = 0; i < t.size();) {
                    const bool curly = at(t, i, kLdq), straight = at(t, i, "\"");
                    if (!(curly || straight) || !openingPlace(t, i)) { i += cpLen((unsigned char)t[i]); continue; }
                    const std::size_t is = i + (curly ? 3 : 1);
                    std::size_t j = curly ? t.find(kRdq, is) : t.find('"', is);
                    if (j == std::string::npos) { i = is; continue; }
                    const std::size_t end = j + (curly ? 3 : 1);
                    const std::size_t e = tagAt(t, end);
                    if (!e) { i = end; continue; }
                    Match m;
                    m.paragraph = para;
                    m.start = i;
                    m.innerStart = is;
                    m.innerEnd = j;
                    m.end = end;
                    m.tagStart = end;
                    m.tagEnd = e;
                    m.text = t;
                    out.push_back(m);
                    i = e;
                }
                break;
            }
            case Marking::TagOnly: {
                // "This can’t be right, she thought." The thought runs from its sentence's start to the comma.
                for (std::size_t c = t.find(','); c != std::string::npos; c = t.find(',', c + 1)) {
                    if (speech[c]) continue;
                    const std::size_t e = tagAt(t, c + 1);
                    if (!e) continue;
                    std::size_t s = c;
                    while (s > 0) {
                        const char b = t[s - 1];
                        if ((b == '.' || b == '!' || b == '?') && s < t.size() && t[s] == ' ') break;
                        if (b == '\n') break;
                        if (s >= 3 && at(t, s - 3, kRdq)) break;
                        --s;
                    }
                    while (s < c && t[s] == ' ') ++s;
                    if (s >= c || speech[s]) continue;
                    Match m;
                    m.paragraph = para;
                    m.start = m.innerStart = s;
                    m.innerEnd = m.end = c;
                    m.tagStart = c;
                    m.tagEnd = e;
                    m.text = t;
                    out.push_back(m);
                }
                break;
            }
            case Marking::Italics: {
                // Runs of italic text outside dialogue. One or two words are likely emphasis: flagged.
                std::size_t i = 0;
                while (i < p.units.size()) {
                    auto em = [&](std::size_t k) {
                        for (const json& mk : p.units[k].marks) if (mk.value("type", "") == "em") return true;
                        return false;
                    };
                    if (!em(i)) { ++i; continue; }
                    std::size_t k = i;
                    while (k < p.units.size() && em(k)) ++k;
                    const std::size_t s = p.at[i], e = p.at[k];
                    if (!speech[s]) {
                        Match m;
                        m.paragraph = para;
                        m.start = m.innerStart = s;
                        m.end = m.innerEnd = e;
                        m.text = t;
                        int words = 0;
                        bool inw = false;
                        for (std::size_t b = s; b < e; ++b) {
                            const bool l = isLetter(t, b);
                            if (l && !inw) ++words;
                            inw = l || ((unsigned char)t[b] & 0xC0) == 0x80;
                        }
                        if (words <= 2) { m.unsure = true; m.why = "Short: it may be emphasis"; }
                        out.push_back(m);
                    }
                    i = k;
                }
                break;
            }
        }
    }
    return out;
}

std::vector<Match> thoughtTags(const std::string& docJson) {
    std::vector<Match> out;
    for (Marking mk : {Marking::DoubleWithTag, Marking::SingleQuotes, Marking::Asterisks, Marking::Underscores, Marking::Angle, Marking::TagOnly}) {
        Find f;
        f.marking = mk;
        for (Match& m : findIn(docJson, f))
            if (m.tagEnd > m.tagStart &&
                std::none_of(out.begin(), out.end(), [&](const Match& o) { return o.paragraph == m.paragraph && o.tagStart < m.tagEnd && m.tagStart < o.tagEnd; }))
                out.push_back(m);
    }
    // Inner text already marked, with a tag after it.
    json d = json::parse(docJson, nullptr, false);
    if (d.is_object()) {
        std::vector<json*> paras;
        collectParas(d, paras);
        for (std::size_t pi = 0; pi < paras.size(); ++pi) {
            Para p = flatten(*paras[pi]);
            for (std::size_t k = 0; k + 1 < p.units.size(); ++k) {
                auto inner = [&](std::size_t u) {
                    for (const json& mk : p.units[u].marks) if (mk.value("type", "") == "inner") return true;
                    return false;
                };
                if (!inner(k) || inner(k + 1)) continue;
                std::size_t s = k;
                while (s > 0 && inner(s - 1)) --s;
                const std::size_t end = p.at[k + 1];
                std::size_t ts = end + (end < p.text.size() && p.text[end] == ',' ? 1 : 0);
                if (std::size_t e = tagAt(p.text, ts); e) {
                    Match m;
                    m.paragraph = (int)pi;
                    m.start = m.innerStart = p.at[s];
                    m.end = m.innerEnd = end;
                    m.tagStart = end;
                    m.tagEnd = e;
                    m.text = p.text;
                    // The same tag found as hand-marked text too (a comma inside or outside the style): the one here is kept.
                    out.erase(std::remove_if(out.begin(), out.end(), [&](const Match& o) {
                                  return o.paragraph == m.paragraph && o.tagStart < m.tagEnd && m.tagStart < o.tagEnd;
                              }), out.end());
                    out.push_back(m);
                }
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const Match& a, const Match& b) { return a.paragraph != b.paragraph ? a.paragraph < b.paragraph : a.start < b.start; });
    return out;
}

namespace {
// Takes a tag out of a flattened paragraph: the tag and, when a comma is left before the full stop, the comma becomes
// the stop ("This can’t be right, she thought." -> "This can’t be right.").
void dropTag(Para& p, const Match& m) {
    std::size_t ts = m.tagStart, te = m.tagEnd;
    const std::string& t = p.text;
    if (ts < t.size() && t[ts] == ',') ++ts;
    const bool stopAfter = te < t.size() && (t[te] == '.' || t[te] == '!' || t[te] == '?');
    std::size_t a = unitAt(p, ts), b = unitAt(p, te);
    // The comma that ended the thought (inside a closing quote, or just before the tag).
    std::size_t comma = std::string::npos;
    for (std::size_t k = m.innerEnd; k > m.innerStart; --k)
        if (t[k - 1] == ',') { comma = k - 1; break; }
        else if (t[k - 1] != ' ') break;
    if (comma == std::string::npos && m.tagStart < t.size() && t[m.tagStart] == ',') comma = m.tagStart;
    if (stopAfter && comma != std::string::npos) {
        const std::size_t cu = unitAt(p, comma);
        p.units[cu].s = std::string(1, t[te]);
        ++b;   // the stop after the tag goes
        if (cu >= a && cu < b) a = cu + 1;
    }
    p.units.erase(p.units.begin() + (long)std::min(a, p.units.size()), p.units.begin() + (long)std::min(b, p.units.size()));
}
}  // namespace

std::string apply(const std::string& docJson, const std::vector<Match>& matches, const Apply& a) {
    json d = json::parse(docJson, nullptr, false);
    if (!d.is_object()) return docJson;
    std::vector<json*> paras;
    collectParas(d, paras);
    std::map<int, std::vector<const Match*>> byPara;
    for (const Match& m : matches) byPara[m.paragraph].push_back(&m);
    for (auto& [pi, ms] : byPara) {
        if (pi < 0 || pi >= (int)paras.size()) continue;
        Para p = flatten(*paras[(std::size_t)pi]);
        std::sort(ms.begin(), ms.end(), [](const Match* x, const Match* y) { return x->start > y->start; });   // from the end
        for (const Match* m : ms) {
            if (m->end > p.text.size()) continue;
            if (a.removeTag && m->tagEnd > m->tagStart) dropTag(p, *m);
            const std::size_t us = unitAt(p, m->start), uis = unitAt(p, m->innerStart), uie = unitAt(p, m->innerEnd), ue = unitAt(p, m->end);
            // The mark on the inside.
            for (std::size_t k = uis; k < uie && k < p.units.size(); ++k) {
                json marks = json::array();
                for (const json& mk : p.units[k].marks) {
                    const std::string t = mk.value("type", "");
                    if (t == "inner" || (t == "draft" && a.style == "note")) continue;
                    if (t == "em" && m->innerStart == m->start && m->innerEnd == m->end) continue;   // italics become the style
                    marks.push_back(mk);
                }
                if (a.style == "note") marks.push_back({{"type", "draft"}});
                else marks.insert(marks.begin(), json{{"type", "inner"}, {"attrs", {{"style", a.style}}}});
                p.units[k].marks = marks;
            }
            // The markers.
            if (a.markers != Markers::Keep) {
                auto replaceRange = [&](std::size_t from, std::size_t to, const std::string& with, const json& marks) {
                    p.units.erase(p.units.begin() + (long)from, p.units.begin() + (long)to);
                    std::size_t k = from;
                    for (std::size_t i = 0; i < with.size();) {
                        const std::size_t l = std::min(cpLen((unsigned char)with[i]), with.size() - i);
                        p.units.insert(p.units.begin() + (long)k++, Unit{with.substr(i, l), marks, false});
                        i += l;
                    }
                };
                const json closeMarks = uie > 0 && uie <= p.units.size() && uie > uis ? p.units[uie - 1].marks : json::array();
                const json openMarks = uis < p.units.size() && uie > uis ? p.units[uis].marks : json::array();
                if (ue > uie) replaceRange(uie, ue, a.markers == Markers::Swap ? a.swapClose : std::string(), a.style == "note" ? closeMarks : json::array());
                if (uis > us) replaceRange(us, uis, a.markers == Markers::Swap ? a.swapOpen : std::string(), a.style == "note" ? openMarks : json::array());
            }
        }
        rebuild(p);
    }
    return d.dump();
}

std::string removeTags(const std::string& docJson, const std::vector<Match>& tags) {
    json d = json::parse(docJson, nullptr, false);
    if (!d.is_object()) return docJson;
    std::vector<json*> paras;
    collectParas(d, paras);
    std::map<int, std::vector<const Match*>> byPara;
    for (const Match& m : tags) if (m.tagEnd > m.tagStart) byPara[m.paragraph].push_back(&m);
    for (auto& [pi, ms] : byPara) {
        if (pi < 0 || pi >= (int)paras.size()) continue;
        Para p = flatten(*paras[(std::size_t)pi]);
        std::sort(ms.begin(), ms.end(), [](const Match* x, const Match* y) { return x->tagStart > y->tagStart; });
        for (const Match* m : ms) {
            if (m->tagEnd > p.text.size()) continue;
            dropTag(p, *m);
            // The text changes behind the next (earlier) tag only; offsets before it stay.
        }
        rebuild(p);
    }
    return d.dump();
}

std::string snippet(const Match& m, std::size_t around) {
    const std::string& t = m.text;
    std::size_t a = m.start > around ? m.start - around : 0;
    std::size_t b = std::min(t.size(), std::max(m.end, m.tagEnd) + around);
    while (a > 0 && ((unsigned char)t[a] & 0xC0) == 0x80) --a;
    while (b < t.size() && ((unsigned char)t[b] & 0xC0) == 0x80) ++b;
    std::string s = t.substr(a, b - a);
    for (auto& c : s) if (c == '\n') c = ' ';
    return (a > 0 ? "\xE2\x80\xA6" : "") + s + (b < t.size() ? "\xE2\x80\xA6" : "");
}

std::vector<std::string> notesIn(const std::string& docJson) {
    std::vector<std::string> out;
    json d = json::parse(docJson, nullptr, false);
    if (!d.is_object()) return out;
    std::function<void(const json&)> walk = [&](const json& n) {
        if (!n.is_object()) return;
        if (n.value("type", "") == "paragraph") {
            const bool whole = n.contains("attrs") && n["attrs"].is_object() && n["attrs"].value("style", "") == "draft";
            std::string run;
            bool inRun = false;
            if (n.contains("content") && n["content"].is_array())
                for (const json& c : n["content"]) {
                    if (c.value("type", "") != "text") continue;
                    bool draft = whole;
                    if (c.contains("marks")) for (const json& mk : c["marks"]) draft = draft || mk.value("type", "") == "draft";
                    if (draft) { run += c.value("text", ""); inRun = true; }
                    else if (inRun) { out.push_back(run); run.clear(); inRun = false; }
                }
            if (inRun && !run.empty()) out.push_back(run);
            return;
        }
        if (n.contains("content") && n["content"].is_array()) for (const json& c : n["content"]) walk(c);
    };
    walk(d);
    return out;
}

}  // namespace studio::innertext
