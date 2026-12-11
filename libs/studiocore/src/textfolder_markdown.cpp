// Chapter text as Markdown and back (0.183). See studio/textfolder.hpp.
#include "studio/textfolder.hpp"

#include "studio/document.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <set>

namespace studio::textfolder {

using nlohmann::json;

namespace {

// ------------------------------------------------------------------ marks
struct MarkRef {
    std::string type, attr;   // attr: href, font family or inner style
    bool operator==(const MarkRef&) const = default;
};

int markRank(const std::string& t) {
    static const std::vector<std::string> order = {"link", "font", "inner", "underline", "smallcaps", "sup", "sub", "strike", "strong", "em", "code"};
    auto it = std::find(order.begin(), order.end(), t);
    return it == order.end() ? 99 : int(it - order.begin());
}

std::string openOf(const MarkRef& m) {
    if (m.type == "link") return "[";
    if (m.type == "strong") return "**";
    if (m.type == "em") return "*";
    if (m.type == "strike") return "~~";
    if (m.type == "code") return "`";
    if (m.type == "underline") return "<u>";
    if (m.type == "smallcaps") return "<sc>";
    if (m.type == "sup") return "<sup>";
    if (m.type == "sub") return "<sub>";
    if (m.type == "font") return "<font id=\"" + m.attr + "\">";
    if (m.type == "inner") return "<in s=\"" + m.attr + "\">";
    return {};
}
std::string closeOf(const MarkRef& m) {
    if (m.type == "link") {
        std::string h;
        for (char c : m.attr) { if (c == ')' || c == '\\') h += '\\'; h += c; }
        return "](" + h + ")";
    }
    if (m.type == "underline") return "</u>";
    if (m.type == "smallcaps") return "</sc>";
    if (m.type == "sup") return "</sup>";
    if (m.type == "sub") return "</sub>";
    if (m.type == "font") return "</font>";
    if (m.type == "inner") return "</in>";
    return openOf(m);
}

std::string escapeText(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\' || c == '*' || c == '`' || c == '~' || c == '[' || c == ']' || c == '<') out += '\\';
        out += c;
    }
    return out;
}

std::vector<MarkRef> marksOf(const json& node) {
    std::vector<MarkRef> out;
    if (!node.contains("marks") || !node["marks"].is_array()) return out;
    for (const json& m : node["marks"]) {
        if (!m.is_object()) continue;
        MarkRef r;
        r.type = m.value("type", "");
        const json a = m.value("attrs", json::object());
        if (r.type == "link") r.attr = a.value("href", "");
        else if (r.type == "font") r.attr = a.value("family", "");
        else if (r.type == "inner") r.attr = a.value("style", "");
        if (openOf(r).empty()) continue;
        out.push_back(r);
    }
    std::stable_sort(out.begin(), out.end(), [](const MarkRef& a, const MarkRef& b) { return markRank(a.type) < markRank(b.type); });
    return out;
}

std::string inlineMarkdown(const json& content) {
    std::string out;
    std::vector<MarkRef> open;
    auto setTo = [&](const std::vector<MarkRef>& want) {
        size_t keep = 0;
        while (keep < open.size() && keep < want.size() && open[keep] == want[keep]) ++keep;
        while (open.size() > keep) { out += closeOf(open.back()); open.pop_back(); }
        for (size_t i = keep; i < want.size(); ++i) { out += openOf(want[i]); open.push_back(want[i]); }
    };
    if (content.is_array())
        for (const json& n : content) {
            const std::string t = n.value("type", "");
            if (t == "hard_break") { setTo({}); out += "\\\n"; continue; }
            if (t != "text") continue;
            setTo(marksOf(n));
            out += escapeText(n.value("text", ""));
        }
    setTo({});
    return out;
}

std::string escapeBlockStart(std::string s) {
    if (s.empty()) return s;
    const char c = s[0];
    if (c == '#' || c == '>' || c == '-' || c == '+' || c == '!') return "\\" + s;
    size_t i = 0;
    while (i < s.size() && isdigit((unsigned char)s[i])) ++i;
    if (i > 0 && i < s.size() && (s[i] == '.' || s[i] == ')')) return s.substr(0, i) + "\\" + s.substr(i);
    return s;
}

std::string quoteLines(const std::string& s) {
    std::string out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t e = s.find('\n', pos);
        const std::string line = s.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        out += line.empty() ? ">" : "> " + line;
        if (e == std::string::npos) break;
        out += '\n';
        pos = e + 1;
    }
    return out;
}

// One block of a document as Markdown ("" when it has none).
std::string blockMarkdown(const json& n);

std::string blocksMarkdown(const json& content) {
    std::string out;
    if (!content.is_array()) return out;
    for (const json& b : content) {
        const std::string m = blockMarkdown(b);
        if (m.empty()) continue;
        if (!out.empty()) out += "\n\n";
        out += m;
    }
    return out;
}

std::string blockMarkdown(const json& n) {
    const std::string t = n.value("type", "");
    if (t == "paragraph") return escapeBlockStart(inlineMarkdown(n.value("content", json::array())));
    if (t == "heading") {
        const int level = std::clamp(n.value("attrs", json::object()).value("level", 1), 1, 3);
        return std::string(level, '#') + " " + inlineMarkdown(n.value("content", json::array()));
    }
    if (t == "scene_break") return "* * *";
    if (t == "blockquote") return quoteLines(blocksMarkdown(n.value("content", json::array())));
    if (t == "image") {
        const json a = n.value("attrs", json::object());
        std::string alt = a.value("alt", ""), cap = a.value("caption", "");
        auto clean = [](std::string s) { for (char& c : s) if (c == '\n' || c == ']' || c == '"') c = ' '; return s; };
        return "![" + clean(alt) + "](blob:" + a.value("blob", "") + (cap.empty() ? "" : " \"" + clean(cap) + "\"") + ")";
    }
    if (t == "bullet_list" || t == "ordered_list") {
        std::string out;
        int num = n.value("attrs", json::object()).value("start", 1);
        for (const json& li : n.value("content", json::array())) {
            std::string item;
            for (const json& b : li.value("content", json::array())) {
                const std::string m = blockMarkdown(b);
                if (m.empty()) continue;
                item += item.empty() ? m : "\n" + m;
            }
            // later lines of an item carry on, indented
            std::string shown;
            size_t pos = 0;
            while (pos <= item.size()) {
                size_t e = item.find('\n', pos);
                const std::string line = item.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
                shown += (pos ? "\n    " : "") + line;
                if (e == std::string::npos) break;
                pos = e + 1;
            }
            if (!out.empty()) out += "\n";
            out += (t == "bullet_list" ? std::string("- ") : std::to_string(num++) + ". ") + shown;
        }
        return out;
    }
    return {};
}

// ------------------------------------------------------------------ parsing inline Markdown
struct Tok {
    enum Kind { Text, Toggle, LinkOpen, LinkClose, Break } kind = Text;
    std::string text, type, attr;
};

bool startsWith(const std::string& s, size_t i, const char* lit) { return s.compare(i, std::strlen(lit), lit) == 0; }

std::vector<json> parseInline(const std::string& s) {
    std::vector<Tok> toks;
    std::string cur;
    auto flush = [&] { if (!cur.empty()) { toks.push_back({Tok::Text, cur, "", ""}); cur.clear(); } };
    size_t openLink = std::string::npos;   // index in toks of an unclosed "["
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '\\' && i + 1 < s.size()) {
            if (s[i + 1] == '\n') { flush(); toks.push_back({Tok::Break, "", "", ""}); i += 2; continue; }
            if (ispunct((unsigned char)s[i + 1])) { cur += s[i + 1]; i += 2; continue; }
            cur += c; ++i; continue;
        }
        if (c == '\n') { cur += ' '; ++i; continue; }
        if (c == '*') {
            flush();
            if (startsWith(s, i, "**")) { toks.push_back({Tok::Toggle, "", "strong", ""}); i += 2; }
            else { toks.push_back({Tok::Toggle, "", "em", ""}); ++i; }
            continue;
        }
        if (startsWith(s, i, "~~")) { flush(); toks.push_back({Tok::Toggle, "", "strike", ""}); i += 2; continue; }
        if (c == '`') { flush(); toks.push_back({Tok::Toggle, "", "code", ""}); ++i; continue; }
        if (c == '[') { flush(); openLink = toks.size(); toks.push_back({Tok::LinkOpen, "", "link", ""}); ++i; continue; }
        if (c == ']' && startsWith(s, i, "](") && openLink != std::string::npos) {
            size_t j = i + 2;
            std::string href;
            bool closed = false;
            for (; j < s.size(); ++j) {
                if (s[j] == '\\' && j + 1 < s.size()) { href += s[++j]; continue; }
                if (s[j] == ')') { closed = true; break; }
                href += s[j];
            }
            if (closed) {
                flush();
                toks[openLink].attr = href;
                toks.push_back({Tok::LinkClose, "", "link", ""});
                openLink = std::string::npos;
                i = j + 1;
                continue;
            }
        }
        if (c == '<') {
            struct Tag { const char* lit; const char* type; bool open; };
            static const Tag tags[] = {{"<u>", "underline", true}, {"</u>", "underline", false}, {"<sc>", "smallcaps", true}, {"</sc>", "smallcaps", false},
                                       {"<sup>", "sup", true}, {"</sup>", "sup", false}, {"<sub>", "sub", true}, {"</sub>", "sub", false},
                                       {"</font>", "font", false}, {"</in>", "inner", false}};
            bool hit = false;
            for (const Tag& t : tags)
                if (startsWith(s, i, t.lit)) { flush(); toks.push_back({Tok::Toggle, "", t.type, ""}); i += std::strlen(t.lit); hit = true; break; }
            if (hit) continue;
            for (const char* pre : {"<font id=\"", "<in s=\""}) {
                if (!startsWith(s, i, pre)) continue;
                const size_t from = i + std::strlen(pre), q = s.find("\">", from);
                if (q == std::string::npos) continue;
                flush();
                toks.push_back({Tok::Toggle, "", pre[1] == 'f' ? "font" : "inner", s.substr(from, q - from)});
                i = q + 2;
                hit = true;
                break;
            }
            if (hit) continue;
        }
        cur += c;
        ++i;
    }
    flush();
    // a "[" that never closed was just a bracket
    {
        std::vector<Tok> fixed;
        int open = 0;
        for (const Tok& t : toks) { if (t.kind == Tok::LinkOpen) ++open; if (t.kind == Tok::LinkClose) --open; }
        std::vector<size_t> opens;
        for (size_t i = 0; i < toks.size(); ++i) {
            if (toks[i].kind == Tok::LinkOpen) opens.push_back(i);
            else if (toks[i].kind == Tok::LinkClose && !opens.empty()) opens.pop_back();
        }
        for (size_t i = 0; i < toks.size(); ++i) {
            if (toks[i].kind == Tok::LinkOpen && std::find(opens.begin(), opens.end(), i) != opens.end()) fixed.push_back({Tok::Text, "[", "", ""});
            else fixed.push_back(toks[i]);
        }
        toks = std::move(fixed);
        (void)open;
    }
    std::vector<json> out;
    std::vector<MarkRef> active;
    auto marksJson = [&] {
        std::vector<MarkRef> sorted = active;
        std::stable_sort(sorted.begin(), sorted.end(), [](const MarkRef& a, const MarkRef& b) { return markRank(a.type) < markRank(b.type); });
        json arr = json::array();
        for (const MarkRef& m : sorted) {
            json mk = {{"type", m.type}};
            if (m.type == "link") mk["attrs"] = {{"href", m.attr}};
            if (m.type == "font") mk["attrs"] = {{"family", m.attr}};
            if (m.type == "inner") mk["attrs"] = {{"style", m.attr}};
            arr.push_back(mk);
        }
        return arr;
    };
    auto addText = [&](const std::string& t) {
        json arr = marksJson();
        if (!out.empty() && out.back().value("type", "") == "text" && out.back().value("marks", json::array()) == arr) {
            out.back()["text"] = out.back().value("text", "") + t;
            return;
        }
        json n = {{"type", "text"}, {"text", t}};
        if (!arr.empty()) n["marks"] = arr;
        out.push_back(n);
    };
    for (const Tok& t : toks) {
        if (t.kind == Tok::Text) addText(t.text);
        else if (t.kind == Tok::Break) out.push_back({{"type", "hard_break"}});
        else if (t.kind == Tok::LinkOpen) active.push_back({"link", t.attr});
        else if (t.kind == Tok::LinkClose) { for (size_t i = active.size(); i-- > 0;) if (active[i].type == "link") { active.erase(active.begin() + i); break; } }
        else {   // Toggle
            auto it = std::find_if(active.begin(), active.end(), [&](const MarkRef& m) { return m.type == t.type; });
            if (it != active.end()) active.erase(it);
            else active.push_back({t.type, t.attr});
        }
    }
    return out;
}

// ------------------------------------------------------------------ parsing blocks
struct Block {
    std::string md;    // as it was written, soft line breaks joined
    json node;
    bool keep = false; // node came from the previous document unchanged
};

std::string trimEnd(std::string s) { while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back(); return s; }
std::string joinSoft(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\n' && !(i > 0 && s[i - 1] == '\\')) { out += ' '; continue; }
        out += s[i];
    }
    return out;
}

bool isSceneBreak(const std::string& l) {
    std::string t;
    for (char c : l) if (c != ' ' && c != '\t' && c != '\r') t += c;
    if (t.size() < 3) return false;
    const char c = t[0];
    if (c != '*' && c != '-' && c != '_' && c != '#') return false;
    if (c == '#') return false;
    return std::all_of(t.begin(), t.end(), [&](char x) { return x == c; });
}
bool listMarker(const std::string& l, bool& ordered, int& number, std::string& rest) {
    size_t i = 0;
    while (i < l.size() && l[i] == ' ') ++i;
    if (i > 3) return false;
    if (i + 1 < l.size() && (l[i] == '-' || l[i] == '+' || l[i] == '*') && l[i + 1] == ' ') { ordered = false; rest = l.substr(i + 2); return true; }
    size_t j = i;
    while (j < l.size() && isdigit((unsigned char)l[j])) ++j;
    if (j > i && j + 1 < l.size() && (l[j] == '.' || l[j] == ')') && l[j + 1] == ' ') { ordered = true; number = std::atoi(l.substr(i, j - i).c_str()); rest = l.substr(j + 2); return true; }
    return false;
}

json paragraphNode(const std::string& md) {
    json p = {{"type", "paragraph"}, {"attrs", {{"style", "body"}}}};
    auto c = parseInline(md);
    if (!c.empty()) p["content"] = c;
    return p;
}

std::vector<Block> parseBlocks(const std::vector<std::string>& lines);

std::vector<Block> parseBlocksText(const std::string& text) {
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t e = text.find('\n', pos);
        lines.push_back(trimEnd(text.substr(pos, e == std::string::npos ? std::string::npos : e - pos)));
        if (e == std::string::npos) break;
        pos = e + 1;
    }
    return parseBlocks(lines);
}

std::vector<Block> parseBlocks(const std::vector<std::string>& lines) {
    std::vector<Block> out;
    size_t i = 0;
    while (i < lines.size()) {
        const std::string& l = lines[i];
        if (l.empty()) { ++i; continue; }
        if (isSceneBreak(l) && !(l[0] == '-' && l.size() > 3 && false)) {
            out.push_back({l, {{"type", "scene_break"}}, false});
            ++i;
            continue;
        }
        if (l[0] == '#') {
            size_t n = 0;
            while (n < l.size() && l[n] == '#') ++n;
            if (n <= 6 && n < l.size() && l[n] == ' ') {
                json h = {{"type", "heading"}, {"attrs", {{"level", int(std::min<size_t>(n, 3))}}}};
                auto c = parseInline(l.substr(n + 1));
                if (!c.empty()) h["content"] = c;
                out.push_back({l, h, false});
                ++i;
                continue;
            }
        }
        if (l[0] == '>') {
            std::vector<std::string> inner;
            std::string raw;
            while (i < lines.size() && !lines[i].empty() && lines[i][0] == '>') {
                std::string x = lines[i].substr(1);
                if (!x.empty() && x[0] == ' ') x.erase(0, 1);
                inner.push_back(x);
                raw += (raw.empty() ? "" : "\n") + lines[i];
                ++i;
            }
            json q = {{"type", "blockquote"}, {"content", json::array()}};
            for (Block& b : parseBlocks(inner)) q["content"].push_back(b.node);
            if (q["content"].empty()) q["content"].push_back(paragraphNode(""));
            out.push_back({raw, q, false});
            continue;
        }
        bool ordered = false;
        int number = 1;
        std::string rest;
        if (listMarker(l, ordered, number, rest)) {
            json list = {{"type", ordered ? "ordered_list" : "bullet_list"}, {"content", json::array()}};
            if (ordered && number != 1) list["attrs"] = {{"start", number}};
            std::string raw;
            bool first = true;
            while (i < lines.size() && !lines[i].empty()) {
                bool o2 = false;
                int n2 = 1;
                std::string r2;
                const bool marker = listMarker(lines[i], o2, n2, r2);
                if (!marker && first) break;
                if (marker && o2 != ordered && !first) break;
                raw += (raw.empty() ? "" : "\n") + lines[i];
                if (marker) {
                    list["content"].push_back({{"type", "list_item"}, {"content", json::array({paragraphNode(r2)})}});
                } else {   // a line that carries the item on
                    std::string more = lines[i];
                    size_t k = 0;
                    while (k < more.size() && more[k] == ' ') ++k;
                    json& item = list["content"].back();
                    json& p = item["content"].back();
                    auto c = parseInline(" " + more.substr(k));
                    for (auto& n : c) {
                        if (!p.contains("content")) p["content"] = json::array();
                        p["content"].push_back(n);
                    }
                }
                first = false;
                ++i;
            }
            out.push_back({raw, list, false});
            continue;
        }
        if (startsWith(l, 0, "![") && l.back() == ')') {
            const size_t mid = l.find("](blob:");
            if (mid != std::string::npos) {
                std::string inside = l.substr(mid + 7, l.size() - mid - 8);
                std::string cap;
                const size_t q = inside.find(" \"");
                if (q != std::string::npos && inside.back() == '"') { cap = inside.substr(q + 2, inside.size() - q - 3); inside = inside.substr(0, q); }
                json attrs = {{"blob", inside}, {"alt", l.substr(2, mid - 2)}};
                if (!cap.empty()) attrs["caption"] = cap;
                out.push_back({l, {{"type", "image"}, {"attrs", attrs}}, false});
                ++i;
                continue;
            }
        }
        // a paragraph: lines up to a blank one or the start of another kind of block
        std::string raw;
        while (i < lines.size() && !lines[i].empty()) {
            const std::string& x = lines[i];
            bool o2;
            int n2;
            std::string r2;
            if (!raw.empty() && (x[0] == '#' || x[0] == '>' || isSceneBreak(x) || listMarker(x, o2, n2, r2))) break;
            raw += (raw.empty() ? "" : "\n") + x;
            ++i;
        }
        const std::string md = joinSoft(raw);
        out.push_back({md, paragraphNode(md), false});
    }
    return out;
}

}  // namespace

std::string docToMarkdown(const std::string& docJson) {
    json d = json::parse(docJson.empty() ? doc::emptyDoc() : docJson, nullptr, false);
    if (!d.is_object()) return {};
    return blocksMarkdown(d.value("content", json::array()));
}

std::string markdownToDoc(const std::string& markdown, const std::string& previous) {
    std::vector<Block> fresh = parseBlocksText(markdown);
    // the previous document's blocks, each as it is written
    std::vector<Block> old;
    if (!previous.empty()) {
        const json d = json::parse(previous, nullptr, false);
        if (d.is_object() && d.contains("content") && d["content"].is_array())
            for (const json& n : d["content"]) {
                const std::string md = blockMarkdown(n);
                if (md.empty()) continue;
                old.push_back({md, n, false});
            }
    }
    // line the two up (longest common run of identical blocks), then pair what lies between them in order
    const size_t n = old.size(), m = fresh.size();
    std::vector<int> pairOf(m, -1);
    if (n && m && n * m <= 4000000) {
        std::vector<std::vector<int>> len(n + 1, std::vector<int>(m + 1, 0));
        for (size_t i = n; i-- > 0;)
            for (size_t j = m; j-- > 0;)
                len[i][j] = old[i].md == fresh[j].md ? len[i + 1][j + 1] + 1 : std::max(len[i + 1][j], len[i][j + 1]);
        size_t i = 0, j = 0;
        std::vector<std::pair<size_t, size_t>> same;
        while (i < n && j < m) {
            if (old[i].md == fresh[j].md) { same.push_back({i, j}); ++i; ++j; }
            else if (len[i + 1][j] >= len[i][j + 1]) ++i;
            else ++j;
        }
        for (auto [a, b] : same) pairOf[b] = int(a);
        // between two matches: the same number of old and new blocks stand for each other (an edit)
        size_t pa = 0, pb = 0;
        same.push_back({n, m});
        for (auto [a, b] : same) {
            if (a - pa == b - pb)
                for (size_t k = 0; k < a - pa; ++k)
                    if (pairOf[pb + k] < 0) pairOf[pb + k] = -2 - int(pa + k);   // -2 - old index: edited, takes its style
            pa = a + 1;
            pb = b + 1;
        }
    }
    json content = json::array();
    for (size_t j = 0; j < m; ++j) {
        json node = fresh[j].node;
        if (pairOf[j] >= 0) node = old[pairOf[j]].node;
        else if (pairOf[j] <= -2) {
            const json& was = old[-2 - pairOf[j]].node;
            if (was.value("type", "") == node.value("type", "") && was.contains("attrs") && (node["type"] == "paragraph")) node["attrs"] = was["attrs"];
        }
        content.push_back(node);
    }
    if (content.empty()) return doc::emptyDoc();
    return json({{"type", "doc"}, {"content", content}}).dump();
}

}  // namespace studio::textfolder
