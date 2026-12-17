#include "studio/worldmaps.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdlib>
#include <cstdio>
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
        map.shape = "plane";   // the globe is gone (0.180): a saved globe opens flat, its settings kept
        map.baseColour = m.value("baseColour", std::string());
        map.baseTexture = m.value("baseTexture", std::string());
        map.globeSize = std::clamp(m.value("globeSize", 1.0), 0.3, 1.0);
        map.north = std::clamp(m.value("north", 0.0), -180.0, 180.0);
        map.tilt = std::clamp(m.value("tilt", 0.0), -60.0, 60.0);
        map.coverage = std::clamp(m.value("coverage", 360.0), 2.0, 360.0);
        map.size = std::max(0.0, m.value("size", 0.0));
        map.unit = m.value("unit", std::string("miles"));
        if (map.unit.empty()) map.unit = "miles";
        map.centreLon = std::clamp(m.value("centreLon", 0.0), -180.0, 180.0);
        map.centreLat = std::clamp(m.value("centreLat", 0.0), -90.0, 90.0);
        map.fit = m.value("fit", std::string()) == "stretch" ? "stretch" : "";
        map.wrap = m.value("wrap", false);
        map.realm = m.value("realm", std::string());
        if (m.contains("views") && m["views"].is_array())
            for (const auto& v : m["views"])
                if (v.is_object() && !v.value("id", std::string()).empty()) map.views.push_back({v.value("id", std::string()), v.value("name", std::string("View"))});
        if (m.contains("labels") && m["labels"].is_array())
            for (const auto& l : m["labels"]) {
                if (!l.is_object()) continue;
                Label lb;
                lb.id = l.value("id", std::string());
                if (lb.id.empty()) lb.id = newId();
                lb.text = l.value("text", std::string());
                lb.x = l.value("x", 0.0); lb.y = l.value("y", 0.0);
                lb.dx = l.value("dx", 60.0); lb.dy = l.value("dy", -50.0);
                if (lb.dx == 0 && lb.dy == 0) { lb.dx = 60; lb.dy = -50; }
                lb.view = l.value("view", std::string());
                lb.entry = l.value("entry", std::string());
                lb.visible = l.value("visible", true);
                if (!lb.view.empty() && std::none_of(map.views.begin(), map.views.end(), [&](const View& v) { return v.id == lb.view; })) lb.view.clear();
                map.labels.push_back(std::move(lb));
            }
        if (m.contains("pieces") && m["pieces"].is_array())
            for (const auto& p : m["pieces"]) {
                if (!p.is_object() || (p.value("blob", std::string()).empty() && p.value("submap", std::string()).empty())) continue;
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
                pc.layer = p.value("layer", false);
                pc.attach = p.value("attach", std::string());
                pc.submap = p.value("submap", std::string());
                pc.globeWidth = std::clamp(p.value("globeWidth", 0.0), 0.0, 360.0);
                pc.globeLon = std::clamp(p.value("globeLon", 0.0), -180.0, 180.0);
                pc.globeLat = std::clamp(p.value("globeLat", 0.0), -90.0, 90.0);
                pc.visible = p.value("visible", true);
                pc.locked = p.value("locked", false);
                pc.opacity = std::clamp(p.value("opacity", 1.0), 0.0, 1.0);
                pc.fadeIn = std::clamp(p.value("fadeIn", 0.0), 0.0, 64.0);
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
        json views = json::array(), pieces = json::array(), labels = json::array();
        for (const Label& l : m.labels)
            labels.push_back({{"id", l.id}, {"text", l.text}, {"x", l.x}, {"y", l.y}, {"dx", l.dx}, {"dy", l.dy}, {"view", l.view}, {"entry", l.entry}, {"visible", l.visible}});
        for (const View& v : m.views) views.push_back({{"id", v.id}, {"name", v.name}});
        for (const Piece& p : m.pieces)
            pieces.push_back({{"id", p.id}, {"blob", p.blob}, {"name", p.name}, {"x", p.x}, {"y", p.y}, {"w", p.w}, {"h", p.h}, {"view", p.view},
                          {"globeWidth", p.globeWidth}, {"globeLon", p.globeLon}, {"globeLat", p.globeLat}, {"layer", p.layer}, {"attach", p.attach}, {"submap", p.submap}, {"visible", p.visible}, {"locked", p.locked}, {"opacity", p.opacity}, {"fadeIn", p.fadeIn}});
        arr.push_back({{"id", m.id}, {"name", m.name}, {"shape", m.shape}, {"baseColour", m.baseColour}, {"baseTexture", m.baseTexture}, {"globeSize", m.globeSize}, {"north", m.north}, {"tilt", m.tilt}, {"fit", m.fit}, {"coverage", m.coverage}, {"centreLon", m.centreLon}, {"centreLat", m.centreLat}, {"wrap", m.wrap}, {"size", m.size}, {"unit", m.unit}, {"realm", m.realm}, {"views", views}, {"pieces", pieces}, {"labels", labels}});
    }
    return lib.setSetting("worldmaps:" + scope, arr.dump());
}

std::vector<const Piece*> shown(const Map& map, const std::string& view) {
    std::string v = view;
    if (!map.views.empty() && std::none_of(map.views.begin(), map.views.end(), [&](const View& x) { return x.id == v; })) v = map.views.front().id;
    std::vector<const Piece*> out;
    for (const Piece& p : map.pieces)
        if (!p.layer && (map.views.empty() || p.view.empty() || p.view == v)) out.push_back(&p);
    return out;
}

std::vector<const Piece*> layersShown(const Map& map, const std::string& view) {
    std::string v = view;
    if (!map.views.empty() && std::none_of(map.views.begin(), map.views.end(), [&](const View& x) { return x.id == v; })) v = map.views.front().id;
    std::vector<const Piece*> out;
    for (const Piece& p : map.pieces)
        if (p.layer && p.visible && (map.views.empty() || p.view.empty() || p.view == v)) out.push_back(&p);
    return out;
}

double layerAlpha(const Piece& l, double zoom) {
    double a = l.opacity;
    if (l.fadeIn > 1.0) a *= std::clamp((zoom - l.fadeIn * 0.7) / (l.fadeIn * 0.3), 0.0, 1.0);
    return a;
}

namespace {
const Map* findMap(const std::vector<Map>& maps, const std::string& id) {
    for (const Map& m : maps) if (m.id == id) return &m;
    return nullptr;
}
void collect(const std::vector<Map>& maps, const Map& map, const std::string& view, double zoom, const Rect& into, const Rect& from,
             double alpha, const std::string& rootPiece, int depth, std::vector<std::string>& chain, std::vector<DrawItem>& out) {
    // `from` is this map's box (its bounds) in its own units, `into` where that box lands in the root's units.
    const double sx = from.w > 0 ? into.w / from.w : 1, sy = from.h > 0 ? into.h / from.h : 1;
    auto place = [&](const Piece& p) { return Rect{into.x + (p.x - from.x) * sx, into.y + (p.y - from.y) * sy, p.w * sx, p.h * sy}; };
    for (const Piece* p : shown(map, view))
        if (!p->blob.empty()) out.push_back({rootPiece.empty() ? p->id : rootPiece, p->blob, place(*p), alpha});
    for (const Piece* l : layersShown(map, view)) {
        const double a = alpha * layerAlpha(*l, zoom);
        if (a <= 0.001) continue;
        const std::string rp = rootPiece.empty() ? l->id : rootPiece;
        const Rect r = place(*l);
        if (!l->submap.empty()) {
            const Map* sm = findMap(maps, l->submap);
            if (!sm || depth >= 4 || std::find(chain.begin(), chain.end(), sm->id) != chain.end()) continue;
            const Rect sb = bounds(*sm, std::string());
            if (sb.empty()) continue;
            chain.push_back(sm->id);
            collect(maps, *sm, std::string(), zoom, r, sb, a, rp, depth + 1, chain, out);
            chain.pop_back();
        } else if (!l->blob.empty()) {
            out.push_back({rp, l->blob, r, a});
        }
    }
}
}  // namespace

std::vector<DrawItem> drawList(const std::vector<Map>& maps, const Map& map, const std::string& view, double zoom) {
    std::vector<DrawItem> out;
    const Rect b = bounds(map, view);
    // A map made only of layers has no box of its own: they're placed in map units directly.
    std::vector<std::string> chain{map.id};
    collect(maps, map, view, zoom, b.empty() ? Rect{0, 0, 1, 1} : b, b.empty() ? Rect{0, 0, 1, 1} : b, 1.0, std::string(), 0, chain, out);
    return out;
}

bool wouldCycle(const std::vector<Map>& maps, const std::string& parent, const std::string& child) {
    if (parent == child) return true;
    std::vector<std::string> stack{child};
    std::vector<std::string> seen;
    while (!stack.empty()) {
        const std::string id = stack.back();
        stack.pop_back();
        if (id == parent) return true;
        if (std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
        seen.push_back(id);
        if (const Map* m = findMap(maps, id))
            for (const Piece& p : m->pieces) if (p.layer && !p.submap.empty()) stack.push_back(p.submap);
    }
    return false;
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
    // The layers attached to it go with it.
    const double dx = nx - me->x, dy = ny - me->y;
    for (Piece& l : map.pieces)
        if (l.layer && l.attach == me->id) { l.x += dx; l.y += dy; }
    me->x = nx;
    me->y = ny;
}

void attachByPosition(Map& map, const std::string& layerId, const std::string& view) {
    Piece* l = nullptr;
    for (Piece& p : map.pieces) if (p.id == layerId) l = &p;
    if (!l) return;
    l->attach.clear();
    const double cx = l->x + l->w / 2, cy = l->y + l->h / 2;
    const auto ps = shown(map, view);
    for (auto it = ps.rbegin(); it != ps.rend(); ++it)
        if (cx >= (*it)->x && cx <= (*it)->x + (*it)->w && cy >= (*it)->y && cy <= (*it)->y + (*it)->h) { l->attach = (*it)->id; return; }
}

bool removeView(Map& map, const std::string& viewId) {
    auto it = std::find_if(map.views.begin(), map.views.end(), [&](const View& v) { return v.id == viewId; });
    if (it == map.views.end()) return false;
    map.views.erase(it);
    map.pieces.erase(std::remove_if(map.pieces.begin(), map.pieces.end(), [&](const Piece& p) { return p.view == viewId; }), map.pieces.end());
    return true;
}

double globeDistance(const Map& map, double lon1, double lat1, double lon2, double lat2) {
    if (map.size <= 0) return 0;
    const double r = 3.14159265358979 / 180.0;
    const double dl = (lon2 - lon1) * r, p1 = lat1 * r, p2 = lat2 * r;
    const double a = std::pow(std::sin((p2 - p1) / 2), 2) + std::cos(p1) * std::cos(p2) * std::pow(std::sin(dl / 2), 2);
    const double angle = 2 * std::asin(std::min(1.0, std::sqrt(a)));   // radians
    return angle / (2 * 3.14159265358979) * map.size;
}

double planeDistance(const Map& map, const Rect& bounds, double x1, double y1, double x2, double y2) {
    if (map.size <= 0 || bounds.w <= 0) return 0;
    return std::hypot(x2 - x1, y2 - y1) / bounds.w * map.size;
}

bool parseScale(const std::string& text, double& size, std::string& unit) {
    std::string t;
    for (char c : text) if (c != ',') t += c;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || !(v > 0)) return false;
    std::string u(end);
    while (!u.empty() && u.front() == ' ') u.erase(0, 1);
    while (!u.empty() && u.back() == ' ') u.pop_back();
    size = v;
    unit = u.empty() ? std::string("miles") : u;
    return true;
}

static double milesPer(const std::string& unit) {
    std::string u;
    for (char c : unit) u += (char)std::tolower((unsigned char)c);
    if (u == "mile" || u == "miles" || u == "mi") return 1.0;
    if (u == "km" || u == "kilometre" || u == "kilometres" || u == "kilometer" || u == "kilometers") return 0.621371;
    if (u == "league" || u == "leagues") return 3.0;
    return 0;
}

std::vector<Travel> travelTimes(double distance, const std::string& unit) {
    const double f = milesPer(unit);
    if (f <= 0 || distance <= 0) return {};
    const double miles = distance * f;
    static const std::pair<const char*, double> ways[] = {{"On foot", 20}, {"By cart", 15}, {"On horseback", 35}, {"By ship", 90}};
    std::vector<Travel> out;
    for (const auto& [how, perDay] : ways) out.push_back({how, miles / perDay});
    return out;
}

std::string formatDistance(double d, const std::string& unit) {
    char b[48];
    if (d >= 100) std::snprintf(b, sizeof b, "%.0f", d);
    else if (d >= 10) std::snprintf(b, sizeof b, "%.1f", d);
    else std::snprintf(b, sizeof b, "%.2f", d);
    std::string n = b;
    if (d >= 1000) {   // thousands apart
        const size_t dot = n.find('.');
        std::string whole = dot == std::string::npos ? n : n.substr(0, dot), rest = dot == std::string::npos ? "" : n.substr(dot);
        for (int i = (int)whole.size() - 3; i > 0; i -= 3) whole.insert((size_t)i, ",");
        n = whole + rest;
    }
    return n + " " + unit;
}

std::string formatDays(double days) {
    char b[48];
    if (days < 1) return "under a day";
    if (days < 14) { std::snprintf(b, sizeof b, "%.0f day%s", std::round(days), std::round(days) == 1 ? "" : "s"); return b; }
    if (days < 90) { std::snprintf(b, sizeof b, "about %.0f weeks", std::round(days / 7)); return b; }
    std::snprintf(b, sizeof b, "about %.0f months", std::round(days / 30.4)); return b;
}

std::vector<Spot> spotsOf(const std::vector<Map>& maps, const Id& entry) {
    std::vector<Spot> out;
    if (entry.empty()) return out;
    for (const Map& m : maps)
        for (const Label& l : m.labels) {
            if (l.entry != entry) continue;
            Spot s{m.id, m.name, l.id, l.view, {}};
            for (const View& v : m.views) if (v.id == l.view) s.viewName = v.name;
            out.push_back(std::move(s));
        }
    return out;
}

}  // namespace studio::worldmaps
