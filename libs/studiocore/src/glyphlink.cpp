#include "studio/glyphlink.hpp"

#include "studio/headers.hpp"
#include "studio/typeset.hpp"
#include "internal.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace studio::glyphlink {

using nlohmann::json;

namespace {
// Every code point of `s` that's in `codes`.
void collect(const std::string& s, const std::set<std::uint32_t>& codes, std::set<std::uint32_t>& out) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char b = (unsigned char)s[i];
        size_t n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 1;
        if (i + n > s.size()) n = 1;
        std::uint32_t cp = b;
        if (n == 2) cp = ((b & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu);
        else if (n == 3) cp = ((b & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3Fu);
        else if (n == 4) cp = ((b & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) | ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3Fu);
        if (n > 1 && codes.count(cp)) out.insert(cp);
        i += n;
    }
}
// A typed symbol, not a picture or one of the app's drawn ones.
bool typed(const std::string& s) { return !s.empty() && s.rfind("blob:", 0) != 0 && s.rfind("icon:", 0) != 0; }

std::string readDisk(const std::string& path) {
    std::ifstream in(detail::u8path(path), std::ios::binary);
    if (!in) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
}  // namespace

std::set<std::uint32_t> usedIn(const Library& lib, const Id& bookId, const std::set<std::uint32_t>& codes) {
    std::set<std::uint32_t> out;
    const Book* b = lib.book(bookId);
    if (!b || codes.empty()) return out;
    for (const ManuscriptNode* n : lib.manuscriptOf(bookId)) {
        collect(n->title, codes, out);
        collect(lib.nodeContent(n->id), codes, out);
    }
    for (const Entry* e : b->worldId.empty() ? lib.entriesOf({}, b->id) : lib.entriesOf(b->worldId)) {
        if (typed(e->symbol)) collect(e->symbol, codes, out);
        if (typed(e->breakMark)) collect(e->breakMark, codes, out);
    }
    collect(typeset::designFromJson(lib.setting("typeset:" + bookId)).sceneBreak, codes, out);
    const headers::BookHeaders hb = headers::read(lib, bookId);
    collect(hb.chapters.symbol, codes, out);
    collect(hb.parts.symbol, codes, out);
    for (const auto& [id, h] : hb.nodes) collect(h.symbol, codes, out);
    return out;
}

BookCopies copiesOf(const Library& lib, const Id& bookId) {
    BookCopies c;
    const json j = json::parse(lib.setting("glyph:" + bookId), nullptr, false);
    if (!j.is_object() || !j.contains("sets") || !j["sets"].is_array()) return c;
    for (const json& s : j["sets"]) {
        if (!s.is_object()) continue;
        Copy k;
        k.font = s.value("font", "");
        k.name = s.value("name", "");
        k.blob = s.value("blob", "");
        k.kept = s.value("kept", false);
        k.missing = s.value("missing", false);
        if (k.font.empty() || k.font.find_first_of("/\\") != std::string::npos || k.blob.size() != 64) continue;
        if (s.contains("chars") && s["chars"].is_array())
            for (const json& ch : s["chars"])
                if (ch.is_array() && ch.size() >= 1 && ch[0].is_number_unsigned())
                    k.chars.push_back({ch[0].get<std::uint32_t>(), ch.size() > 1 && ch[1].is_string() ? ch[1].get<std::string>() : std::string(),
                                       ch.size() > 2 && ch[2].is_string() ? ch[2].get<std::string>() : std::string()});
        c.sets[k.font] = std::move(k);
    }
    return c;
}

void saveCopies(Library& lib, const Id& bookId, const BookCopies& c) {
    json a = json::array();
    for (const auto& [font, k] : c.sets) {
        json chars = json::array();
        for (const Char& ch : k.chars) chars.push_back(json::array({ch.code, ch.name, ch.description}));
        json o = {{"font", k.font}, {"name", k.name}, {"blob", k.blob}, {"chars", chars}};
        if (k.kept) o["kept"] = true;
        if (k.missing) o["missing"] = true;
        a.push_back(o);
    }
    if (a.empty()) lib.setSetting("glyph:" + bookId, "");
    else lib.setSetting("glyph:" + bookId, json{{"sets", a}}.dump());
}

SyncResult sync(Library& lib, const std::vector<Set>& sets, const std::vector<Request>& requests,
                const std::function<std::string(const std::string& path)>& readFile) {
    SyncResult r;
    const auto read = readFile ? readFile : std::function<std::string(const std::string&)>(readDisk);
    std::map<std::string, const Set*> byFont;
    std::map<std::uint32_t, std::string> codeFont;   // the first set has a code shared by two, as in print
    for (const Set& s : sets) {
        byFont.emplace(s.font, &s);
        for (const Char& c : s.chars) codeFont.emplace(c.code, s.font);
    }
    // Each set's font stored once per sync: its hash in the library's file store.
    std::map<std::string, std::string> stored;
    auto blobOf = [&](const Set& s) -> std::string {
        if (auto it = stored.find(s.font); it != stored.end()) return it->second;
        const std::string bytes = read(s.path);
        const std::string h = bytes.empty() ? std::string() : lib.storeBlob(bytes);
        stored[s.font] = h;
        return h;
    };
    auto copyFrom = [&](const Set& s, const std::string& blob) {
        Copy k;
        k.font = s.font;
        k.name = s.name;
        k.blob = blob;
        k.chars = s.chars;
        return k;
    };
    // Requests first: a book keeping its copy keeps the one it has (Glyph sends them before it saves a change).
    for (const Request& q : requests) {
        if (!lib.book(q.book)) continue;
        BookCopies c = copiesOf(lib, q.book);
        auto it = c.sets.find(q.font);
        if (it != c.sets.end()) {
            if (it->second.kept == q.keep) continue;
            it->second.kept = q.keep;
        } else {
            if (!q.keep) continue;
            const auto s = byFont.find(q.font);
            if (s == byFont.end()) continue;
            const std::string blob = blobOf(*s->second);
            if (blob.empty()) continue;
            Copy k = copyFrom(*s->second, blob);
            k.kept = true;
            c.sets[q.font] = std::move(k);
        }
        saveCopies(lib, q.book, c);
        r.changed = true;
    }
    // Every book.
    for (const Book& b : lib.books()) {
        if (b.deleted) continue;
        BookCopies c = copiesOf(lib, b.id);
        std::set<std::uint32_t> codes;
        for (const auto& [code, font] : codeFont) codes.insert(code);
        std::map<std::uint32_t, std::string> fontOf = codeFont;
        for (const auto& [font, k] : c.sets)
            for (const Char& ch : k.chars) { codes.insert(ch.code); fontOf.emplace(ch.code, font); }
        if (codes.empty()) continue;
        const std::set<std::uint32_t> used = usedIn(lib, b.id, codes);
        std::map<std::string, std::vector<std::uint32_t>> byUse;
        for (std::uint32_t code : used) byUse[fontOf[code]].push_back(code);
        bool mine = false;
        for (const auto& [font, list] : byUse) {
            auto it = c.sets.find(font);
            const auto s = byFont.find(font);
            if (s != byFont.end()) {
                if (it != c.sets.end() && it->second.missing) { it->second.missing = false; mine = true; }
                if (it != c.sets.end() && it->second.kept) continue;
                const std::string blob = blobOf(*s->second);
                if (blob.empty()) continue;
                if (it == c.sets.end()) { c.sets[font] = copyFrom(*s->second, blob); mine = true; }
                else if (it->second.blob != blob || it->second.name != s->second->name || !(it->second.chars == s->second->chars)) {
                    const bool kept = it->second.kept;
                    it->second = copyFrom(*s->second, blob);
                    it->second.kept = kept;
                    mine = true;
                }
            } else if (it != c.sets.end() && !it->second.missing) {
                it->second.missing = true;
                r.newlyMissing.push_back({b.id, it->second.name});
                mine = true;
            }
        }
        // A copy no longer used and not kept is let go.
        for (auto it = c.sets.begin(); it != c.sets.end();) {
            if (!byUse.count(it->first) && !it->second.kept) { it = c.sets.erase(it); mine = true; }
            else ++it;
        }
        if (mine) { saveCopies(lib, b.id, c); r.changed = true; }
        if (byUse.empty() && c.sets.empty()) continue;
        BookUse u;
        u.id = b.id;
        u.title = b.title;
        u.world = b.worldId;
        u.published = b.status == BookStatus::Published;
        for (const auto& [font, list] : byUse) for (std::uint32_t code : list) u.uses.push_back({font, code});
        for (const auto& [font, k] : c.sets) if (k.kept) u.kept.push_back(font);
        r.books.push_back(std::move(u));
    }
    return r;
}

BookSymbols symbolsFor(const Library& lib, const Id& bookId, const std::vector<Set>& sets) {
    BookSymbols s;
    const BookCopies c = copiesOf(lib, bookId);
    for (const auto& [font, k] : c.sets) {
        const std::string path = lib.blobPath(k.blob);
        s.fonts.push_back(path);
        for (const Char& ch : k.chars) s.chars.emplace(ch.code, BookSymbols::Info{path, ch.name, ch.description});
    }
    for (const Set& st : sets) {
        if (c.sets.count(st.font)) continue;
        s.fonts.push_back(st.path);
        for (const Char& ch : st.chars) s.chars.emplace(ch.code, BookSymbols::Info{st.path, ch.name, ch.description});
    }
    return s;
}

std::vector<const Set*> setsFor(const std::vector<Set>& sets, const std::string& world, bool others) {
    std::vector<const Set*> out;
    for (const Set& s : sets) if (!world.empty() && s.world == world) out.push_back(&s);
    for (const Set& s : sets) if (s.world.empty()) out.push_back(&s);
    if (others)
        for (const Set& s : sets) if (!s.world.empty() && s.world != world) out.push_back(&s);
    return out;
}

std::string shortName(const std::string& name) {
    std::string out;
    bool dash = false;
    for (unsigned char c : name) {
        if (std::isalnum(c)) {
            if (dash && !out.empty()) out += '-';
            out += (char)std::tolower(c);
            dash = false;
        } else if (c >= 0x80) {   // letters beyond ASCII kept as they are
            if (dash && !out.empty()) out += '-';
            out += (char)c;
            dash = false;
        } else dash = true;
    }
    return out;
}

}  // namespace studio::glyphlink
