#include "studio/worldmaps.hpp"

#include <algorithm>
#include <cmath>
#include <random>

#include <nlohmann/json.hpp>

namespace studio::worldmaps {

using nlohmann::json;

std::string newId() {
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 10; ++i) out += hex[rng() % 16];
    return out;
}

std::string scopeOf(const Id& world, const Id& book) { return world.empty() ? "book:" + book : world; }

std::vector<Map> load(const Library& lib, const std::string& scope) {
    std::vector<Map> out;
    const json j = json::parse(lib.setting("worldmaps:" + scope), nullptr, false);
    if (!j.is_array()) return out;
    for (const auto& m : j) {
        if (!m.is_object()) continue;
        Map map;
        map.id = m.value("id", std::string());
        if (map.id.empty()) map.id = newId();
        map.name = m.value("name", std::string("Map"));
        map.shape = m.value("shape", std::string("plane"));
        if (map.shape != "plane") map.shape = "plane";
        map.wrap = m.value("wrap", false);
        map.realm = m.value("realm", std::string());
        if (m.contains("views") && m["views"].is_array())
            for (const auto& v : m["views"])
                if (v.is_object() && !v.value("id", std::string()).empty()) map.views.push_back({v.value("id", std::string()), v.value("name", std::string("View"))});
        if (m.contains("pieces") && m["pieces"].is_array())
            for (const auto& p : m["pieces"]) {
                if (!p.is_object() || p.value("blob", std::string()).empty()) continue;
                Piece pc;
                pc.id = p.value("id", std::string());
                if (pc.id.empty()) pc.id = newId();
                pc.blob = p.value("blob", std::string());
                pc.name = p.value("name", std::string());
                pc.x = p.value("x", 0.0);
                pc.y = p.value("y", 0.0);
                pc.w = std::max(1.0, p.value("w", 1.0));
                pc.h = std::max(1.0, p.value("h", 1.0));
                pc.view = p.value("view", std::string());
                if (!pc.view.empty() && std::none_of(map.views.begin(), map.views.end(), [&](const View& v) { return v.id == pc.view; })) pc.view.clear();
                map.pieces.push_back(std::move(pc));
            }
        out.push_back(std::move(map));
    }
    return out;
}

bool save(Library& lib, const std::string& scope, const std::vector<Map>& maps) {
    if (maps.empty()) return lib.setSetting("worldmaps:" + scope, "");
    json arr = json::array();
    for (const Map& m : maps) {
        json views = json::array(), pieces = json::array();
        for (const View& v : m.views) views.push_back({{"id", v.id}, {"name", v.name}});
        for (const Piece& p : m.pieces)
            pieces.push_back({{"id", p.id}, {"blob", p.blob}, {"name", p.name}, {"x", p.x}, {"y", p.y}, {"w", p.w}, {"h", p.h}, {"view", p.view}});
        arr.push_back({{"id", m.id}, {"name", m.name}, {"shape", m.shape}, {"wrap", m.wrap}, {"realm", m.realm}, {"views", views}, {"pieces", pieces}});
    }
    return lib.setSetting("worldmaps:" + scope, arr.dump());
}

std::vector<const Piece*> shown(const Map& map, const std::string& view) {
    std::string v = view;
    if (!map.views.empty() && std::none_of(map.views.begin(), map.views.end(), [&](const View& x) { return x.id == v; })) v = map.views.front().id;
    std::vector<const Piece*> out;
    for (const Piece& p : map.pieces)
        if (map.views.empty() || p.view.empty() || p.view == v) out.push_back(&p);
    return out;
}

Rect bounds(const Map& map, const std::string& view) {
    const auto ps = shown(map, view);
    if (ps.empty()) return {};
    double x0 = ps[0]->x, y0 = ps[0]->y, x1 = ps[0]->x + ps[0]->w, y1 = ps[0]->y + ps[0]->h;
    for (const Piece* p : ps) {
        x0 = std::min(x0, p->x);
        y0 = std::min(y0, p->y);
        x1 = std::max(x1, p->x + p->w);
        y1 = std::max(y1, p->y + p->h);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

void placeBeside(Map& map, Piece& piece, const std::string& view) {
    piece.view = view;
    const Rect b = bounds(map, view.empty() ? std::string() : view);
    if (b.empty()) { piece.x = 0; piece.y = 0; return; }
    piece.x = b.x + b.w;
    piece.y = b.y;
}

void moveSnapped(Map& map, const std::string& pieceId, double x, double y, double snap) {
    Piece* me = nullptr;
    for (Piece& p : map.pieces) if (p.id == pieceId) me = &p;
    if (!me) return;
    double nx = x, ny = y;
    for (const Piece* o : shown(map, me->view)) {
        if (o->id == me->id) continue;
        // Left edge to its right edge or left edge, right edge to its left edge or right edge.
        for (double t : {o->x + o->w, o->x}) if (std::fabs(nx - t) <= snap) nx = t;
        for (double t : {o->x, o->x + o->w}) if (std::fabs(nx + me->w - t) <= snap) nx = t - me->w;
        for (double t : {o->y + o->h, o->y}) if (std::fabs(ny - t) <= snap) ny = t;
        for (double t : {o->y, o->y + o->h}) if (std::fabs(ny + me->h - t) <= snap) ny = t - me->h;
    }
    me->x = nx;
    me->y = ny;
}

bool removeView(Map& map, const std::string& viewId) {
    auto it = std::find_if(map.views.begin(), map.views.end(), [&](const View& v) { return v.id == viewId; });
    if (it == map.views.end()) return false;
    map.views.erase(it);
    map.pieces.erase(std::remove_if(map.pieces.begin(), map.pieces.end(), [&](const Piece& p) { return p.view == viewId; }), map.pieces.end());
    return true;
}

}  // namespace studio::worldmaps
