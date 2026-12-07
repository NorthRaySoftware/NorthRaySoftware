#include "studio/quotes.hpp"

#include <algorithm>
#include <random>

#include <nlohmann/json.hpp>

#include "studio/bible_export.hpp"

namespace studio::quotes {

using nlohmann::json;

std::string newQuoteId() {
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 12; ++i) out += hex[rng() % 16];
    return out;
}

bool validMode(const std::string& m) { return m.empty() || m == "chosen-else-auto" || m == "fill" || m == "auto" || m == "chosen"; }

const char* modeLabel(const std::string& m) {
    if (m.empty()) return "As the world does";
    if (m == "chosen-else-auto") return "Chosen quotes if there are any, else automatic";
    if (m == "fill") return "Chosen quotes first, then automatic ones";
    if (m == "auto") return "Automatic only";
    if (m == "chosen") return "Chosen quotes only";
    return "As the world does";
}

std::string tidy(const std::string& text) {
    std::string out;
    bool space = false;
    for (unsigned char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { space = !out.empty(); continue; }
        if (space) out += ' ';
        space = false;
        out += (char)c;
    }
    return out;
}

Set load(const Library& lib, const Id& entry) {
    Set s;
    const json j = json::parse(lib.setting("quotes:" + entry), nullptr, false);
    if (!j.is_object()) return s;
    if (j.contains("mode") && j["mode"].is_string() && validMode(j["mode"].get<std::string>())) s.mode = j["mode"].get<std::string>();
    if (j.contains("items") && j["items"].is_array())
        for (const auto& x : j["items"]) {
            if (!x.is_object()) continue;
            Quote q;
            q.id = x.value("id", std::string());
            q.node = x.value("node", std::string());
            q.text = tidy(x.value("text", std::string()));
            q.trimStart = std::clamp(x.value("ts", 0), 0, 200);
            q.trimEnd = std::clamp(x.value("te", 0), 0, 200);
            if (q.text.empty() || q.node.empty()) continue;
            if (q.id.empty()) q.id = newQuoteId();
            s.items.push_back(std::move(q));
            if (s.items.size() >= 200) break;
        }
    return s;
}

bool save(Library& lib, const Id& entry, const Set& set) {
    if (set.empty()) return lib.setSetting("quotes:" + entry, "");
    json j = json::object();
    if (!set.mode.empty()) j["mode"] = set.mode;
    json items = json::array();
    for (const Quote& q : set.items) {
        json o = {{"id", q.id}, {"node", q.node}, {"text", q.text}};
        if (q.trimStart) o["ts"] = q.trimStart;
        if (q.trimEnd) o["te"] = q.trimEnd;
        items.push_back(std::move(o));
    }
    j["items"] = std::move(items);
    return lib.setSetting("quotes:" + entry, j.dump());
}

namespace {

std::vector<std::string> wordsOf(const std::string& t) {
    std::vector<std::string> w;
    std::string cur;
    for (char c : t) {
        if (c == ' ') { if (!cur.empty()) w.push_back(cur); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) w.push_back(cur);
    return w;
}

std::string joinWords(const std::vector<std::string>& w, size_t from, size_t to) {
    std::string out;
    for (size_t i = from; i < to && i < w.size(); ++i) out += (out.empty() ? "" : " ") + w[i];
    return out;
}

}  // namespace

Resolved resolve(const std::string& quotable, const Quote& q) {
    Resolved r;
    const std::string chapter = tidy(quotable);
    std::string found;
    size_t at = chapter.find(q.text);
    if (at != std::string::npos) { found = q.text; r.state = State::Ok; }
    else {
        // The words changed: look for its first and last few words, and take what is now between them.
        const auto w = wordsOf(q.text);
        for (size_t k = std::min<size_t>(4, w.size() / 2); k >= 2 && r.state == State::Gone; --k) {
            const std::string head = joinWords(w, 0, k), tail = joinWords(w, w.size() - k, w.size());
            const size_t h = chapter.find(head);
            if (h == std::string::npos || chapter.find(head, h + 1) != std::string::npos) continue;
            const size_t t = chapter.find(tail, h);
            if (t == std::string::npos) continue;
            const size_t end = t + tail.size();
            if (end - h <= q.text.size() * 2 + 200) { found = chapter.substr(h, end - h); r.state = State::Moved; }
        }
    }
    if (r.state == State::Gone) return r;
    r.full = found;
    auto w = wordsOf(found);
    const size_t a = std::min<size_t>((size_t)q.trimStart, w.size());
    const size_t b = std::min<size_t>((size_t)q.trimEnd, w.size() - a);
    r.text = joinWords(w, a, w.size() - b);
    if (r.text.empty()) { r.state = State::Gone; }
    return r;
}

bool add(Library& lib, const Id& entry, const Id& node, const std::string& selection, std::string& err) {
    const ManuscriptNode* n = lib.node(node);
    if (!n || n->deleted) { err = "That chapter isn't there any more."; return false; }
    const std::string text = tidy(selection);
    if (text.empty()) { err = "Nothing is selected."; return false; }
    if (text.size() > 2000) { err = "That is a long passage for a quote. Choose a few sentences."; return false; }
    Quote q;
    q.node = node;
    q.text = text;
    if (resolve(bible::quotableText(lib.nodeContent(node), n->title), q).state != State::Ok) {
        err = "Those words aren't all the story's own text (a heading, a scene break, a date line or a note is in the selection). Choose words from the paragraphs only.";
        return false;
    }
    Set s = load(lib, entry);
    for (const Quote& x : s.items)
        if (x.node == node && x.text == text) return true;   // already chosen
    q.id = newQuoteId();
    s.items.push_back(std::move(q));
    return save(lib, entry, s);
}

}  // namespace studio::quotes
