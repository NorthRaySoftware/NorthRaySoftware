#include "studio/authors.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <random>

namespace studio::authors {

using json = nlohmann::json;

namespace {
const char* kKey = "author-profiles";
std::string bookKey(const Id& book) { return "book-author:" + book; }
std::string shownName(const Book& b) { return !b.penName.empty() ? b.penName : b.author; }
}  // namespace

std::string newId() {
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex = "0123456789abcdef";
    std::string s = "au-";
    for (int i = 0; i < 12; ++i) s += hex[rng() % 16];
    return s;
}

std::vector<Profile> profiles(const Library& lib) {
    std::vector<Profile> out;
    const json j = json::parse(lib.setting(kKey), nullptr, false);
    if (!j.is_array()) return out;
    for (const auto& o : j) {
        if (!o.is_object()) continue;
        Profile p;
        p.id = o.value("id", "");
        if (p.id.empty()) continue;
        p.name = o.value("name", "");
        p.legalName = o.value("legalName", "");
        p.bio = o.value("bio", "");
        p.photoBlob = o.value("photo", "");
        p.website = o.value("website", "");
        if (auto w = o.find("worlds"); w != o.end() && w->is_array())
            for (const auto& x : *w) if (x.is_string()) p.worlds.push_back(x.get<std::string>());
        out.push_back(std::move(p));
    }
    return out;
}

bool saveProfiles(Library& lib, const std::vector<Profile>& list) {
    json j = json::array();
    for (const Profile& p : list) {
        json o{{"id", p.id}, {"name", p.name}};
        if (!p.legalName.empty()) o["legalName"] = p.legalName;
        if (!p.bio.empty()) o["bio"] = p.bio;
        if (!p.photoBlob.empty()) o["photo"] = p.photoBlob;
        if (!p.website.empty()) o["website"] = p.website;
        if (!p.worlds.empty()) o["worlds"] = p.worlds;
        j.push_back(o);
    }
    return lib.setSetting(kKey, list.empty() ? std::string() : j.dump());
}

const Profile* find(const std::vector<Profile>& list, const std::string& id) {
    for (const Profile& p : list) if (p.id == id) return &p;
    return nullptr;
}

void namesFor(const Profile& p, std::string& author, std::string& penName) {
    if (p.legalName.empty() || p.legalName == p.name) { author = p.name; penName.clear(); }
    else { author = p.legalName; penName = p.name; }
}

std::string profileOf(const Library& lib, const Id& book) {
    const std::string id = lib.setting(bookKey(book));
    if (id.empty()) return {};
    const auto list = profiles(lib);
    return find(list, id) ? id : std::string();
}

bool setProfile(Library& lib, const Id& book, const std::string& profileId) {
    const Book* b = lib.book(book);
    if (!b) return false;
    if (profileId.empty()) return lib.setSetting(bookKey(book), "");
    const auto list = profiles(lib);
    const Profile* p = find(list, profileId);
    if (!p) return false;
    if (!lib.setSetting(bookKey(book), profileId)) return false;
    Book u = *b;
    namesFor(*p, u.author, u.penName);
    if (u.author == b->author && u.penName == b->penName) return true;
    return lib.updateBook(u);
}

int applyProfile(Library& lib, const Profile& p) {
    int n = 0;
    for (const Book* b : lib.liveBooks()) {
        if (lib.setting(bookKey(b->id)) != p.id) continue;
        Book u = *b;
        namesFor(p, u.author, u.penName);
        if (u.author == b->author && u.penName == b->penName) continue;
        if (lib.updateBook(u)) ++n;
    }
    return n;
}

std::vector<const Profile*> forBook(const std::vector<Profile>& list, const Id& worldId, size_t* inWorld) {
    std::vector<const Profile*> first, rest;
    for (const Profile& p : list) {
        const bool here = !worldId.empty() && std::find(p.worlds.begin(), p.worlds.end(), worldId) != p.worlds.end();
        (here ? first : rest).push_back(&p);
    }
    if (inWorld) *inWorld = first.size();
    first.insert(first.end(), rest.begin(), rest.end());
    return first;
}

std::string soleAuthorOf(const std::vector<Profile>& list, const Id& worldId) {
    if (worldId.empty()) return {};
    std::string found;
    for (const Profile& p : list)
        if (std::find(p.worlds.begin(), p.worlds.end(), worldId) != p.worlds.end()) {
            if (!found.empty()) return {};
            found = p.id;
        }
    return found;
}

std::vector<Profile> fromBooks(const Library& lib, const std::vector<Profile>& existing) {
    std::vector<Profile> out;
    auto known = [&](const std::string& name) {
        for (const Profile& p : existing) if (p.name == name) return true;
        for (const Profile& p : out) if (p.name == name) return true;
        return false;
    };
    for (const Book* b : lib.liveBooks()) {
        const std::string name = shownName(*b);
        if (name.empty()) continue;
        Profile* p = nullptr;
        for (Profile& q : out) if (q.name == name) p = &q;
        if (!p) {
            if (known(name)) continue;
            Profile n;
            n.id = newId();
            n.name = name;
            if (!b->penName.empty() && !b->author.empty() && b->author != b->penName) n.legalName = b->author;
            out.push_back(std::move(n));
            p = &out.back();
        }
        if (!b->worldId.empty() && std::find(p->worlds.begin(), p->worlds.end(), b->worldId) == p->worlds.end())
            p->worlds.push_back(b->worldId);
    }
    return out;
}

int linkBooksByName(Library& lib) {
    const auto list = profiles(lib);
    int n = 0;
    for (const Book* b : lib.liveBooks()) {
        if (!lib.setting(bookKey(b->id)).empty()) continue;
        const std::string name = shownName(*b);
        for (const Profile& p : list)
            if (!name.empty() && p.name == name) {
                if (lib.setSetting(bookKey(b->id), p.id)) ++n;
                break;
            }
    }
    return n;
}

bool aboutPageOn(const Library& lib, const Id& book) {
    const std::string id = profileOf(lib, book);
    if (id.empty() || lib.setting("about-author:" + book) == "0") return false;
    const auto list = profiles(lib);
    const Profile* p = find(list, id);
    return p && !p->bio.empty();
}

bool setAboutPageOn(Library& lib, const Id& book, bool on) { return lib.setSetting("about-author:" + book, on ? std::string() : std::string("0")); }

std::string aboutDoc(const Profile& p) {
    json content = json::array();
    if (p.photoBlob.size() == 64)
        content.push_back({{"type", "image"}, {"attrs", {{"blob", p.photoBlob}, {"width", 0.4}, {"align", "center"}}}});
    std::string para;
    auto flush = [&] {
        while (!para.empty() && (para.back() == ' ' || para.back() == '\r')) para.pop_back();
        if (!para.empty())
            content.push_back({{"type", "paragraph"}, {"attrs", {{"style", "body"}}}, {"content", json::array({{{"type", "text"}, {"text", para}}})}});
        para.clear();
    };
    for (char c : p.bio) {
        if (c == '\n') flush();
        else para += c;
    }
    flush();
    if (!p.website.empty())
        content.push_back({{"type", "paragraph"}, {"attrs", {{"style", "body"}}}, {"content", json::array({{{"type", "text"}, {"text", p.website}}})}});
    return json{{"type", "doc"}, {"content", content}}.dump();
}

}  // namespace studio::authors
