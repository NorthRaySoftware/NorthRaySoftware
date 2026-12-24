// Page targets and the spine's width (0.185). See studio/pagetargets.hpp.
#include "studio/pagetargets.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace studio::pagetargets {

using json = nlohmann::json;

Counts count(const typeset::Book& book) {
    Counts c;
    c.ok = book.ok;
    if (!book.ok) return c;
    c.total = (int)book.pages.size();
    for (const typeset::Page& p : book.pages)
        if (!p.node.empty()) ++c.byNode[p.node];
    return c;
}

int pagesOf(const Library& lib, const Counts& counts, const Id& node) {
    int n = 0;
    if (auto it = counts.byNode.find(node); it != counts.byNode.end()) n += it->second;
    const ManuscriptNode* me = lib.node(node);
    if (me && me->kind == NodeKind::Part)
        for (const ManuscriptNode* k : lib.manuscriptOf(me->bookId))
            if (k->parentId == node && k->kind == NodeKind::Chapter)
                if (auto it = counts.byNode.find(k->id); it != counts.byNode.end()) n += it->second;
    return n;
}

static json planOf(const Library& lib, const Id& book) {
    json j = json::parse(lib.setting("plan:" + book), nullptr, false);
    return j.is_object() ? j : json::object();
}

std::int64_t bookTargetPages(const Library& lib, const Id& book) {
    const json j = planOf(lib, book);
    const json& v = j.contains("targetPages") ? j["targetPages"] : json();
    return v.is_number_integer() ? std::max<std::int64_t>(0, v.get<std::int64_t>()) : 0;
}

void setBookTargetPages(Library& lib, const Id& book, std::int64_t pages) {
    json j = planOf(lib, book);
    j["targetPages"] = std::clamp<std::int64_t>(pages, 0, 99999);
    lib.setSetting("plan:" + book, j.dump());
}

double share(std::int64_t now, std::int64_t target) { return target > 0 ? (double)std::max<std::int64_t>(0, now) / (double)target : 0; }
int percent(std::int64_t now, std::int64_t target) { return target > 0 ? (int)std::floor(share(now, target) * 100.0 + 1e-9) : 0; }

const std::vector<PaperKind>& papers() {
    static const std::vector<PaperKind> p{
        {"white", "White (about 444 pages an inch)", 444},
        {"cream", "Cream (about 400 pages an inch)", 400},
        {"thick", "Thicker paper (about 333 pages an inch)", 333},
    };
    return p;
}

SpineSettings spineSettings(const Library& lib, const Id& book) {
    SpineSettings s;
    const json j = json::parse(lib.setting("spine:" + book), nullptr, false);
    if (j.is_object()) {
        s.paper = j.value("paper", std::string("white"));
        s.ownPpi = j.value("ppi", 0.0);
        s.binding = j.value("binding", std::string()) == "hardback" ? Binding::Hardback : Binding::Paperback;
        return s;
    }
    // Nothing chosen yet: the paperback edition's paper, and hardback if the book's only print edition is one.
    bool paperback = false;
    for (const Edition* ep : lib.editionsOf(book)) {
        const Edition& e = *ep;
        if (e.kind == "paperback" && !paperback) { s.paper = e.paper == "cream" ? "cream" : "white"; paperback = true; }
    }
    if (!paperback)
        for (const Edition* ep : lib.editionsOf(book))
            if (const Edition& e = *ep; e.kind == "hardback") { s.binding = Binding::Hardback; s.paper = e.paper == "cream" ? "cream" : "white"; break; }
    return s;
}

void setSpineSettings(Library& lib, const Id& book, const SpineSettings& s) {
    json j{{"paper", s.paper}, {"binding", s.binding == Binding::Hardback ? "hardback" : "paperback"}};
    if (s.paper == "own") j["ppi"] = s.ownPpi;
    lib.setSetting("spine:" + book, j.dump());
}

double ppiOf(const SpineSettings& s) {
    if (s.paper == "own") return s.ownPpi >= 100 && s.ownPpi <= 1500 ? s.ownPpi : 444;
    for (const PaperKind& p : papers()) if (s.paper == p.id) return p.ppi;
    return 444;
}

Spine spine(int pages, const SpineSettings& s) {
    Spine r;
    r.pages = std::max(0, pages);
    // Printed books have an even number of pages (each leaf is two).
    const int even = r.pages + (r.pages % 2);
    r.inches = even / ppiOf(s) + (s.binding == Binding::Hardback ? kHardbackBoards : 0.0);
    r.mm = r.inches * 25.4;
    r.roomForWords = r.inches >= 0.25;
    return r;
}

std::string spineText(const Spine& s) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.1f mm (%.2f in)", s.mm, s.inches);
    return buf;
}

}  // namespace studio::pagetargets
