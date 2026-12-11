// A world kept as a folder of plain text files (0.183). See studio/textfolder.hpp.
#include "studio/textfolder.hpp"

#include "studio/bible_markdown.hpp"
#include "studio/conlang.hpp"
#include "studio/document.hpp"
#include "studio/entry_paste.hpp"
#include "studio/planning.hpp"
#include "studio/review.hpp"
#include "studio/sync.hpp"
#include "studio/worldmaps.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace studio::textfolder {

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

fs::path u8p(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string u8s(const fs::path& p) { const std::u8string u = p.u8string(); return std::string(u.begin(), u.end()); }
std::string gen(const fs::path& p) { const std::u8string u = p.generic_u8string(); return std::string(u.begin(), u.end()); }

std::string trim(std::string s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// A name safe as a file or folder name on Windows.
std::string safeName(const std::string& s, const std::string& fallback) {
    std::string out;
    for (unsigned char c : s) {
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') { if (!out.empty() && out.back() != ' ') out += ' '; continue; }
        out += char(c);
    }
    out = trim(out);
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    // keep it short, without cutting a UTF-8 character in half
    if (out.size() > 60) {
        size_t cut = 60;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out = trim(out.substr(0, cut));
    }
    static const std::set<std::string> reserved = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "lpt1", "lpt2", "lpt3"};
    std::string low = out;
    std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return char(tolower(c)); });
    if (out.empty() || reserved.count(low)) return fallback;
    return out;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(tolower(c)); });
    return s;
}

std::string normaliseText(std::string s) {
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) s.erase(0, 3);
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') { if (i + 1 < s.size() && s[i + 1] == '\n') continue; out += '\n'; continue; }
        out += s[i];
    }
    return out;
}

std::string hashOf(const std::string& s) { return sync::sha1Hex(s); }

fs::path pathOf(const std::string& folder, const std::string& rel) { return u8p(folder) / u8p(rel); }

bool readText(const std::string& folder, const std::string& rel, std::string& out) {
    std::ifstream f(pathOf(folder, rel), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = normaliseText(ss.str());
    return true;
}

bool writeText(const std::string& folder, const std::string& rel, const std::string& text) {
    std::error_code ec;
    const fs::path p = pathOf(folder, rel);
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = u8p(u8s(p) + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {   // some systems won't replace a file by renaming
        fs::remove(p, ec);
        ec.clear();
        fs::rename(tmp, p, ec);
    }
    return !ec;
}

void removeFile(const std::string& folder, const std::string& rel) {
    std::error_code ec;
    fs::remove(pathOf(folder, rel), ec);
}

// ------------------------------------------------------------------ chapter files
std::string oneLine(const std::string& s) { std::string o = s; for (char& c : o) if (c == '\n' || c == '\r') c = ' '; return trim(o); }

const char* kKindWords[] = {"chapter", "scene"};

}  // namespace

std::string chapterFile(const Library& lib, const ManuscriptNode& n, const std::string& partTitle, const std::string& parentTitle) {
    std::string out = "---\n";
    out += "title: " + oneLine(n.title) + "\n";
    out += std::string("kind: ") + (n.kind == NodeKind::Scene ? kKindWords[1] : kKindWords[0]) + "\n";
    out += std::string("status: ") + toString(n.status) + "\n";
    if (n.matter == 1) out += "matter: front\n";
    if (n.matter == 2) out += "matter: back\n";
    if (!partTitle.empty()) out += "part: " + oneLine(partTitle) + "\n";
    if (n.kind == NodeKind::Scene && !parentTitle.empty()) out += "in: " + oneLine(parentTitle) + "\n";
    if (!trim(n.synopsis).empty()) {
        std::string s = trim(n.synopsis), shown;
        for (char c : s) { if (c == '\r') continue; shown += c; if (c == '\n') shown += "  "; }
        out += "summary: " + shown + "\n";
    }
    out += "id: " + n.id + "\n---\n\n";
    const std::string body = docToMarkdown(lib.nodeContent(n.id));
    out += body;
    if (!body.empty()) out += "\n";
    return out;
}

bool splitChapterFile(const std::string& text, FileHead& head, std::string& body) {
    head = {};
    const std::string t = normaliseText(text);
    if (t.compare(0, 4, "---\n") != 0) { body = t; return false; }
    size_t end = t.find("\n---\n", 3);
    size_t afterEnd = end == std::string::npos ? std::string::npos : end + 5;
    if (end == std::string::npos && t.size() >= 7 && t.compare(t.size() - 4, 4, "\n---") == 0) { end = t.size() - 4; afterEnd = t.size(); }
    if (end == std::string::npos) { body = t; return false; }
    const std::string block = t.substr(4, end - 4);
    body = afterEnd >= t.size() ? std::string() : t.substr(afterEnd);
    while (!body.empty() && body.front() == '\n') body.erase(0, 1);
    std::string key;
    std::string* target = nullptr;
    std::istringstream ss(block);
    std::string line;
    while (std::getline(ss, line)) {
        if (line.compare(0, 2, "  ") == 0 && target) { *target += "\n" + line.substr(2); continue; }
        const size_t c = line.find(':');
        if (c == std::string::npos) { target = nullptr; continue; }
        key = lower(trim(line.substr(0, c)));
        const std::string v = trim(line.substr(c + 1));
        target = nullptr;
        if (key == "title") target = &head.title;
        else if (key == "kind") target = &head.kind;
        else if (key == "status") target = &head.status;
        else if (key == "part") target = &head.part;
        else if (key == "summary" || key == "synopsis") target = &head.summary;
        else if (key == "id") { target = &head.id; head.hasId = true; }
        else if (key == "in") target = &head.in;
        if (target) *target = v;
    }
    return true;
}

// ------------------------------------------------------------------ rendering
namespace {

std::string kindFile(const std::string& kind) {
    static const std::map<std::string, std::string> names = {{"character", "Characters"}, {"race", "Races"}, {"creature", "Creatures"}, {"place", "Places"},
        {"realm", "Realms"}, {"group", "Groups"}, {"thing", "Things"}, {"lore", "Lore"}, {"magic", "Magic"}, {"event", "Events"}};
    auto it = names.find(kind);
    if (it != names.end()) return it->second;
    std::string s = safeName(kind, "Other");
    if (!s.empty()) s[0] = char(toupper((unsigned char)s[0]));
    return s;
}

std::vector<const Book*> worldBooks(const Library& lib, const Id& world) {
    std::vector<const Book*> out;
    for (const Book* b : lib.liveBooks()) if (b->worldId == world) out.push_back(b);
    return out;
}

std::string languagesKey(const Id& world) { return "conlangs:world:" + world; }

}  // namespace

std::string readmeText(const Library& lib, const Id& world) {
    const World* w = lib.world(world);
    std::string s = "# " + (w ? w->name : std::string("World")) + "\n\n";
    s += "This folder holds the world as plain text files. It is kept in step with the Writing Studio: a change made in\n";
    s += "either place shows up in the other a few seconds later.\n\n";
    s += "- **Each book has a folder.** A file in it is a chapter or a scene, numbered in reading order. At the top of each\n";
    s += "  file, between the two `---` lines, are its title, kind, status, summary and an `id`. Keep the `id` line: it is how\n";
    s += "  the file is matched with its chapter when a title or a number changes. The text follows as Markdown: `#` headings,\n";
    s += "  `*emphasis*`, `**strong**`, `* * *` for a scene break, `> ` for a quotation.\n";
    s += "- **A new file in a book's folder becomes a new chapter.** Give it a `title:` line, or it takes the file's name.\n";
    s += "- **`Plan.md`** in each book's folder is the plan: the outline with its beats, threads and set-ups.\n";
    s += "- **`Comments.md`** holds the comments on the book's text, each with the words it is about.\n";
    s += "- **`Bible/`** has the world's pages, one file for each kind (characters, places...). Each page starts with a `#` heading\n";
    s += "  and keeps to the layout it was written in. Pictures are in `Bible/pictures`.\n";
    s += "- **`Languages/`** has each language: its sounds, spellings and word list.\n";
    s += "- **`Maps.md`** lists the maps, their scales and the places labelled on them. It is not read back.\n\n";
    s += "If the same file has been changed in both places before they meet, the Studio's version is kept and the other is saved\n";
    s += "beside it with \"(changed outside)\" in its name. Deleting a file does not delete a chapter or page; delete it in the Studio.\n";
    return s;
}

std::vector<Unit> render(const Library& lib, const Id& world) {
    std::vector<Unit> out;
    out.push_back({"readme", "README.md", readmeText(lib, world), true, {}});

    // books
    std::set<std::string> usedFolders;
    for (const Book* b : worldBooks(lib, world)) {
        std::string folder = safeName(b->title, "Book"), base = folder;
        for (int i = 2; usedFolders.count(lower(folder)); ++i) folder = base + " (" + std::to_string(i) + ")";
        usedFolders.insert(lower(folder));
        std::string part, chapter;
        int index = 0;
        const auto nodes = lib.manuscriptOf(b->id);
        int total = 0;
        for (const ManuscriptNode* n : nodes) if (n->kind != NodeKind::Part) ++total;
        const int width = std::max(3, int(std::to_string(total).size()));
        for (const ManuscriptNode* n : nodes) {
            if (n->kind == NodeKind::Part) { part = n->title; chapter.clear(); continue; }
            if (n->kind == NodeKind::Chapter) chapter = n->title;
            ++index;
            std::string num = std::to_string(index);
            num = std::string(width - num.size(), '0') + num;
            Unit u;
            u.key = "node:" + n->id;
            u.path = folder + "/" + num + " " + safeName(n->title, n->kind == NodeKind::Scene ? "Scene" : "Chapter") + ".md";
            u.text = chapterFile(lib, *n, n->parentId.empty() ? std::string() : part, n->kind == NodeKind::Scene ? chapter : std::string());
            out.push_back(u);
        }
        out.push_back({"plan:" + b->id, folder + "/Plan.md", plan::planningMarkdown(lib, b->id, plan::structureScope(lib, b->id)), false, {}});
        out.push_back({"comments:" + b->id, folder + "/Comments.md", review::commentsText(lib, b->id), false, {}});
    }

    // the bible, a file for each kind
    {
        std::map<std::string, Time> kinds;
        for (const Entry* e : lib.entriesOf(world)) kinds[e->kind] = std::max(kinds[e->kind], e->modified);
        std::set<std::string> usedNames;
        for (const auto& [kind, when] : kinds) {
            paste::MarkdownOptions o;
            o.kinds = {kind};
            o.exportedAt = when ? when : 1;
            o.picturesFolder = "pictures";
            const paste::MarkdownExport ex = paste::exportMarkdown(lib, world, Id{}, o);
            if (ex.entries == 0) continue;
            std::string name = kindFile(kind), base = name;
            for (int i = 2; usedNames.count(lower(name)); ++i) name = base + " " + std::to_string(i);
            usedNames.insert(lower(name));
            Unit u;
            u.key = "bible:" + kind;
            u.path = "Bible/" + name + ".md";
            u.text = ex.text;
            for (const auto& [blob, rel] : ex.pictures) u.pictures.push_back({blob, "Bible/" + rel});
            out.push_back(u);
        }
    }

    // languages
    {
        const std::string raw = lib.setting(languagesKey(world));
        std::set<std::string> used;
        for (const conlang::Language& l : conlang::fromJson(raw)) {
            std::string name = safeName(l.name, "Language"), base = name;
            for (int i = 2; used.count(lower(name)); ++i) name = base + " " + std::to_string(i);
            used.insert(lower(name));
            out.push_back({"lang:" + l.id, "Languages/" + name + ".md", conlang::exportMarkdown(l), false, {}});
        }
    }

    // maps
    {
        const auto maps = worldmaps::load(lib, worldmaps::scopeOf(world, Id{}));
        if (!maps.empty()) {
            std::string t = "# Maps\n\n";
            for (const auto& m : maps) {
                t += "## " + m.name + "\n\n";
                if (m.size > 0) { std::ostringstream s; s << m.size; t += "Scale: " + s.str() + " " + m.unit + " across\n\n"; }
                std::vector<std::string> places;
                for (const auto& l : m.labels) if (!l.text.empty()) places.push_back(l.text);
                if (!places.empty()) {
                    t += "Labelled:\n";
                    for (const auto& p : places) t += "- " + oneLine(p) + "\n";
                    t += "\n";
                }
            }
            out.push_back({"maps", "Maps.md", t, true, {}});
        }
    }
    return out;
}

// ------------------------------------------------------------------ reading a file back
namespace {

bool applyUnit(Library& lib, const Id& world, const std::string& folder, const Unit& u, const std::string& diskText, Result& res) {
    const std::string kind = u.key.substr(0, u.key.find(':'));
    const std::string arg = u.key.find(':') == std::string::npos ? std::string() : u.key.substr(u.key.find(':') + 1);
    if (kind == "node") {
        const ManuscriptNode* cur = lib.node(arg);
        if (!cur) return false;
        FileHead head;
        std::string body;
        const bool hasHead = splitChapterFile(diskText, head, body);
        ManuscriptNode n = *cur;
        bool changed = false;
        if (hasHead) {
            if (!trim(head.title).empty() && head.title != n.title) { n.title = head.title; changed = true; }
            if (auto st = nodeStatusFrom(lower(trim(head.status))); st && *st != n.status) { n.status = *st; changed = true; }
            if (trim(head.summary) != trim(n.synopsis)) { n.synopsis = head.summary; changed = true; }
        }
        if (changed && !lib.updateNode(n)) { res.notes.push_back(u.path + ": couldn't save the header (" + lib.lastError() + ")"); return false; }
        const std::string old = lib.nodeContent(arg);
        if (trim(docToMarkdown(old)) != trim(body)) {
            if (!lib.restoreNodeText(arg, markdownToDoc(body, old))) { res.notes.push_back(u.path + ": couldn't save the text (" + lib.lastError() + ")"); return false; }
            changed = true;
        }
        if (changed) res.nodesRead.push_back(arg);
        return true;
    }
    if (kind == "plan") {
        if (trim(diskText).empty()) return true;
        plan::PlanningImport out;
        if (!plan::importPlanning(lib, arg, plan::structureScope(lib, arg), diskText, out)) { res.notes.push_back(u.path + ": the plan couldn't be read"); return false; }
        return true;
    }
    if (kind == "comments") {
        if (trim(diskText).empty()) return true;
        review::CommentsImport out;
        if (!review::importCommentsText(lib, arg, diskText, out, false)) { res.notes.push_back(u.path + ": the comments couldn't be read"); return false; }
        for (const std::string& n : out.notFound) res.notes.push_back(u.path + ": " + n);
        return true;
    }
    if (kind == "bible") {
        if (!paste::isMarkdownExport(diskText)) { res.notes.push_back(u.path + ": the page layout at the top is missing, so it wasn't read"); return false; }
        std::vector<Id> order;
        for (const Book* b : worldBooks(lib, world)) order.push_back(b->id);
        paste::Import out;
        const fs::path base = u8p(folder) / u8p(u.path).parent_path();
        if (!paste::importPages(lib, world, Id{}, paste::exportPages(diskText), order, out, false, u8s(base))) {
            res.notes.push_back(u.path + ": the pages couldn't all be read");
            return false;
        }
        for (const std::string& s : out.unread) res.notes.push_back(u.path + ": " + s);
        return true;
    }
    if (kind == "lang") {
        std::vector<conlang::Language> langs = conlang::fromJson(lib.setting(languagesKey(world)));
        auto it = std::find_if(langs.begin(), langs.end(), [&](const conlang::Language& l) { return l.id == arg; });
        if (it == langs.end()) return false;
        std::vector<conlang::Language> got;
        std::string err;
        if (!conlang::importFile("language.md", diskText, got, err) || got.empty()) { res.notes.push_back(u.path + ": the language couldn't be read" + (err.empty() ? "" : " (" + err + ")")); return false; }
        *it = conlang::replaceParts(*it, got.front());
        return lib.setSetting(languagesKey(world), conlang::toJson(langs));
    }
    return true;   // the README and maps are never read back
}

struct UnitState {
    std::string path, rb, fb;
};
using StateMap = std::map<std::string, UnitState>;

std::string stateKey(const Id& world) { return "textfolder:" + world; }

StateMap loadState(const Library& lib, const Id& world) {
    StateMap out;
    const json j = json::parse(lib.setting(stateKey(world)), nullptr, false);
    if (!j.is_object() || !j.contains("units") || !j["units"].is_object()) return out;
    for (auto it = j["units"].begin(); it != j["units"].end(); ++it)
        if (it.value().is_object()) out[it.key()] = {it.value().value("path", ""), it.value().value("rb", ""), it.value().value("fb", "")};
    return out;
}

void saveState(Library& lib, const Id& world, const StateMap& s) {
    json u = json::object();
    for (const auto& [k, v] : s) u[k] = {{"path", v.path}, {"rb", v.rb}, {"fb", v.fb}};
    lib.setSetting(stateKey(world), json({{"units", u}}).dump());
}

// "name (changed outside).md", not taken
std::string sideName(const std::string& folder, const std::string& rel) {
    const fs::path p = u8p(rel);
    const std::string stem = u8s(p.stem()), ext = u8s(p.extension());
    const std::string dir = gen(p.parent_path());
    for (int i = 1;; ++i) {
        std::string name = stem + " (changed outside" + (i > 1 ? " " + std::to_string(i) : "") + ")" + ext;
        const std::string cand = dir.empty() ? name : dir + "/" + name;
        std::error_code ec;
        if (!fs::exists(pathOf(folder, cand), ec)) return cand;
    }
}

bool isSideFile(const std::string& name) { return name.find("(changed outside") != std::string::npos; }

}  // namespace

std::vector<std::string> knownPaths(const Library& lib, const Id& world) {
    std::vector<std::string> out;
    for (const auto& [k, v] : loadState(lib, world)) out.push_back(v.path);
    return out;
}

Result sync(Library& lib, const Id& world, const std::string& folder) {
    Result res;
    if (folder.empty() || !lib.world(world)) { res.error = "No folder chosen."; return res; }
    std::error_code ec;
    fs::create_directories(u8p(folder), ec);
    if (ec || !fs::is_directory(u8p(folder), ec)) { res.error = "The folder can't be used: " + ec.message(); return res; }

    StateMap state = loadState(lib, world);
    std::vector<Unit> units = render(lib, world);
    std::map<std::string, size_t> index;
    for (size_t i = 0; i < units.size(); ++i) index[units[i].key] = i;

    // chapter files in the books' folders by the id in their header (they may have been renamed or moved)
    std::set<std::string> bookFolders;
    for (const Unit& u : units) if (u.key.rfind("plan:", 0) == 0) bookFolders.insert(gen(u8p(u.path).parent_path()));
    std::map<std::string, std::string> pathById;
    std::vector<std::string> looseFiles;
    {
        std::set<std::string> known;
        for (const Unit& u : units) known.insert(u.path);
        for (const auto& [k, v] : state) known.insert(v.path);
        for (const std::string& bf : bookFolders) {
            std::error_code e2;
            for (const auto& de : fs::directory_iterator(pathOf(folder, bf), e2)) {
                if (!de.is_regular_file(e2)) continue;
                const std::string name = u8s(de.path().filename());
                if (lower(u8s(de.path().extension())) != ".md" || isSideFile(name) || name == "Plan.md" || name == "Comments.md") continue;
                const std::string rel = bf + "/" + name;
                std::string text;
                if (!readText(folder, rel, text)) continue;
                FileHead head;
                std::string body;
                if (splitChapterFile(text, head, body) && head.hasId && !head.id.empty()) { if (!pathById.count(head.id)) pathById[head.id] = rel; }
                else if (!known.count(rel)) looseFiles.push_back(rel);
            }
        }
    }

    StateMap next;
    auto record = [&](const std::string& key, const std::string& path, const std::string& rb, const std::string& fb) { next[key] = {path, rb, fb}; };

    for (Unit& u : units) {
        const UnitState* s = state.count(u.key) ? &state[u.key] : nullptr;
        // where the file is now: where it was written, or (a chapter) wherever the file with its id is
        std::string diskPath;
        std::string d;
        bool have = false;
        if (s && readText(folder, s->path, d)) {
            diskPath = s->path;
            have = true;
            if (u.key.rfind("node:", 0) == 0) {   // another chapter's file is not this one's
                FileHead head;
                std::string body;
                if (splitChapterFile(d, head, body) && head.hasId && head.id != u.key.substr(5)) have = false;
            }
        }
        if (!have && u.key.rfind("node:", 0) == 0) {
            auto it = pathById.find(u.key.substr(5));
            if (it != pathById.end() && readText(folder, it->second, d)) { diskPath = it->second; have = true; }
        }
        if (!have && !s && readText(folder, u.path, d)) {   // a file already there with the name this one would have
            diskPath = u.path;
            have = true;
        }
        const std::string rHash = hashOf(u.text);
        const std::string dHash = have ? hashOf(d) : std::string();
        const bool studioChanged = !s || rHash != s->rb;
        const bool diskChanged = have && (!s || dHash != s->fb);
        auto writeIt = [&](const std::string& oldPath) {
            if (!writeText(folder, u.path, u.text)) { res.notes.push_back(u.path + ": couldn't be written"); return false; }
            if (!oldPath.empty() && oldPath != u.path) removeFile(folder, oldPath);
            ++res.written;
            record(u.key, u.path, rHash, rHash);
            return true;
        };
        if (!have) {                                  // new, or deleted outside: written (again)
            if (!writeIt({})) { if (s) next[u.key] = *s; }
        } else if (diskChanged && studioChanged && dHash != rHash) {   // both changed
            if (u.writeOnly) { if (!writeIt(diskPath)) next[u.key] = *s; }
            else {
                const std::string side = sideName(folder, diskPath);
                writeText(folder, side, d);
                res.conflicts.push_back(diskPath + " -> " + side);
                if (!writeIt(diskPath)) { if (s) next[u.key] = *s; }
            }
        } else if (diskChanged && !studioChanged) {   // only the file changed: read it
            if (u.writeOnly) record(u.key, diskPath, rHash, dHash);
            else if (applyUnit(lib, world, folder, u, d, res)) {
                ++res.read;
                // the Studio's own rendering of it now; the file stays as it was written
                const auto again = render(lib, world);
                std::string r2 = u.text;
                std::string path2 = u.path;
                for (const Unit& x : again) if (x.key == u.key) { r2 = x.text; path2 = x.path; }
                if (path2 != diskPath) {   // the title or place changed: the file moves, its text untouched
                    if (writeText(folder, path2, d)) removeFile(folder, diskPath);
                    else path2 = diskPath;
                }
                record(u.key, path2, hashOf(r2), dHash);
            } else record(u.key, diskPath, s ? s->rb : rHash, s ? s->fb : dHash);   // not read: left as it is
        } else if (studioChanged) {                   // only the Studio changed (or both the same)
            if (dHash == rHash) record(u.key, u.path == diskPath ? u.path : diskPath, rHash, dHash);
            if (dHash != rHash || u.path != diskPath) writeIt(diskPath);
        } else if (u.path != diskPath) {              // neither changed: only its place
            if (writeText(folder, u.path, d)) { removeFile(folder, diskPath); record(u.key, u.path, s->rb, s->fb); }
            else record(u.key, diskPath, s->rb, s->fb);
        } else record(u.key, diskPath, s->rb, s->fb);
        for (const auto& [blob, rel] : u.pictures) {
            std::error_code e3;
            if (fs::exists(pathOf(folder, rel), e3)) continue;
            const std::string src = lib.blobPath(blob);
            if (src.empty()) continue;
            fs::create_directories(pathOf(folder, rel).parent_path(), e3);
            fs::copy_file(u8p(src), pathOf(folder, rel), fs::copy_options::skip_existing, e3);
        }
    }

    // units the Studio no longer has: their file goes, unless it was changed
    for (const auto& [key, s] : state) {
        if (index.count(key)) continue;
        std::string d;
        if (!readText(folder, s.path, d)) continue;
        if (hashOf(d) == s.fb) { removeFile(folder, s.path); ++res.removed; }
        else res.notes.push_back(s.path + ": left as it is (it was changed, and what it was is gone from the Studio)");
    }

    // new files in a book's folder: new chapters
    for (const std::string& rel : looseFiles) {
        std::string text;
        if (!readText(folder, rel, text)) continue;
        FileHead head;
        std::string body;
        splitChapterFile(text, head, body);
        const std::string bf = gen(u8p(rel).parent_path());
        Id book;
        for (const Unit& u : units)
            if (u.key.rfind("plan:", 0) == 0 && gen(u8p(u.path).parent_path()) == bf) book = u.key.substr(5);
        if (book.empty()) continue;
        std::string title = trim(head.title);
        if (title.empty()) {
            title = u8s(u8p(rel).stem());
            size_t k = 0;
            while (k < title.size() && isdigit((unsigned char)title[k])) ++k;
            title = trim(title.substr(k));
            if (title.empty()) title = "Untitled";
        }
        Id parent;
        NodeKind nk = NodeKind::Chapter;
        if (lower(trim(head.kind)) == "scene") {
            for (const ManuscriptNode* n : lib.manuscriptOf(book)) if (n->kind == NodeKind::Chapter && lower(n->title) == lower(trim(head.in))) parent = n->id;
            if (!parent.empty()) nk = NodeKind::Scene;
        }
        const Id id = lib.createNode(book, parent, nk, title);
        if (id.empty()) { res.notes.push_back(rel + ": couldn't be made into a chapter"); continue; }
        if (const ManuscriptNode* made = lib.node(id)) {
            ManuscriptNode n = *made;
            if (auto st = nodeStatusFrom(lower(trim(head.status)))) n.status = *st;
            n.synopsis = head.summary;
            lib.updateNode(n);
        }
        lib.saveNodeContent(id, markdownToDoc(body, {}));
        ++res.created;
        removeFile(folder, rel);   // written again, as a chapter file with its id, on the next round
    }
    if (res.created) {
        // write the new chapters' files now, so the next round finds them
        StateMap keep = next;
        saveState(lib, world, keep);
        Result more = sync(lib, world, folder);
        res.written += more.written;
        res.read += more.read;
        res.removed += more.removed;
        for (auto& n : more.nodesRead) res.nodesRead.push_back(n);
        for (auto& c : more.conflicts) res.conflicts.push_back(c);
        for (auto& n : more.notes) res.notes.push_back(n);
        return res;
    }
    saveState(lib, world, next);
    return res;
}

}  // namespace studio::textfolder
