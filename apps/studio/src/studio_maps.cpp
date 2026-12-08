// World maps (0.166): a world's maps built from pictures placed side by side, with views to switch between.
// Pictures keep their transparency (the library's loader makes premultiplied BGRA, drawn with alpha).
#include <chrono>
#include "studio_app.hpp"
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>

namespace nrs {

using namespace studio;
using cjui::Align;
using cjui::Font;
using cjui::Rect;

static int popupAt(HWND owner, const std::vector<std::wstring>& items, int checked = -1) {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i)
        AppendMenuW(m, MF_STRING | ((int)i == checked ? MF_CHECKED : 0), 1 + (UINT)i, items[i].c_str());
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, owner);
    DestroyMenu(m);
    return cmd - 1;
}

static std::wstring w(const std::string& s) { return cjui::widen(s); }

static std::string scope(const Id& world, const Id& book) { return worldmaps::scopeOf(world, world.empty() ? book : Id{}); }

void StudioApp::wmReload() {
    static const void* layersFor = nullptr;   // the "On this map" panel is open or shut as it was last left (0.175)
    if (layersFor != lib_.get()) { layersFor = lib_.get(); wm_.layersOpen = lib_->setting("ui:maps-layers") != "closed"; }
    const std::string sc = scope(wb_.world, wb_.book);
    const std::string key = sc + "|" + lib_->setting("worldmaps:" + sc);
    if (key == wm_.cacheKey) return;
    wm_.cacheKey = key;
    wm_.maps = worldmaps::load(*lib_, sc);
}

void StudioApp::wmSave() {
    const std::string sc = scope(wb_.world, wb_.book);
    worldmaps::save(*lib_, sc, wm_.maps);
    wm_.cacheKey.clear();
    invalidate();
}

worldmaps::Map* StudioApp::wmCurrent() {
    for (auto& m : wm_.maps) if (m.id == wm_.map) return &m;
    return nullptr;
}

void StudioApp::openWorldMaps() {
    commitFields();
    wm_.cacheKey.clear();
    wmReload();
    wm_.open = true;
    wm_.full = false;
    if (!wmCurrent()) wm_.map = wm_.maps.empty() ? std::string() : wm_.maps.front().id;
    wm_.view.clear();
    wm_.piece.clear();
    wm_.zoom = 1;
    wm_.drag = 0;
    wb_.mapView.clear();
    wb_.board.clear();
    wb_.familyRoot.clear();
    wb_.scroll = 0;
    invalidate();
}

// Adds a picture to the current map (as artwork), beside the others, in the view shown.
void StudioApp::wmAddPicture(bool asLayer) {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC spec[] = {{L"Pictures", L"*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.webp"}};
    dlg->SetFileTypes(1, spec);
    dlg->SetTitle(L"Add a picture to the map");
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_ALLOWMULTISELECT);
    std::vector<std::wstring> paths;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItemArray* arr = nullptr;
        if (SUCCEEDED(dlg->GetResults(&arr))) {
            DWORD n = 0;
            arr->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(arr->GetItemAt(i, &item))) {
                    PWSTR p = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { paths.push_back(p); CoTaskMemFree(p); }
                    item->Release();
                }
            }
            arr->Release();
        }
    }
    dlg->Release();
    int added = 0;
    for (const std::wstring& path : paths) {
        std::ifstream f(path.c_str(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (bytes.empty() || bytes.size() > 120u * 1024 * 1024) { flash(L"A picture couldn't be read (or is over 120 MB).", 6); continue; }
        std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
        if (const size_t dot = name.rfind(L'.'); dot != std::wstring::npos) name.resize(dot);
        const Id aid = lib_->addArtwork(bytes, cjui::narrow(name), "Map");
        const Artwork* a = aid.empty() ? nullptr : lib_->artwork(aid);
        if (!a) { flash(w("Couldn't keep the picture: " + lib_->lastError()), 6); continue; }
        const auto [iw, ih] = gfx_.imageSize(w(lib_->blobPath(a->blob)));
        worldmaps::Piece p;
        p.id = worldmaps::newId();
        p.blob = a->blob;
        p.name = cjui::narrow(name);
        p.w = iw > 0 ? iw : 1000;
        p.h = ih > 0 ? ih : 600;
        // On a map with views, one added while a view is shown belongs to that view.
        const std::string v = m->views.empty() ? std::string() : (wm_.view.empty() ? m->views.front().id : wm_.view);
        if (asLayer) {
            // A layer lies over the map's box, fitted inside it and centred.
            const worldmaps::Rect bb = worldmaps::bounds(*m, v);
            p.layer = true;
            p.view = m->views.empty() ? std::string() : v;
            if (!bb.empty()) {
                const double k = std::min(bb.w / p.w, bb.h / p.h);
                const double nw = p.w * k, nh = p.h * k;
                p.x = bb.x + (bb.w - nw) / 2;
                p.y = bb.y + (bb.h - nh) / 2;
                p.w = nw;
                p.h = nh;
            }
        } else {
            worldmaps::placeBeside(*m, p, m->views.empty() ? std::string() : v);
        }
        wm_.piece = p.id;
        const std::string newId = p.id;
        m->pieces.push_back(std::move(p));
        if (asLayer) worldmaps::attachByPosition(*m, newId, v);
        ++added;
    }
    if (added) {
        wmSave();
        flash(asLayer ? L"Added as a layer over the map: drag it into place, and use Larger and Smaller to match the map." : added == 1 ? L"Added the picture beside the others: drag it into place; its edges snap to the others'." : L"Added the pictures side by side: drag them into place.", 8);
    }
}

// Puts another of the world's maps on this one as a layer: a region on a continent, a city on a region.
void StudioApp::wmPlaceMap() {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    std::vector<std::wstring> items;
    std::vector<std::string> ids;
    for (const auto& o : wm_.maps) {
        if (worldmaps::wouldCycle(wm_.maps, m->id, o.id) || worldmaps::bounds(o, std::string()).empty()) continue;
        items.push_back(w(o.name));
        ids.push_back(o.id);
    }
    if (items.empty()) { flash(L"No other map with pictures to place here yet. Make the region or city as its own map first.", 7); return; }
    const int i = popupAt(hwnd(), items);
    if (i < 0) return;
    const worldmaps::Map* o = nullptr;
    for (const auto& x : wm_.maps) if (x.id == ids[(size_t)i]) o = &x;
    if (!o) return;
    const std::string v = m->views.empty() ? std::string() : (wm_.view.empty() ? m->views.front().id : wm_.view);
    const worldmaps::Rect bb = worldmaps::bounds(*m, v), ob = worldmaps::bounds(*o, std::string());
    worldmaps::Piece p;
    p.id = worldmaps::newId();
    p.name = o->name;
    p.layer = true;
    p.submap = o->id;
    p.view = v;
    const double base = bb.empty() ? ob.w : bb.w;
    p.w = base * 0.25;
    p.h = p.w * ob.h / ob.w;
    p.x = (bb.empty() ? 0 : bb.x + bb.w / 2) - p.w / 2;
    p.y = (bb.empty() ? 0 : bb.y + bb.h / 2) - p.h / 2;
    m->pieces.push_back(p);
    worldmaps::attachByPosition(*m, p.id, v);
    wm_.piece = p.id;
    wmSave();
    flash(L"Placed \u201C" + w(o->name) + L"\u201D on the map: drag it to where it belongs, and use Larger and Smaller to fit its size.", 8);
}

// ---------------------------------------------------------------------------------------------- (0.169) selecting and labels

struct MI {
    std::wstring t;
    std::function<void()> fn;
    bool checked = false, enabled = true;
};
static void runMenu(HWND owner, const std::vector<MI>& items) {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].t.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        else AppendMenuW(m, MF_STRING | (items[i].checked ? MF_CHECKED : 0) | (items[i].enabled ? 0 : MF_GRAYED), 1 + (UINT)i, items[i].t.c_str());
    }
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, owner);
    DestroyMenu(m);
    if (cmd >= 1 && (size_t)cmd <= items.size() && items[(size_t)cmd - 1].fn) items[(size_t)cmd - 1].fn();
}

// The box round the selected pictures and layers, in map units.
static bool selBox(const worldmaps::Map& map, const std::vector<std::string>& sel, double& x, double& y, double& w, double& h) {
    bool any = false;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for (const auto& p : map.pieces) {
        if (std::find(sel.begin(), sel.end(), p.id) == sel.end()) continue;
        if (!any) { x0 = p.x; y0 = p.y; x1 = p.x + p.w; y1 = p.y + p.h; any = true; }
        else { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x + p.w); y1 = std::max(y1, p.y + p.h); }
    }
    x = x0; y = y0; w = x1 - x0; h = y1 - y0;
    return any;
}
// The eight handles round a box: 1 NW, 2 N, 3 NE, 4 E, 5 SE, 6 S, 7 SW, 8 W.
static void handlePoint(const Rect& b, int i, float& px, float& py) {
    const float mx = b.x + b.w / 2, my = b.y + b.h / 2;
    switch (i) {
        case 1: px = b.x; py = b.y; break;
        case 2: px = mx; py = b.y; break;
        case 3: px = b.right(); py = b.y; break;
        case 4: px = b.right(); py = my; break;
        case 5: px = b.right(); py = b.bottom(); break;
        case 6: px = mx; py = b.bottom(); break;
        case 7: px = b.x; py = b.bottom(); break;
        default: px = b.x; py = my; break;
    }
}
static int handleAt(const Rect& b, float x, float y) {
    for (int i = 1; i <= 8; ++i) {
        float px, py;
        handlePoint(b, i, px, py);
        if (std::abs(x - px) <= 7 && std::abs(y - py) <= 7) return i;
    }
    return 0;
}
static void reorderPieces(worldmaps::Map& m, const std::vector<std::string>& sel, int mode) {   // 0 front, 1 forward, 2 back, 3 backmost
    auto is = [&](const worldmaps::Piece& p) { return std::find(sel.begin(), sel.end(), p.id) != sel.end(); };
    if (mode == 0) std::stable_partition(m.pieces.begin(), m.pieces.end(), [&](const worldmaps::Piece& p) { return !is(p); });
    else if (mode == 3) std::stable_partition(m.pieces.begin(), m.pieces.end(), is);
    else if (mode == 1) { for (size_t i = m.pieces.size(); i-- > 1;) if (is(m.pieces[i - 1]) && !is(m.pieces[i])) std::swap(m.pieces[i - 1], m.pieces[i]); }
    else for (size_t i = 1; i < m.pieces.size(); ++i) if (is(m.pieces[i]) && !is(m.pieces[i - 1])) std::swap(m.pieces[i - 1], m.pieces[i]);
}

// A label: a dot on the spot, a line out to text that floats beside it, at the same size at any zoom. Returns the text's box.
Rect StudioApp::wmDrawLabel(float sx, float sy, float dx, float dy, const std::wstring& text, bool selected, bool linked) {
    const std::wstring shown = text.empty() ? std::wstring(L"Label") : text;
    const float tw = std::min(260.0f, gfx_.measureWidth(shown, Font::SmallStrong) + (linked ? 34.0f : 20.0f)), th = 26;
    const Rect tr{sx + dx - tw / 2, sy + dy - th / 2, tw, th};
    const float lx = std::clamp(sx, tr.x, tr.right()), ly = std::clamp(sy, tr.y, tr.bottom());
    const cjui::Color ink = pal_.ink;
    if (!(sx >= tr.x && sx <= tr.right() && sy >= tr.y && sy <= tr.bottom())) {
        gfx_.line(sx, sy, lx, ly, pal_.paper.withAlpha(0.9f), 4.0f);   // a pale edge so it reads on dark and light maps
        gfx_.line(sx, sy, lx, ly, ink, 1.5f);
    }
    gfx_.circle(sx, sy, 5.5f, pal_.paper, true);
    gfx_.circle(sx, sy, 3.5f, selected ? pal_.ribbon : ink, true);
    gfx_.fillRounded(tr, 7, pal_.surface.withAlpha(0.96f));
    gfx_.strokeRounded(tr, 7, selected ? pal_.ribbon : pal_.rule, selected ? 2.0f : 1.0f);
    gfx_.text(linked ? shown + L"  ↗" : shown, tr, Font::SmallStrong, ink, {Align::Center, false, true, true});
    return tr;
}

void StudioApp::wmSelectOnly(const std::string& id) {
    wm_.sel.clear();
    if (!id.empty()) wm_.sel.push_back(id);
    wm_.piece = id;
    wm_.label.clear();
    invalidate();
}

void StudioApp::wmAddLabel(double x, double y) {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    std::wstring text;
    if (!cjui::askText(hwnd(), L"New label", L"What does the label say? It floats beside the map with a line to this spot.", text, L"Add it") || text.empty()) return;
    worldmaps::Label l;
    l.id = worldmaps::newId();
    l.text = cjui::narrow(text);
    l.x = x;
    l.y = y;
    m->labels.push_back(l);
    wm_.tool = 0;
    wmSelectOnly({});
    wm_.label = l.id;
    wmSave();
}

void StudioApp::wmEditLabel(const std::string& id) {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    for (auto& l : m->labels)
        if (l.id == id) {
            std::wstring text = w(l.text);
            if (cjui::askText(hwnd(), L"Label", L"What does the label say?", text, L"OK") && !text.empty()) { l.text = cjui::narrow(text); wmSave(); }
        }
}

static double nowSecs() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// A gentle start and a gentle stop, as a flight in a globe viewer has.
static double smootherStep(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * t * (t * (t * 6 - 15) + 10);
}

void StudioApp::wmStop() {
    wm_.fly = false;
    wm_.follow = false;
    wm_.coast = false;
    wm_.tZoom = wm_.zoom;
}

// A flight to a view: eases in and out, and for a long way pulls back as it goes so the whole trip is seen.
void StudioApp::wmFly(double lon, double lat, float zoom) {
    wmStop();
    double dLon = lon - wm_.lon;
    while (dLon > 180) dLon -= 360;
    while (dLon < -180) dLon += 360;
    lat = std::clamp(lat, -90.0, 90.0);
    const double dist = std::hypot(dLon * std::cos(lat * 3.14159265358979 / 180), lat - wm_.lat);
    zoom = std::clamp(zoom, 1.0f, 6.0f);
    wm_.flyPlane = false;
    wm_.fa0 = wm_.lon; wm_.fb0 = wm_.lat; wm_.fz0 = wm_.zoom;
    wm_.fa1 = wm_.lon + dLon; wm_.fb1 = lat; wm_.fz1 = zoom;
    wm_.flyHop = std::clamp(dist / 100.0, 0.0, 1.0);
    wm_.flyDur = std::clamp(0.5 + dist / 90.0 * 1.1 + std::abs(std::log((double)zoom / wm_.zoom)) * 0.3, 0.55, 2.4);
    wm_.flyT0 = nowSecs();
    wm_.fly = true;
    wm_.spin = false;
    wm_.tZoom = zoom;
    invalidate();
}

void StudioApp::wmFlyPlane(double cx, double cy, float zoom) {
    wmStop();
    zoom = std::clamp(zoom, 1.0f, 16.0f);
    const double dx = (cx - wm_.cx) * wm_.scale, dy = (cy - wm_.cy) * wm_.scale;
    const double px = std::hypot(dx, dy);
    wm_.flyPlane = true;
    wm_.fa0 = wm_.cx; wm_.fb0 = wm_.cy; wm_.fz0 = wm_.zoom;
    wm_.fa1 = cx; wm_.fb1 = cy; wm_.fz1 = zoom;
    wm_.flyHop = 0;
    wm_.flyDur = std::clamp(0.45 + px / 2500.0 + std::abs(std::log((double)zoom / wm_.zoom)) * 0.3, 0.5, 1.8);
    wm_.flyT0 = nowSecs();
    wm_.fly = true;
    wm_.tZoom = zoom;
    invalidate();
}

void StudioApp::wmZoomBy(float factor, bool sphere) {
    if (wm_.fly) { wm_.fly = false; wm_.tZoom = wm_.zoom; }
    wm_.coast = false;
    wm_.tZoom = std::clamp(wm_.tZoom * factor, 1.0f, sphere ? 6.0f : 16.0f);
    invalidate();
}

void StudioApp::wmHome() {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    if (m->shape == "sphere") { wm_.tRoll = std::round(wm_.tRoll / 360.0) * 360.0; wm_.tRoll = 0; wmFly(0, 15, 1.0f); return; }
    const worldmaps::Rect bb = worldmaps::bounds(*m, wm_.view);
    if (bb.empty()) { wm_.tZoom = 1; invalidate(); return; }
    wmFlyPlane(bb.x + bb.w / 2, bb.y + bb.h / 2, 1.0f);
}

// One frame of the camera: a flight, or the zoom and centre easing to their targets, a drag's coasting, the slow spin.
void StudioApp::wmStepCamera(bool sphere) {
    const double now = nowSecs();
    const double dt = wm_.camT > 0 ? std::clamp(now - wm_.camT, 0.0, 0.05) : 0.016;
    wm_.camT = now;
    const float zmax = sphere ? 6.0f : 16.0f;
    if (std::abs(wm_.zoom - wm_.zoomSeen) > 1e-4f) { wm_.tZoom = wm_.zoom; wm_.fly = false; }   // something set the zoom outright
    bool moving = false;
    auto wrapLon = [](double v) { while (v > 180) v -= 360; while (v < -180) v += 360; return v; };
    if (wm_.fly) {
        double t = (now - wm_.flyT0) / wm_.flyDur;
        if (t >= 1) { t = 1; wm_.fly = false; }
        const double e = smootherStep(t);
        const double a = wm_.fa0 + (wm_.fa1 - wm_.fa0) * e, b = wm_.fb0 + (wm_.fb1 - wm_.fb0) * e;
        double z = std::exp(std::log((double)wm_.fz0) + (std::log((double)wm_.fz1) - std::log((double)wm_.fz0)) * e);
        const double sn = std::sin(3.14159265358979 * e);
        z = std::max(1.0, z / (1.0 + wm_.flyHop * 1.6 * sn * sn));
        if (wm_.flyPlane) { wm_.cx = a; wm_.cy = b; }
        else { wm_.lon = wrapLon(a); wm_.lat = std::clamp(b, -90.0, 90.0); }
        wm_.zoom = (float)std::clamp(z, 1.0, (double)zmax);
        if (!wm_.fly) wm_.zoom = wm_.fz1;
        moving = true;
    } else {
        if (wm_.follow && sphere && wm_.drag != 3) {
            const double k = 1 - std::exp(-9.0 * dt);
            const double dl = wrapLon(wm_.tLon - wm_.lon);
            wm_.lon = wrapLon(wm_.lon + dl * k);
            wm_.lat += (wm_.tLat - wm_.lat) * k;
            if (std::abs(dl) < 0.02 && std::abs(wm_.tLat - wm_.lat) < 0.02) wm_.follow = false;
            moving = true;
        }
        if (std::abs(wm_.tZoom - wm_.zoom) > 0.002f * wm_.zoom) {
            const double k = 1 - std::exp(-10.0 * dt);
            wm_.zoom = (float)std::exp(std::log((double)wm_.zoom) + (std::log((double)wm_.tZoom) - std::log((double)wm_.zoom)) * k);
            moving = true;
        } else wm_.zoom = wm_.tZoom;
        if (wm_.coast && sphere && wm_.drag != 3) {
            wm_.lon = wrapLon(wm_.lon + wm_.vLon * dt);
            wm_.lat = std::clamp(wm_.lat + wm_.vLat * dt, -90.0, 90.0);
            const double decay = std::exp(-3.0 * dt);
            wm_.vLon *= decay;
            wm_.vLat *= decay;
            if (std::hypot(wm_.vLon, wm_.vLat) < 1.5) { wm_.coast = false; wm_.vLon = wm_.vLat = 0; }
            moving = true;
        } else if (wm_.spin && sphere && wm_.drag == 0 && !wm_.follow) {
            wm_.lon = wrapLon(wm_.lon + 7.0 * dt);
            moving = true;
        }
    }
    if (std::abs(wm_.tRoll - wm_.roll) > 0.02) {   // the turn on the screen eases to its target
        wm_.roll += (wm_.tRoll - wm_.roll) * (1 - std::exp(-9.0 * dt));
        if (std::abs(wm_.tRoll - wm_.roll) <= 0.02) wm_.roll = wm_.tRoll;
        moving = true;
    }
    wm_.zoom = std::clamp(wm_.zoom, 1.0f, zmax);
    wm_.zoomSeen = wm_.zoom;
    if (moving) {
        wm_.lastMove = GetTickCount64();
        if (sphere) wm_.renderKey.clear();
        invalidate();
    }
}

void StudioApp::wmFlyToLabel(const std::string& id) {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    for (const auto& l : m->labels)
        if (l.id == id) {
            if (m->shape == "sphere") {
                double lon, lat;
                if (globe::labelLonLat(*m, wm_.view, l, lon, lat)) wmFly(lon, lat, std::max(wm_.zoom, 2.2f));
            } else {
                wmFlyPlane(l.x, l.y, std::max(wm_.zoom, 2.0f));
            }
            wm_.label = id;
            wm_.sel.clear();
            wm_.piece.clear();
            invalidate();
        }
}

void StudioApp::wmRemoveSelection() {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    const std::vector<worldmaps::Map> before = wm_.maps;
    if (!wm_.label.empty()) {
        m->labels.erase(std::remove_if(m->labels.begin(), m->labels.end(), [&](const worldmaps::Label& l) { return l.id == wm_.label; }), m->labels.end());
        wm_.label.clear();
        wmSave();
        flashUndo(L"Removed the label.", [this, before] { wm_.maps = before; wmSave(); });
        return;
    }
    if (wm_.sel.empty()) return;
    const std::vector<std::string> gone = wm_.sel;
    m->pieces.erase(std::remove_if(m->pieces.begin(), m->pieces.end(), [&](const worldmaps::Piece& p) { return std::find(gone.begin(), gone.end(), p.id) != gone.end(); }), m->pieces.end());
    for (auto& p : m->pieces) if (std::find(gone.begin(), gone.end(), p.attach) != gone.end()) p.attach.clear();
    wm_.sel.clear();
    wm_.piece.clear();
    wmSave();
    flashUndo(gone.size() > 1 ? L"Took the pictures off the map. They stay in Artwork." : L"Took the picture off the map. It stays in Artwork.", [this, before] { wm_.maps = before; wmSave(); });
}

bool StudioApp::wmKey(WPARAM vk, bool ctrl, bool shift) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || GetFocus() != hwnd()) return false;
    worldmaps::Map* m = wmCurrent();
    if (!m) return false;
    const bool plane = m->shape != "sphere";
    if (vk == VK_DELETE || vk == VK_BACK) {
        if (wm_.label.empty() && wm_.sel.empty()) return false;
        wmRemoveSelection();
        return true;
    }
    if (vk == VK_SPACE) { wmStop(); wm_.spin = false; return false; }   // stops what is moving; Space still held is the hand
    if (vk == VK_ESCAPE && wm_.full) { wm_.full = false; invalidate(); return true; }
    if (!ctrl && vk == 'F') { wm_.full = !wm_.full; invalidate(); return true; }
    if (!ctrl && (vk == VK_OEM_PLUS || vk == VK_ADD)) { wmZoomBy(1.4f, !plane); return true; }
    if (!ctrl && (vk == VK_OEM_MINUS || vk == VK_SUBTRACT)) { wmZoomBy(1 / 1.4f, !plane); return true; }
    if (!ctrl && !plane && (vk == 'Q' || vk == 'E')) { wm_.tRoll += vk == 'Q' ? -15.0 : 15.0; invalidate(); return true; }
    if (!ctrl && (vk == 'R' || vk == 'N')) { wmHome(); return true; }
    if (!ctrl && !plane && (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && wm_.sel.empty() && wm_.label.empty()) {
        // Arrow keys turn the globe, a step that is smaller the closer in it is.
        if (!wm_.follow) { wm_.tLon = wm_.lon; wm_.tLat = wm_.lat; }
        wm_.fly = false;
        wm_.coast = false;
        const double step = (shift ? 30.0 : 12.0) / std::max(1.0f, wm_.zoom);
        wm_.tLon += vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0;
        wm_.tLat = std::clamp(wm_.tLat + (vk == VK_UP ? step : vk == VK_DOWN ? -step : 0), -90.0, 90.0);
        wm_.follow = true;
        invalidate();
        return true;
    }
    if (vk == VK_ESCAPE) {
        if (wm_.rA) { wm_.rA = wm_.rB = false; invalidate(); return true; }
        if (wm_.tool != 0) { wm_.tool = 0; invalidate(); return true; }
        if (!wm_.label.empty() || !wm_.sel.empty()) { wmSelectOnly({}); return true; }
        return false;
    }
    if (ctrl && vk == 'A' && plane) {
        wm_.sel.clear();
        for (const auto* p : worldmaps::shown(*m, wm_.view)) wm_.sel.push_back(p->id);
        for (const auto* p : worldmaps::layersShown(*m, wm_.view)) if (!p->locked) wm_.sel.push_back(p->id);
        wm_.piece = wm_.sel.empty() ? std::string() : wm_.sel.back();
        wm_.label.clear();
        invalidate();
        return true;
    }
    if (!ctrl && (vk == 'V' || vk == 'H' || vk == 'L' || vk == 'M')) { wm_.tool = vk == 'V' ? 0 : vk == 'H' ? 1 : vk == 'L' ? 2 : 3; invalidate(); return true; }
    if (!ctrl && (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && plane && wm_.scale > 0) {
        const double step = (shift ? 10.0 : 1.0) / wm_.scale;
        const double dx = vk == VK_LEFT ? -step : vk == VK_RIGHT ? step : 0, dy = vk == VK_UP ? -step : vk == VK_DOWN ? step : 0;
        bool moved = false;
        if (!wm_.label.empty()) {
            for (auto& l : m->labels) if (l.id == wm_.label) { l.x += dx; l.y += dy; moved = true; }
        } else {
            std::set<std::string> ids(wm_.sel.begin(), wm_.sel.end());
            for (const auto& p : m->pieces) if (ids.count(p.id) && !p.attach.empty()) {}   // (a layer on a selected picture goes with it below)
            for (auto& p : m->pieces)
                if ((ids.count(p.id) && !p.locked) || (!p.attach.empty() && ids.count(p.attach))) { p.x += dx; p.y += dy; moved = true; }
        }
        if (moved) wmSave();
        return moved;
    }
    return false;
}

LPCWSTR StudioApp::wmCursorName() {
    switch (wm_.cursor) {
        case 1: return IDC_SIZEALL;
        case 2: return IDC_SIZENWSE;
        case 3: return IDC_SIZENESW;
        case 4: return IDC_SIZENS;
        case 5: return IDC_SIZEWE;
        case 6: return IDC_HAND;
        case 7: return IDC_CROSS;
        default: return nullptr;
    }
}

void StudioApp::drawWorldMaps(const Rect& r) {
    wmReload();
    worldmaps::Map* map = wmCurrent();
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    float y = r.y + 18;
    const Rect board{r.x + 8, r.y + 8, r.w - 16, r.h - 16};   // the globe or map fills the page; the controls float over it (0.173)
    // A pill button: filled when on.
    auto pill = [&](const std::string& id, float x, float py, const std::wstring& t, bool on, std::function<void()> fn, bool danger = false) -> float {
        const float cw = gfx_.measureWidth(t, Font::Small) + 24;
        const Rect b{x, py, cw, 28};
        addHit(id, b, std::move(fn));
        const float hv = hoverAmount(id);
        gfx_.fillRounded(b, 14, on ? pal_.ribbon : pal_.surface.mix(pal_.sunken, 0.5f * hv));
        if (!on) gfx_.strokeRounded(b, 14, danger && hv > 0.01f ? pal_.ribbon : pal_.rule);
        gfx_.text(t, b, Font::Small, on ? pal_.paper : pal_.ink, {Align::Center, false, true, true});
        return cw + 8;
    };
    // ---- the top card: back, which map, what can be done to the map as a whole, find, full screen
    auto drawTop = [&]() {
        const float fy = wm_.full ? r.y + 14 : r.y + 18, y = fy;
        const float cardW = std::min(r.w - 32, 640.0f);
        const Rect card{r.x + 16, fy - 6, cardW, 40};
        softShadow(card, 12, 0.8f);
        gfx_.fillRounded(card, 12, pal_.surface.withAlpha(0.94f));
        gfx_.strokeRounded(card, 12, pal_.rule);
        linkText("wm:back", card.x + 12, y + 4, wm_.full ? L"Exit full screen" : L"‹ World", [this] { if (wm_.full) wm_.full = false; else wm_.open = false; invalidate(); });
        float x = card.x + (wm_.full ? 140.0f : 78.0f);
        x += 0;
        const std::wstring cur = map ? w(map->name) : L"No maps yet";
        x += pill("wm:pick", x, y, cur + L"  ▾", false, [this] {
            std::vector<MI> items;
            auto realmName = [this](const Id& id) { const Entry* e = lib_->entry(id); return e && !e->deleted ? e->name : std::string(); };
            for (size_t i = 0; i < wm_.maps.size(); ++i) {
                const std::string rn = realmName(wm_.maps[i].realm);
                const std::string mid = wm_.maps[i].id;
                items.push_back({w(wm_.maps[i].name) + (rn.empty() ? L"" : L"  (" + w(rn) + L")"), [this, mid] {
                                     wm_.map = mid; wm_.view.clear(); wmSelectOnly({}); wm_.zoom = 1; invalidate();
                                 }, mid == wm_.map});
            }
            std::set<Id> has;
            for (const auto& m2 : wm_.maps) if (!m2.realm.empty()) has.insert(m2.realm);
            bool first = true;
            for (const Entry* e : lib_->entriesOf(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                if (e->kind == "realm" && !has.count(e->id)) {
                    if (first && !items.empty()) items.push_back({});
                    first = false;
                    const Id rid = e->id;
                    items.push_back({L"+ Make a map for " + w(e->name), [this, rid] {
                                         const Entry* re = lib_->entry(rid);
                                         worldmaps::Map nm;
                                         nm.id = worldmaps::newId();
                                         nm.name = re ? re->name : "Map";
                                         nm.realm = rid;
                                         wm_.maps.push_back(nm);
                                         wm_.map = nm.id;
                                         wm_.view.clear();
                                         wmSelectOnly({});
                                         wmSave();
                                     }});
                }
            if (items.empty()) return;
            runMenu(hwnd(), items);
        });
        x += pill("wm:mapmenu", x, y, L"Map  ▾", false, [this] {
            worldmaps::Map* m = wmCurrent();
            std::vector<MI> items;
            items.push_back({L"New map…", [this] {
                std::wstring name = L"The world";
                if (const World* wd = lib_->world(wb_.world)) name = w(wd->name);
                if (!wm_.maps.empty()) name = L"Map " + std::to_wstring(wm_.maps.size() + 1);
                if (!cjui::askText(hwnd(), L"New map", L"What is this map called? You can make it a globe afterwards.", name, L"Make it")) return;
                worldmaps::Map nm;
                nm.id = worldmaps::newId();
                nm.name = cjui::narrow(name).empty() ? "Map" : cjui::narrow(name);
                wm_.maps.push_back(nm);
                wm_.map = nm.id;
                wm_.view.clear();
                wmSelectOnly({});
                wmSave();
            }});
            if (m) {
                items.push_back({L"Rename…", [this] {
                    worldmaps::Map* mm = wmCurrent();
                    if (!mm) return;
                    std::wstring name = w(mm->name);
                    if (!cjui::askText(hwnd(), L"Rename the map", L"Map name", name, L"Rename") || name.empty()) return;
                    mm->name = cjui::narrow(name);
                    wmSave();
                }});
                items.push_back({});
                const bool globeNow = m->shape == "sphere";
                items.push_back({L"A flat map you pan and zoom", [this] { if (auto* mm = wmCurrent()) { mm->shape = "plane"; wm_.zoom = 1; wm_.texKey.clear(); wm_.arrange = false; wmSave(); } }, !globeNow});
                items.push_back({L"A globe: the map wrapped round a sphere", [this] { if (auto* mm = wmCurrent()) { mm->shape = "sphere"; wm_.zoom = 1; wm_.texKey.clear(); wm_.arrange = false; wmSave(); } }, globeNow});
                if (globeNow) items.push_back({L"Globe settings…", [this] { wmGlobeMenu(); }});
                else items.push_back({L"Wraps east to west", [this] { if (auto* mm = wmCurrent()) { mm->wrap = !mm->wrap; wmSave(); } }, m->wrap});
                items.push_back({});
                const Entry* re = lib_->entry(m->realm);
                items.push_back({re && !re->deleted ? L"Realm: " + w(re->name) + L"…" : L"Give it to a realm or plane…", [this] {
                    worldmaps::Map* mm = wmCurrent();
                    if (!mm) return;
                    std::vector<PickItem> items;
                    auto add = [&](const std::wstring& label, bool cur, Id rid) {
                        PickItem it;
                        it.label = label;
                        it.current = cur;
                        it.act = [this, rid] { if (auto* m2 = wmCurrent()) { m2->realm = rid; wmSave(); } };
                        items.push_back(std::move(it));
                    };
                    add(L"None (the world's own map)", mm->realm.empty(), Id{});
                    for (const Entry* e : lib_->entriesOf(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                        if (e->kind == "realm") add(w(e->name), e->id == mm->realm, e->id);
                    if (items.size() == 1) { flash(L"Add a realm or plane to the bible first, then give it a map here.", 7); return; }
                    openPicker(L"Which realm or plane is this map of?", std::move(items));
                }});
                items.push_back({});
                items.push_back({L"Delete the map…", [this] {
                    worldmaps::Map* mm = wmCurrent();
                    if (!mm) return;
                    if (cjui::messageBox(hwnd(), L"Delete the map “" + w(mm->name) + L"”? Its pictures stay in Artwork.", L"Delete the map", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                    const std::vector<worldmaps::Map> before = wm_.maps;
                    wm_.maps.erase(std::remove_if(wm_.maps.begin(), wm_.maps.end(), [&](const worldmaps::Map& x2) { return x2.id == wm_.map; }), wm_.maps.end());
                    wm_.map = wm_.maps.empty() ? std::string() : wm_.maps.front().id;
                    wmSelectOnly({});
                    wmSave();
                    flashUndo(L"Deleted the map.", [this, before] { wm_.maps = before; wm_.map = before.front().id; wmSave(); });
                }});
            }
            runMenu(hwnd(), items);
        });
        if (map) {
            x += pill("wm:find", x, y, L"Find  ▾", false, [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                std::vector<PickItem> items;
                for (const auto& l : m->labels) {
                    if (l.text.empty()) continue;
                    PickItem it;
                    it.label = w(l.text);
                    it.act = [this, id = l.id] { wm_.label = id; wmFlyToLabel(id); invalidate(); };
                    items.push_back(std::move(it));
                }
                if (items.empty()) { flash(L"No labels yet. Choose the Label tool and click the map.", 4); return; }
                openPicker(L"Fly to a label", std::move(items));
            });
        }
    };
    if (!map) {
        drawTop();
        y = r.y + 70;
        y += gfx_.text(L"A map is built from one or more pictures placed side by side (two halves of a world, a large map drawn in sections), with views to switch between: terrain, political, a map as it stood in an earlier era. Pictures keep their transparency and stay sharp at any zoom. Labels point at places. Make a map with Map ▾ → New map.",
                       {r.x + pad, y, std::min(r.w - pad * 2, 680.0f), 90}, Font::Small, pal_.inkFaint) + 12;
        wm_.board = {};
        gfx_.popClip();
        return;
    }
    const bool sphere = map->shape == "sphere";
    wmStepCamera(sphere);
    // Drop what's selected that is gone.
    wm_.sel.erase(std::remove_if(wm_.sel.begin(), wm_.sel.end(), [&](const std::string& id) {
        return std::none_of(map->pieces.begin(), map->pieces.end(), [&](const worldmaps::Piece& p) { return p.id == id; });
    }), wm_.sel.end());
    if (!wm_.label.empty() && std::none_of(map->labels.begin(), map->labels.end(), [&](const worldmaps::Label& l) { return l.id == wm_.label; })) wm_.label.clear();
    if (wm_.sel.empty()) wm_.piece.clear();
    const std::string curView = map->views.empty() ? std::string() : (std::any_of(map->views.begin(), map->views.end(), [&](const worldmaps::View& v) { return v.id == wm_.view; }) ? wm_.view : map->views.front().id);
    // ---- the floating controls (0.173): drawn over the globe or map after it, so they win the mouse
    auto drawStrip = [&]() {
        const float sx = board.x + 10, sy = board.y + 58, bw = 40;
        const int n = 5 + (sphere ? 1 : 0);
        const Rect panel{sx - 4, sy - 4, bw + 8, n * (bw + 2) + 18};
        softShadow(panel, 12, 0.8f);
        gfx_.fillRounded(panel, 12, pal_.surface.withAlpha(0.94f));
        gfx_.strokeRounded(panel, 12, pal_.rule);
        addHit("wm:cardbg2", panel, [] {});
        float by = sy;
        auto button = [&](const std::string& id, bool on, const wchar_t* tip, std::function<void()> fn, std::function<void(float, float, Color)> icon) {
            const Rect b{sx, by, bw, bw};
            addHit(id, b, std::move(fn));
            tooltip(id, tip);
            if (on) gfx_.fillRounded(b, 10, pal_.ribbon);
            else gfx_.fillRounded(b, 10, pal_.sunken.withAlpha(0.85f * hoverAmount(id)));
            icon(b.x + bw / 2, b.y + bw / 2, on ? pal_.paper : pal_.ink);
            by += bw + 2;
        };
        button("wm:tool0", wm_.tool == 0, L"Select, move and resize pictures (V)", [this] { wm_.tool = 0; invalidate(); },
               [&](float cx, float cy, Color c) {
                   gfx_.path({{{cx - 5, cy - 8, true}, {cx - 5, cy + 7, true}, {cx - 1.5f, cy + 3.5f, true}, {cx + 1.5f, cy + 10, true}, {cx + 4, cy + 9, true},
                               {cx + 1, cy + 2.5f, true}, {cx + 6, cy + 2.5f, true}}}, c, true);
               });
        button("wm:tool1", wm_.tool == 1, L"Move about: drag to pan the map, or turn the globe (H, or hold Space)", [this] { wm_.tool = 1; invalidate(); },
               [&](float cx, float cy, Color c) {
                   gfx_.fillRounded({cx - 8, cy - 1, 16, 10}, 4, c);
                   for (int i = 0; i < 4; ++i) gfx_.fillRounded({cx - 8 + i * 4.2f, cy - 9 + (i == 1 || i == 2 ? -1.5f : 0.0f), 3.2f, 11}, 1.6f, c);
                   gfx_.fillRounded({cx - 11, cy + 0.5f, 5, 3.2f}, 1.6f, c);
               });
        button("wm:tool2", wm_.tool == 2, L"Click the map to put a label with a line to that spot (L)", [this] { wm_.tool = 2; invalidate(); },
               [&](float cx, float cy, Color c) {
                   gfx_.circle(cx, cy - 3, 6, c, true);
                   gfx_.line(cx, cy + 2, cx, cy + 10, c, 2.0f);
                   gfx_.circle(cx, cy - 3, 2.2f, wm_.tool == 2 ? pal_.ribbon : pal_.surface, true);
               });
        button("wm:tool3", wm_.tool == 3, L"Measure a distance: click two places (M)", [this] { wm_.tool = 3; invalidate(); },
               [&](float cx, float cy, Color c) {
                   gfx_.line(cx - 9, cy + 5, cx + 9, cy - 5, c, 2.0f);
                   for (int k = -2; k <= 2; ++k) gfx_.line(cx + k * 3.6f - 1.0f, cy - k * 2.0f + 2.5f, cx + k * 3.6f + 1.0f, cy - k * 2.0f - 1.5f + (k % 2 ? 0.0f : -1.5f), c, 1.4f);
               });
        button("wm:add", false, L"Add pictures, a layer, another map or a label", [this] {
                   runMenu(hwnd(), {{L"Pictures to the map…", [this] { wmAddPicture(); }},
                                    {L"A picture as a layer (borders, roads, names)…", [this] { wmAddPicture(true); }},
                                    {L"Another map, placed on this one…", [this] { wmPlaceMap(); }},
                                    {},
                                    {L"A label (then click the map)", [this] { wm_.tool = 2; invalidate(); }}});
               },
               [&](float cx, float cy, Color c) { gfx_.line(cx - 8, cy, cx + 8, cy, c, 2.2f); gfx_.line(cx, cy - 8, cx, cy + 8, c, 2.2f); });
        if (sphere)
            button("wm:arrange", wm_.arrange, L"Arrange pictures: drag them over the globe, the wheel scales them", [this] { wm_.arrange = !wm_.arrange; wmSelectOnly({}); invalidate(); },
                   [&](float cx, float cy, Color c) {
                       gfx_.line(cx - 9, cy, cx + 9, cy, c, 2.0f);
                       gfx_.line(cx, cy - 9, cx, cy + 9, c, 2.0f);
                       for (int sgn = -1; sgn <= 1; sgn += 2) {
                           gfx_.line(cx + sgn * 9, cy, cx + sgn * 5.5f, cy - 3, c, 1.8f);
                           gfx_.line(cx + sgn * 9, cy, cx + sgn * 5.5f, cy + 3, c, 1.8f);
                           gfx_.line(cx, cy + sgn * 9, cx - 3, cy + sgn * 5.5f, c, 1.8f);
                           gfx_.line(cx, cy + sgn * 9, cx + 3, cy + sgn * 5.5f, c, 1.8f);
                       }
                   });
    };
    // The views as chips along the bottom.
    auto drawViews = [&]() {
        float total = 0;
        for (const auto& v : map->views) total += gfx_.measureWidth(w(v.name), Font::Small) + 32;
        total += gfx_.measureWidth(L"+ View", Font::Small) + 32;
        if (!map->views.empty()) total += gfx_.measureWidth(L"View  ▾", Font::Small) + 32;
        total = std::min(total, board.w - 32);
        const float y = board.bottom() - 46;
        const Rect strip{board.x + (board.w - total) / 2 - 10, y - 5, total + 12, 38};
        softShadow(strip, 14, 0.8f);
        gfx_.fillRounded(strip, 14, pal_.surface.withAlpha(0.94f));
        gfx_.strokeRounded(strip, 14, pal_.rule);
        addHit("wm:cardbg3", strip, [] {});
        float x = strip.x + 8;
        for (const worldmaps::View& v : map->views) {
            const bool on = v.id == curView;
            x += pill("wm:view:" + v.id, x, y, w(v.name), on, [this, vid = v.id] { wm_.view = vid; wmSelectOnly({}); invalidate(); });
        }
        x += pill("wm:addview", x, y, L"+ View", false, [this] {
            worldmaps::Map* m = wmCurrent();
            if (!m) return;
            std::wstring name = m->views.empty() ? L"Terrain" : L"View " + std::to_wstring(m->views.size() + 1);
            if (!cjui::askText(hwnd(), L"New view", L"A view is a way of seeing the same place: Terrain, Political, Night, or the map as it was in an earlier era. Pictures you add while it's shown belong to it; a picture can also be put in every view.", name, L"Make it")) return;
            worldmaps::View v{worldmaps::newId(), cjui::narrow(name).empty() ? "View" : cjui::narrow(name)};
            if (m->views.empty()) for (auto& p : m->pieces) p.view.clear();   // the first view takes the pictures the map already has
            m->views.push_back(v);
            wm_.view = v.id;
            wmSelectOnly({});
            wmSave();
        });
        if (!map->views.empty())
            x += pill("wm:viewmenu", x, y, L"View  ▾", false, [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m || m->views.empty()) return;
                const std::string vid = wm_.view.empty() ? m->views.front().id : wm_.view;
                runMenu(hwnd(), {{L"Rename this view…", [this, vid] {
                                      if (auto* mm = wmCurrent())
                                          for (auto& v : mm->views)
                                              if (v.id == vid) {
                                                  std::wstring name = w(v.name);
                                                  if (cjui::askText(hwnd(), L"Rename the view", L"View name", name, L"Rename") && !name.empty()) { v.name = cjui::narrow(name); wmSave(); }
                                              }
                                  }},
                                 {L"Remove this view and its pictures…", [this, vid] {
                                      auto* mm = wmCurrent();
                                      if (!mm) return;
                                      if (cjui::messageBox(hwnd(), L"Remove this view and the pictures made for it? The pictures stay in Artwork.", L"Remove the view", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                                      const std::vector<worldmaps::Map> before = wm_.maps;
                                      worldmaps::removeView(*mm, vid);
                                      wm_.view.clear();
                                      wmSelectOnly({});
                                      wmSave();
                                      flashUndo(L"Removed the view.", [this, before] { wm_.maps = before; wmSave(); });
                                  }}});
            });
    };
    // The Measure tool's card: the distance between its two points and how long it takes to travel.
    auto drawReadout = [&]() {
        const Rect card{board.x + 16, board.bottom() - 96, board.w - 32, 40};
        softShadow(card, 12, 0.8f);
        gfx_.fillRounded(card, 12, pal_.surface.withAlpha(0.94f));
        gfx_.strokeRounded(card, 12, pal_.rule);
        addHit("wm:cardbg5", card, [] {});
        const std::wstring scaleBtn = L"Scale…";
        const float bw = gfx_.measureWidth(scaleBtn, Font::Small) + 24;
        pill("wm:scale", card.right() - 12 - bw, card.y + 6, scaleBtn, false, [this] {
            worldmaps::Map* mm = wmCurrent();
            if (!mm) return;
            const bool globe = mm->shape == "sphere";
            std::wstring v = mm->size > 0 ? w(worldmaps::formatDistance(mm->size, mm->unit)) : std::wstring();
            if (!cjui::askText(hwnd(), globe ? L"How big is this world?" : L"How big is this map?",
                               globe ? L"How far is it all the way round? For example 24901 miles or 40000 km. Travel times need miles, kilometres or leagues; any other word works for distances."
                                     : L"How far is it from the left edge to the right edge? For example 800 miles. Travel times need miles, kilometres or leagues; any other word works for distances.",
                               v, L"Set the scale")) return;
            double sz;
            std::string un;
            if (!worldmaps::parseScale(cjui::narrow(v), sz, un)) { flash(L"Start with a number, like 800 miles.", 5); return; }
            mm->size = sz;
            mm->unit = un;
            wmSave();
        });
        std::wstring msg;
        if (map->size <= 0) msg = L"Set how big this " + std::wstring(sphere ? L"world" : L"map") + L" is to measure distances.";
        else if (!wm_.rA) msg = L"Click where to start.";
        else if (!wm_.rB) msg = L"Click where to end.";
        else {
            const worldmaps::Rect bb2 = worldmaps::bounds(*map, wm_.view);
            const double d = sphere ? worldmaps::globeDistance(*map, wm_.rax, wm_.ray, wm_.rbx, wm_.rby) : worldmaps::planeDistance(*map, bb2, wm_.rax, wm_.ray, wm_.rbx, wm_.rby);
            msg = w(worldmaps::formatDistance(d, map->unit));
            for (const auto& t : worldmaps::travelTimes(d, map->unit)) msg += L"   ·   " + w(t.how) + L": " + w(worldmaps::formatDays(t.days));
        }
        gfx_.text(msg, {card.x + 14, card.y, card.w - bw - 40, card.h}, Font::Small, pal_.ink, {Align::Left, false, true, true});
    };
    // What the selection can do: a card over the bottom of the page, or a hint when nothing is picked.
    auto drawSelection = [&]() {
        const worldmaps::Label* lab = nullptr;
        for (const auto& l : map->labels) if (l.id == wm_.label) lab = &l;
        std::vector<const worldmaps::Piece*> picked;
        for (const auto& p : map->pieces) if (wmSelected(p.id)) picked.push_back(&p);
        const bool allLayers = !picked.empty() && std::all_of(picked.begin(), picked.end(), [](const worldmaps::Piece* p) { return p->layer; });
        const bool have = lab || !picked.empty();
        const Rect card{board.x + 16, board.bottom() - 96, board.w - 32, 40};
        if (have) {
            softShadow(card, 12, 0.8f);
            gfx_.fillRounded(card, 12, pal_.surface.withAlpha(0.94f));
            gfx_.strokeRounded(card, 12, pal_.rule);
            addHit("wm:cardbg", card, [] {});
        }
        float x = card.x + 12;
        const float y = card.y + 6;
        if (lab) {
            const std::wstring nm = w(lab->text.empty() ? std::string("Label") : lab->text);
            const float nw = std::min(220.0f, gfx_.measureWidth(nm, Font::SmallStrong));
            gfx_.text(nm, {x, y + 4, nw, 20}, Font::SmallStrong, pal_.ink, {Align::Left, false, true});
            x += nw + 18;
            x += pill("wm:lbl:edit", x, y, L"Edit text…", false, [this, id = lab->id] { wmEditLabel(id); });
            x += pill("wm:lbl:link", x, y, lab->entry.empty() ? L"Link to a page…" : L"Linked ▾", !lab->entry.empty(), [this, id = lab->id] {
                std::vector<MI> items;
                items.push_back({L"No link", [this, id] { if (auto* m = wmCurrent()) for (auto& l : m->labels) if (l.id == id) { l.entry.clear(); wmSave(); } }});
                std::vector<const Entry*> es;
                for (const Entry* e : lib_->entriesOf(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                    if (!e->deleted && (e->kind == "place" || e->kind == "realm")) es.push_back(e);
                std::sort(es.begin(), es.end(), [](const Entry* a, const Entry* b) { return a->name < b->name; });
                if (es.size() > 40) es.resize(40);
                if (!es.empty()) items.push_back({});
                for (const Entry* e : es) {
                    const Id eid = e->id;
                    items.push_back({w(e->name), [this, id, eid] { if (auto* m = wmCurrent()) for (auto& l : m->labels) if (l.id == id) { l.entry = eid; wmSave(); } }});
                }
                runMenu(hwnd(), items);
            });
            if (!lab->entry.empty()) x += pill("wm:lbl:open", x, y, L"Open the page ›", false, [this, e = lab->entry] { wm_.open = false; openEntry(e); });
            x += pill("wm:lbl:hide", x, y, lab->visible ? L"Hide" : L"Show", false, [this, id = lab->id] { if (auto* m = wmCurrent()) for (auto& l : m->labels) if (l.id == id) { l.visible = !l.visible; wmSave(); } });
            x += pill("wm:lbl:remove", x, y, L"Remove", false, [this] { wmRemoveSelection(); }, true);
        } else if (!picked.empty()) {
            const std::wstring nm = picked.size() == 1 ? w(picked[0]->name.empty() ? std::string(picked[0]->layer ? "Layer" : "Picture") : picked[0]->name) : std::to_wstring(picked.size()) + L" selected";
            const float nw = std::min(220.0f, gfx_.measureWidth(nm, Font::SmallStrong));
            gfx_.text(nm, {x, y + 4, nw, 20}, Font::SmallStrong, pal_.ink, {Align::Left, false, true});
            x += nw + 18;
            x += pill("wm:arr", x, y, L"Arrange  ▾", false, [this] {
                runMenu(hwnd(), {{L"Bring to front", [this] { if (auto* m = wmCurrent()) { reorderPieces(*m, wm_.sel, 0); wmSave(); } }},
                                 {L"Bring forward", [this] { if (auto* m = wmCurrent()) { reorderPieces(*m, wm_.sel, 1); wmSave(); } }},
                                 {L"Send backward", [this] { if (auto* m = wmCurrent()) { reorderPieces(*m, wm_.sel, 2); wmSave(); } }},
                                 {L"Send to back", [this] { if (auto* m = wmCurrent()) { reorderPieces(*m, wm_.sel, 3); wmSave(); } }}});
            });
            if (allLayers) {
                const bool locked = std::all_of(picked.begin(), picked.end(), [](const worldmaps::Piece* p) { return p->locked; });
                x += pill("wm:lock", x, y, locked ? L"Unlock" : L"Lock", locked, [this, locked] {
                    if (auto* m = wmCurrent()) for (auto& p : m->pieces) if (wmSelected(p.id)) p.locked = !locked;
                    wmSave();
                });
                x += pill("wm:fade", x, y, L"Opacity  ▾", false, [this] {
                    std::vector<PickItem> items;
                    const wchar_t* names[4] = {L"Solid (100%)", L"75%", L"50%", L"25%"};
                    const double vals[4] = {1.0, 0.75, 0.5, 0.25};
                    for (int k = 0; k < 4; ++k) {
                        PickItem it;
                        it.label = names[k];
                        it.act = [this, v = vals[k]] {
                            if (auto* m = wmCurrent()) for (auto& p : m->pieces) if (wmSelected(p.id)) p.opacity = v;
                            wmSave();
                        };
                        items.push_back(std::move(it));
                    }
                    openPicker(L"How solid is the layer?", std::move(items));
                });
                x += pill("wm:fadein", x, y, L"Appears on zoom  ▾", false, [this] {
                    std::vector<PickItem> items;
                    const wchar_t* names[4] = {L"Always shown", L"When zoomed in to 2×", L"When zoomed in to 4×", L"When zoomed in to 8×"};
                    const int vals[4] = {0, 2, 4, 8};
                    for (int k = 0; k < 4; ++k) {
                        PickItem it;
                        it.label = names[k];
                        it.act = [this, v = vals[k]] {
                            if (auto* m = wmCurrent()) for (auto& p : m->pieces) if (wmSelected(p.id)) p.fadeIn = v;
                            wmSave();
                        };
                        items.push_back(std::move(it));
                    }
                    openPicker(L"When does the layer appear?", std::move(items));
                });
                if (picked.size() == 1 && !picked[0]->submap.empty())
                    x += pill("wm:openmap", x, y, L"Open that map ›", false, [this, id = picked[0]->submap] { wm_.map = id; wm_.view.clear(); wmSelectOnly({}); wm_.zoom = 1; invalidate(); });
            }
            if (!map->views.empty())
                x += pill("wm:inview", x, y, L"Which view  ▾", false, [this] {
                    worldmaps::Map* m = wmCurrent();
                    if (!m) return;
                    std::vector<MI> items;
                    items.push_back({L"Every view", [this] { if (auto* mm = wmCurrent()) { for (auto& p : mm->pieces) if (wmSelected(p.id)) p.view.clear(); wmSave(); } }});
                    for (const auto& v : m->views) {
                        const std::string vid = v.id;
                        items.push_back({L"Only in " + w(v.name), [this, vid] { if (auto* mm = wmCurrent()) { for (auto& p : mm->pieces) if (wmSelected(p.id)) p.view = vid; wmSave(); } }});
                    }
                    runMenu(hwnd(), items);
                });
            if (picked.size() == 1 && picked[0]->submap.empty())
                x += pill("wm:drawing", x, y, L"Edit in Drawing", false, [this, pid = picked[0]->id] {
                    commitFields();
                    wmSave();   // so Drawing finds the map as it is now
                    openInDrawing("--piece", scope(wb_.world, wb_.book) + "," + wm_.map + "," + pid);
                });
            x += pill("wm:remove", x, y, L"Remove", false, [this] { wmRemoveSelection(); }, true);
        } else {
            std::wstring hint = wm_.tool == 2 ? L"Click the map where the label should point."
                              : wm_.tool == 1 ? L"Drag to move about. The wheel zooms."
                              : sphere ? (wm_.arrange ? L"Click a picture to select it; drag it over the globe; the wheel scales it. Drag the sea to turn the globe."
                                                      : L"Drag to turn the globe. The wheel zooms. Click a label to select it.")
                                       : L"Click a picture to select it; drag to move, drag the handles to resize. Drag in the empty space to select several. Hold Space to move about.";
            if (wm_.tool == 3) { drawReadout(); return; }
            const float hw = std::min(board.w - 32, gfx_.measureWidth(hint, Font::Small) + 28);
            const Rect hc{board.x + 16, board.bottom() - 90, hw, 28};
            gfx_.fillRounded(hc, 14, pal_.surface.withAlpha(0.9f));
            gfx_.text(hint, hc, Font::Small, pal_.inkFaint, {Align::Center, false, true, true});
        }
    };
    // ---- the board
    wm_.board = board;
    wm_.labelHits.clear();
    gfx_.fillRounded(board, 10, pal_.sunken.mix(pal_.paper, 0.45f));
    const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
    auto labelOn = [&](const worldmaps::Label& l) { return l.visible && (l.view.empty() || curView.empty() || l.view == curView); };
    gfx_.pushClip(board);
    if (sphere) {
        wmDrawGlobe(board, *map);
    } else if (bb.empty()) {
        gfx_.text(L"No pictures yet. Add one, or several to place side by side. Layers go over a map’s own pictures.", board, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
    } else {
        const float fit = (float)std::min((board.w - 24) / bb.w, (board.h - 24) / bb.h);
        wm_.fit = fit;
        wm_.scale = fit * wm_.zoom;
        if (wm_.zoom <= 1.0001f && wm_.drag != 1) { wm_.cx = bb.x + bb.w / 2; wm_.cy = bb.y + bb.h / 2; }
        if (!map->wrap) {   // keep the map covering the board
            const double halfW = board.w / 2 / wm_.scale, halfH = board.h / 2 / wm_.scale;
            wm_.cx = bb.w * wm_.scale <= board.w ? bb.x + bb.w / 2 : std::clamp(wm_.cx, bb.x + halfW, bb.x + bb.w - halfW);
            wm_.cy = bb.h * wm_.scale <= board.h ? bb.y + bb.h / 2 : std::clamp(wm_.cy, bb.y + halfH, bb.y + bb.h - halfH);
        } else {
            wm_.cy = bb.h * wm_.scale <= board.h ? bb.y + bb.h / 2 : std::clamp(wm_.cy, bb.y + board.h / 2 / wm_.scale, bb.y + bb.h - board.h / 2 / wm_.scale);
            while (wm_.cx < bb.x) wm_.cx += bb.w;
            while (wm_.cx >= bb.x + bb.w) wm_.cx -= bb.w;
        }
        const float ox = board.x + board.w / 2 - (float)wm_.cx * wm_.scale, oy = board.y + board.h / 2 - (float)wm_.cy * wm_.scale;
        wmItems = worldmaps::drawList(wm_.maps, *map, wm_.view, wm_.zoom);
        int lo = 0, hi = 0;   // a wrapping map is drawn again to each side while it still shows
        if (map->wrap) {
            const float mapW = (float)bb.w * wm_.scale;
            lo = -(int)std::ceil(std::max(0.0f, ox - board.x) / mapW);
            hi = (int)std::ceil(std::max(0.0f, board.right() - (ox + mapW)) / mapW);
        }
        for (int k = lo; k <= hi; ++k)
            for (const worldmaps::DrawItem& it : wmItems) {
                const Rect pr{ox + (float)(it.rect.x + k * bb.w) * wm_.scale, oy + (float)it.rect.y * wm_.scale, (float)it.rect.w * wm_.scale, (float)it.rect.h * wm_.scale};
                if (pr.right() < board.x || pr.x > board.right() || pr.bottom() < board.y || pr.y > board.bottom()) continue;
                // Sharp at any zoom: only the part on the board is drawn, from the picture at full detail.
                if (!gfx_.drawImageSharp(w(lib_->blobPath(it.blob)), pr, board, (float)it.alpha))
                    gfx_.text(L"A picture is missing.", pr, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
            }
        // The selection: an outline round each, and handles round the lot.
        if (wm_.tool == 0 && !wm_.sel.empty()) {
            for (const auto& p : map->pieces)
                if (wmSelected(p.id)) gfx_.strokeRounded({ox + (float)p.x * wm_.scale, oy + (float)p.y * wm_.scale, (float)p.w * wm_.scale, (float)p.h * wm_.scale}, 1, pal_.ribbon, wm_.sel.size() > 1 ? 1.0f : 2.0f);
            double gx, gy, gw, gh;
            if (selBox(*map, wm_.sel, gx, gy, gw, gh)) {
                const Rect gb{ox + (float)gx * wm_.scale, oy + (float)gy * wm_.scale, (float)gw * wm_.scale, (float)gh * wm_.scale};
                if (wm_.sel.size() > 1) gfx_.strokeRounded(gb, 1, pal_.ribbon, 1.5f);
                const bool free = std::any_of(map->pieces.begin(), map->pieces.end(), [&](const worldmaps::Piece& p) { return wmSelected(p.id) && !p.locked; });
                if (free)
                    for (int i = 1; i <= 8; ++i) {
                        float hx, hy;
                        handlePoint(gb, i, hx, hy);
                        const Rect hr{hx - 5, hy - 5, 10, 10};
                        gfx_.fillRounded(hr, 2, pal_.paper);
                        gfx_.strokeRounded(hr, 2, pal_.ribbon, 1.5f);
                    }
            }
        }
        // Labels: at the same size whatever the zoom.
        for (const auto& l : map->labels) {
            if (!labelOn(l)) continue;
            const float sx = ox + (float)l.x * wm_.scale, sy = oy + (float)l.y * wm_.scale;
            if (sx < board.x - 300 || sx > board.right() + 300 || sy < board.y - 300 || sy > board.bottom() + 300) continue;
            const Rect tr = wmDrawLabel(sx, sy, (float)l.dx, (float)l.dy, w(l.text), l.id == wm_.label, !l.entry.empty());
            wm_.labelHits.push_back({l.id, tr, sx, sy});
        }
        if (wm_.rA) {   // the Measure tool's line
            const float ax = ox + (float)wm_.rax * wm_.scale, ay = oy + (float)wm_.ray * wm_.scale;
            const float bx = ox + (float)wm_.rbx * wm_.scale, by = oy + (float)wm_.rby * wm_.scale;
            if (wm_.rB) { gfx_.line(ax, ay, bx, by, pal_.paper, 5.0f); gfx_.line(ax, ay, bx, by, pal_.ribbon, 2.5f); }
            for (int e = 0; e < (wm_.rB ? 2 : 1); ++e) {
                const float px = e ? bx : ax, py = e ? by : ay;
                gfx_.circle(px, py, 6, pal_.paper, true);
                gfx_.circle(px, py, 4, pal_.ribbon, true);
            }
        }
        if (wm_.marquee.w > 0 || wm_.marquee.h > 0) {
            gfx_.fill(wm_.marquee, pal_.ribbon.withAlpha(0.12f));
            gfx_.strokeRounded(wm_.marquee, 0, pal_.ribbon, 1.0f);
        }
        wm_.startPX = ox;   // reused as the screen origin of the map between frames
        wm_.startPY = oy;
    }
    // ---- the layers panel (left): everything on the map, with tick boxes, like a globe viewer's places list
    {
        struct Row { std::string id; std::wstring name; int kind; bool on, lockable, locked, headerRow; };
        std::vector<Row> rows;
        std::vector<const worldmaps::Piece*> pics = worldmaps::shown(*map, wm_.view);
        std::vector<const worldmaps::Piece*> lays;
        for (auto it = map->pieces.rbegin(); it != map->pieces.rend(); ++it) if (it->layer) lays.push_back(&*it);
        std::vector<const worldmaps::Label*> labs;
        for (const auto& l : map->labels) if (l.view.empty() || curView.empty() || l.view == curView) labs.push_back(&l);
        auto nameOf = [&](const worldmaps::Piece* p) { return (p->submap.empty() ? L"" : L"▦ ") + w(p->name.empty() ? std::string(p->layer ? "Layer" : "Picture") : p->name); };
        if (!pics.empty()) { rows.push_back({"", L"Pictures", 0, false, false, false, true}); for (auto it = pics.rbegin(); it != pics.rend(); ++it) rows.push_back({(*it)->id, nameOf(*it), 1, true, false, false, false}); }
        if (!lays.empty()) { rows.push_back({"", L"Layers", 0, false, false, false, true}); for (const auto* p : lays) rows.push_back({p->id, nameOf(p), 2, p->visible, true, p->locked, false}); }
        if (!labs.empty()) { rows.push_back({"", L"Labels", 0, false, false, false, true}); for (const auto* l : labs) rows.push_back({l->id, w(l->text.empty() ? std::string("Label") : l->text), 3, l->visible, false, false, false}); }
        if (!rows.empty()) {
            const float lw = 214, rowH = 24, head = 30;
            const float avail = board.h - 58 - 110 - head;
            const size_t maxRows = (size_t)std::max(3.0f, std::floor(avail / rowH));
            const size_t shownRows = std::min(rows.size(), maxRows);
            const Rect lr{board.x + 64, board.y + 58, lw, head + (wm_.layersOpen ? (float)shownRows * rowH + 6 : 0.0f)};
            gfx_.fillRounded(lr, 10, pal_.surface.withAlpha(0.96f));
            gfx_.strokeRounded(lr, 10, pal_.rule);
            const Rect hd{lr.x, lr.y, lr.w, head};
            addHit("wm:layers", hd, [this] { wm_.layersOpen = !wm_.layersOpen; lib_->setSetting("ui:maps-layers", wm_.layersOpen ? std::string() : std::string("closed")); invalidate(); });
            gfx_.text(std::wstring(wm_.layersOpen ? L"▾  " : L"▸  ") + L"On this map", {hd.x + 12, hd.y, hd.w - 24, hd.h}, Font::SmallStrong, pal_.ink, {Align::Left, false, true, true});
            if (wm_.layersOpen) {
                float ry = lr.y + head;
                for (size_t i = 0; i < shownRows; ++i, ry += rowH) {
                    const Row& rw = rows[i];
                    if (rw.headerRow) { gfx_.text(rw.name, {lr.x + 12, ry + 4, lw - 24, rowH - 4}, Font::Label, pal_.inkFaint, {Align::Left, false, true}); continue; }
                    const Rect eye{lr.x + 8, ry, 22, rowH}, lock{lr.right() - 30, ry, 22, rowH};
                    const Rect nm{lr.x + 32, ry, lw - 32 - (rw.lockable ? 34.0f : 8.0f), rowH};
                    const std::string pid = rw.id;
                    const bool isSel = rw.kind == 3 ? wm_.label == pid : wmSelected(pid);
                    if (isSel) gfx_.fillRounded({lr.x + 4, ry + 1, lw - 8, rowH - 2}, 5, pal_.sunken);
                    if (rw.kind != 1) {
                        addHit("wm:eye:" + pid, eye, [this, pid, k = rw.kind] {
                            if (worldmaps::Map* m = wmCurrent()) {
                                if (k == 2) for (auto& q : m->pieces) if (q.id == pid) q.visible = !q.visible;
                                if (k == 3) for (auto& q : m->labels) if (q.id == pid) q.visible = !q.visible;
                            }
                            wmSave();
                        });
                        tooltip("wm:eye:" + pid, rw.on ? L"Hide" : L"Show");
                        gfx_.text(rw.on ? L"●" : L"○", eye, Font::Small, rw.on ? pal_.ink : pal_.inkFaint, {Align::Center, false, false, true});
                    }
                    if (rw.lockable) {
                        addHit("wm:lk:" + pid, lock, [this, pid] {
                            if (worldmaps::Map* m = wmCurrent()) for (auto& q : m->pieces) if (q.id == pid) q.locked = !q.locked;
                            wmSave();
                        });
                        tooltip("wm:lk:" + pid, rw.locked ? L"Unlock: it can be moved again" : L"Lock: it can't be moved or picked by mistake");
                        gfx_.text(rw.locked ? L"▣" : L"▢", lock, Font::Small, rw.locked ? pal_.ink : pal_.inkFaint, {Align::Center, false, false, true});
                    }
                    addHit("wm:ln:" + pid, nm, [this, pid, k = rw.kind] {
                        if (k == 3) wmFlyToLabel(pid);
                        else wmSelectOnly(pid);
                    });
                    gfx_.text(rw.name, nm, Font::Small, rw.on ? pal_.ink : pal_.inkFaint, {Align::Left, false, true, true});
                }
                if (rows.size() > shownRows) gfx_.text(L"+ " + std::to_wstring(rows.size() - shownRows) + L" more", {lr.x + 12, ry, lw - 24, rowH}, Font::Small, pal_.inkFaint, {Align::Left, false, true});
            }
        }
    }
    gfx_.popClip();
    drawStrip();
    drawViews();
    drawSelection();
    drawTop();
    // ---- navigation (right): compass, zoom
    {
        const float zmax = sphere ? 6.0f : 16.0f;
        const float nx = board.right() - 10 - 44, ny = board.y + 10;
        const Rect panel{nx - 4, ny - 4, 52, sphere ? 346.0f : 312.0f};
        if (wm_.full) addHit("wm:cardbg4", panel, [] {});
        else addHit("wm:cardbg4", panel, [] {});
        gfx_.fillRounded(panel, 12, pal_.surface.withAlpha(0.96f));
        gfx_.strokeRounded(panel, 12, pal_.rule);
        // The compass: the needle points the way north runs on the screen; click to put the view back.
        const float ccx = nx + 22, ccy = ny + 22;
        const Rect cb{ccx - 22, ccy - 22, 44, 44};
        addHit("wm:compass", cb, [this] { wmHome(); });
        tooltip("wm:compass", sphere ? L"North is up here. Click to put the globe back in view" : L"Click to see the whole map");
        gfx_.circle(ccx, ccy, 19, pal_.sunken.withAlpha(0.6f * hoverAmount("wm:compass") + 0.2f), true);
        gfx_.circle(ccx, ccy, 19, pal_.rule, false, 1.0f);
        const double na = (sphere ? map->north + wm_.roll : 0.0) * 3.14159265358979 / 180.0;
        const float tx = ccx + (float)std::sin(na) * 13, ty = ccy - (float)std::cos(na) * 13;
        gfx_.line(ccx - (float)std::sin(na) * 9, ccy + (float)std::cos(na) * 9, tx, ty, pal_.inkFaint, 2.0f);
        gfx_.line(ccx, ccy, tx, ty, pal_.ribbon, 2.5f);
        gfx_.text(L"N", {tx - 8, ty - 9, 16, 14}, Font::Label, pal_.ink, {Align::Center, false, false, true});
        auto zb = [&](const std::string& id, float by, const std::wstring& lbl, std::function<void()> fn, const std::wstring& tip) {
            const Rect b{nx + 6, by, 32, 28};
            addHit(id, b, std::move(fn));
            tooltip(id, tip);
            gfx_.fillRounded(b, 8, pal_.sunken.withAlpha(hoverAmount(id)));
            gfx_.text(lbl, b, Font::SmallStrong, pal_.ink, {Align::Center, false, false, true});
        };
        zb("wm:zin", ny + 52, L"+", [this, sphere] { wmZoomBy(1.4f, sphere); }, L"Zoom in (+)");
        // The slider: the track from the whole map (bottom) to as far in as it goes (top); click to go there.
        const float ty0 = ny + 84, th = 80;
        const Rect trk{nx + 20, ty0, 4, th};
        const Rect sl{nx + 6, ty0 - 4, 32, th + 8};
        addHit("wm:zslide", sl, [this, ty0, th, zmax] {
            const float t = std::clamp(1.0f - (mouseY() - ty0) / th, 0.0f, 1.0f);
            wm_.fly = false;
            wm_.tZoom = std::exp(t * std::log(zmax));
            invalidate();
        });
        tooltip("wm:zslide", L"Zoom");
        gfx_.fillRounded(trk, 2, pal_.rule);
        const float tv = std::clamp(std::log(std::max(1.0f, wm_.tZoom)) / std::log(zmax), 0.0f, 1.0f);
        gfx_.circle(nx + 22, ty0 + th * (1 - tv), 7, pal_.ribbon, true);
        gfx_.circle(nx + 22, ty0 + th * (1 - tv), 7, pal_.paper, false, 2.0f);
        zb("wm:zout", ny + 52 + 36 + th + 4, L"−", [this, sphere] { wmZoomBy(1 / 1.4f, sphere); }, L"Zoom out (−)");
        zb("wm:zfit", ny + 52 + 36 + th + 4 + 32, L"Fit", [this] { wmHome(); }, L"The whole map (R)");
        {   // spin and full screen
            const float byr = ny + 52 + 36 + th + 4 + 64, by1 = sphere ? byr + 32 : byr, by2 = by1 + 32;
            const Rect sb{nx + 6, by1, 32, 28}, fb{nx + 6, by2, 32, 28};
            if (sphere) {   // turn the globe on the screen, 15 degrees a click (Q and E)
                for (int d = -1; d <= 1; d += 2) {
                    const Rect rb{nx + 6 + (d > 0 ? 16.0f : 0.0f), byr, 16, 28};
                    const std::string rid = d < 0 ? "wm:rollL" : "wm:rollR";
                    addHit(rid, rb, [this, d] { wm_.tRoll += d * 15.0; wm_.fly = false; invalidate(); });
                    tooltip(rid, d < 0 ? L"Turn the globe anticlockwise (Q)" : L"Turn the globe clockwise (E)");
                    gfx_.fillRounded(rb, 8, pal_.sunken.withAlpha(hoverAmount(rid)));
                    const float cx = rb.x + 8, cy = rb.y + 14;
                    gfx_.arc(cx, cy, 5, d < 0 ? 3.6f : -0.5f, d < 0 ? 8.2f : 4.1f, pal_.ink, 1.8f);
                    gfx_.line(cx + d * 4.5f, cy - 5.5f, cx + d * 4.5f + d * 2.5f, cy - 2.0f, pal_.ink, 1.8f);
                }
            }
            addHit("wm:spin", sb, [this] { wm_.spin = !wm_.spin; wm_.coast = false; invalidate(); });
            tooltip("wm:spin", wm_.spin ? L"Stop the globe turning on its own" : L"Let the globe turn slowly on its own");
            addHit("wm:full", fb, [this] { wm_.full = !wm_.full; invalidate(); });
            tooltip("wm:full", wm_.full ? L"Leave full screen (Esc or F)" : L"Full screen: hide the app's own bars (F)");
            if (sphere) {
                gfx_.fillRounded(sb, 8, wm_.spin ? pal_.ribbon : pal_.sunken.withAlpha(hoverAmount("wm:spin")));
                const Color ic = wm_.spin ? pal_.paper : pal_.ink;
                gfx_.arc(sb.x + 16, sb.y + 14, 7, 0.4f, 5.4f, ic, 2.0f);
                gfx_.line(sb.x + 21.5f, sb.y + 6, sb.x + 23.5f, sb.y + 11, ic, 2.0f);
                gfx_.line(sb.x + 21.5f, sb.y + 6, sb.x + 17.5f, sb.y + 8, ic, 2.0f);
            }
            gfx_.fillRounded(fb, 8, wm_.full ? pal_.ribbon : pal_.sunken.withAlpha(hoverAmount("wm:full")));
            const Color ic2 = wm_.full ? pal_.paper : pal_.ink;
            const float L0 = fb.x + 8, T0 = fb.y + 6, R0 = fb.x + 24, B0 = fb.y + 22;
            for (int c = 0; c < 4; ++c) {
                const float px = c & 1 ? R0 : L0, py = c & 2 ? B0 : T0, dx = c & 1 ? -5.0f : 5.0f, dy = c & 2 ? -5.0f : 5.0f;
                gfx_.line(px, py, px + dx, py, ic2, 2.0f);
                gfx_.line(px, py, px, py + dy, ic2, 2.0f);
            }
        }

    }
    wb_.content = r.h;
    gfx_.popClip();
}

// The top-level picture or layer under a screen point, topmost first (any copy of a wrapping map). Locked layers and
// hidden ones are passed through.
static const worldmaps::Piece* pieceAt(const worldmaps::Map& map, const std::vector<worldmaps::DrawItem>& items, float x, float y, float ox, float oy, float sc, double mapW, bool wrap) {
    for (auto it = items.rbegin(); it != items.rend(); ++it) {
        const worldmaps::Piece* top = nullptr;
        for (const auto& p : map.pieces) if (p.id == it->pieceId) top = &p;
        if (!top || (top->layer && top->locked)) continue;
        for (int k = wrap ? -8 : 0; k <= (wrap ? 8 : 0); ++k) {
            const Rect pr{ox + (float)(it->rect.x + k * mapW) * sc, oy + (float)it->rect.y * sc, (float)it->rect.w * sc, (float)it->rect.h * sc};
            if (pr.contains(x, y)) return top;
        }
    }
    return nullptr;
}

// What a click at a point means on the plane: a handle of the selection, a label, a picture, or empty space.
static bool keyDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

bool StudioApp::wmMouseDown(float x, float y) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || !wm_.board.contains(x, y)) return false;
    const std::string id = hitAt(x, y);
    if (id.rfind("wm:", 0) == 0) return false;   // the panels and buttons click as usual
    worldmaps::Map* map = wmCurrent();
    if (!map) return false;
    wm_.downX = x, wm_.downY = y, wm_.moved = false;
    const bool shift = keyDown(VK_SHIFT), space = keyDown(VK_SPACE);
    const bool sphere = map->shape == "sphere";
    const bool hand = wm_.tool == 1 || space;
    SetFocus(hwnd());
    // A label: its dot moves the spot, its text moves the text, a click selects it.
    if (!hand && wm_.tool != 2) {
        for (auto it = wm_.labelHits.rbegin(); it != wm_.labelHits.rend(); ++it) {
            const bool onSpot = std::hypot(x - it->sx, y - it->sy) <= 9;
            if (!onSpot && !it->text.contains(x, y)) continue;
            wmSelectOnly({});
            wm_.label = it->id;
            wm_.drag = onSpot ? 8 : 7;
            wm_.labelDX = x - (it->text.x + it->text.w / 2 - 0);   // where the text was grabbed, from its middle
            wm_.labelDY = y - (it->text.y + it->text.h / 2);
            SetCapture(hwnd());
            invalidate();
            return true;
        }
    }
    if (sphere) {
        double lon, lat;
        const bool on = wmGlobePoint(x, y, lon, lat);
        if (wm_.tool == 2) {   // a label on the globe: the spot must be on a picture
            double sx, sy;
            if (on && globe::spotAtLonLat(*map, wm_.view, lon, lat, sx, sy)) wmAddLabel(sx, sy);
            else flash(L"Click a place the map picture covers.", 5);
            return true;
        }
        if (wm_.tool == 3 && !space) {   // the Measure tool: a click sets a point
            if (on) {
                if (!wm_.rA || wm_.rB) { wm_.rA = true; wm_.rB = false; wm_.rax = lon; wm_.ray = lat; }
                else { wm_.rB = true; wm_.rbx = lon; wm_.rby = lat; }
                invalidate();
            }
            return true;
        }
        if (wm_.arrange && on && !hand) {
            if (const worldmaps::Piece* gp = globe::pieceAtLonLat(*map, wm_.view, lon, lat)) {   // a picture: drag it over the sphere
                wmSelectOnly(gp->id);
                const globe::Patch pt = globe::patchOf(*map, wm_.view, *gp);
                wm_.drag = 4;
                wm_.startPX = pt.lon - lon;   // where it was grabbed, so it doesn't jump
                wm_.startPY = pt.lat - lat;
                SetCapture(hwnd());
                invalidate();
                return true;
            }
        }
        // A double click flies in to the spot, a click anywhere stops what was moving.
        const double nowS = nowSecs();
        const bool dbl = on && !hand && !wm_.arrange && nowS - wm_.clickT < 0.35 && std::hypot(x - wm_.clickX, y - wm_.clickY) < 6;
        wm_.clickT = nowS;
        wm_.clickX = x;
        wm_.clickY = y;
        wmStop();
        if (dbl) { wm_.clickT = 0; wmFly(lon, lat, std::min(6.0f, wm_.zoom * 1.9f)); return true; }
        wm_.vLon = wm_.vLat = 0;
        wm_.dragT = 0;
        if (!wm_.label.empty()) { wm_.label.clear(); invalidate(); }
        wm_.drag = 3;   // anywhere else a globe turns
        wm_.startCX = wm_.lon;
        wm_.startCY = wm_.lat;
        SetCapture(hwnd());
        return true;
    }
    const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
    const double ox = wm_.startPX, oy = wm_.startPY, sc = wm_.scale;
    if (hand) {
        wm_.drag = 1;
        wm_.startCX = wm_.cx;
        wm_.startCY = wm_.cy;
        SetCapture(hwnd());
        return true;
    }
    if (wm_.tool == 3) {   // the Measure tool: a click sets a point
        const double mx = (x - ox) / sc, my = (y - oy) / sc;
        if (!bb.empty() && mx >= bb.x && mx <= bb.x + bb.w && my >= bb.y && my <= bb.y + bb.h) {
            if (!wm_.rA || wm_.rB) { wm_.rA = true; wm_.rB = false; wm_.rax = mx; wm_.ray = my; }
            else { wm_.rB = true; wm_.rbx = mx; wm_.rby = my; }
            invalidate();
        }
        return true;
    }
    if (wm_.tool == 2) {   // a label: where the map is
        const double mx = (x - ox) / sc, my = (y - oy) / sc;
        if (!bb.empty() && mx >= bb.x && mx <= bb.x + bb.w && my >= bb.y && my <= bb.y + bb.h) wmAddLabel(mx, my);
        return true;
    }
    // A handle of the selection: resize.
    double gx, gy, gw, gh;
    if (!wm_.sel.empty() && selBox(*map, wm_.sel, gx, gy, gw, gh) &&
        std::any_of(map->pieces.begin(), map->pieces.end(), [&](const worldmaps::Piece& p) { return wmSelected(p.id) && !p.locked; })) {
        const Rect gb{(float)(ox + gx * sc), (float)(oy + gy * sc), (float)(gw * sc), (float)(gh * sc)};
        if (const int hnd = handleAt(gb, x, y)) {
            wm_.handle = hnd;
            wm_.drag = 5;
            wm_.gx = gx, wm_.gy = gy, wm_.gw = gw, wm_.gh = gh;
            wm_.starts.clear();
            for (const auto& p : map->pieces)
                if ((wmSelected(p.id) && !p.locked) || (!p.attach.empty() && wmSelected(p.attach))) wm_.starts.push_back({p.id, p.x, p.y, p.w, p.h});
            SetCapture(hwnd());
            return true;
        }
    }
    const worldmaps::Piece* p = pieceAt(*map, wmItems, x, y, (float)ox, (float)oy, wm_.scale, bb.w, map->wrap);
    if (p) {
        wm_.label.clear();
        if (shift) {   // add to or take from the selection
            if (wmSelected(p->id)) wm_.sel.erase(std::find(wm_.sel.begin(), wm_.sel.end(), p->id));
            else wm_.sel.push_back(p->id);
            wm_.piece = wm_.sel.empty() ? std::string() : wm_.sel.back();
            invalidate();
            return true;
        }
        if (!wmSelected(p->id)) wmSelectOnly(p->id);
        else wm_.piece = p->id;
        wm_.drag = 2;
        wm_.startCX = p->x;
        wm_.startCY = p->y;
        wm_.starts.clear();
        for (const auto& q : map->pieces)
            if ((wmSelected(q.id) && !q.locked) || (!q.attach.empty() && wmSelected(q.attach))) wm_.starts.push_back({q.id, q.x, q.y, q.w, q.h});
    } else {   // empty space: a drag draws a box round what it takes in
        wm_.marqueeAdd = shift;
        wm_.starts.clear();
        if (shift) for (const auto& sid : wm_.sel) wm_.starts.push_back({sid, 0, 0, 0, 0});
        else wmSelectOnly({});
        wm_.marquee = {x, y, 0, 0};
        wm_.drag = 6;
    }
    SetCapture(hwnd());
    invalidate();
    return true;
}

bool StudioApp::wmMouseMove(float x, float y, bool leftDown) {
    worldmaps::Map* map = wmCurrent();
    if (!wm_.drag) {   // not dragging: what the pointer would do here
        const int before = wm_.cursor;
        wm_.cursor = 0;
        if (ws_ == Workspace::Worldbuilding && wm_.open && map && wm_.board.contains(x, y) && hitAt(x, y).rfind("wm:", 0) != 0) {
            const bool hand = wm_.tool == 1 || keyDown(VK_SPACE);
            if (hand) wm_.cursor = 6;
            else if (wm_.tool == 2 || wm_.tool == 3) wm_.cursor = 7;
            else {
                for (const auto& lh : wm_.labelHits) if (std::hypot(x - lh.sx, y - lh.sy) <= 9 || lh.text.contains(x, y)) wm_.cursor = 1;
                if (!wm_.cursor && map->shape != "sphere") {
                    double gx, gy, gw, gh;
                    if (!wm_.sel.empty() && selBox(*map, wm_.sel, gx, gy, gw, gh)) {
                        const Rect gb{(float)(wm_.startPX + gx * wm_.scale), (float)(wm_.startPY + gy * wm_.scale), (float)(gw * wm_.scale), (float)(gh * wm_.scale)};
                        static const int cur[9] = {0, 2, 4, 3, 5, 2, 4, 3, 5};   // NW N NE E SE S SW W
                        if (const int hnd = handleAt(gb, x, y)) wm_.cursor = cur[hnd];
                    }
                    if (!wm_.cursor) {
                        const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
                        if (pieceAt(*map, wmItems, x, y, (float)wm_.startPX, (float)wm_.startPY, wm_.scale, bb.w, map->wrap)) wm_.cursor = 1;
                    }
                }
            }
        }
        (void)before;
        return false;
    }
    if (!leftDown) { wmMouseUp(x, y); return true; }
    if (std::hypot(x - wm_.downX, y - wm_.downY) > 4) wm_.moved = true;
    if (!map || wm_.scale <= 0) return true;
    if (wm_.drag == 3) {
        const double perPx = 57.3 / std::max(50.0f, wm_.scale);   // wm_.scale is the globe's radius in pixels
        const double pl = wm_.lon, pt = wm_.lat;
        wm_.lon = wm_.startCX - (x - wm_.downX) * perPx;
        while (wm_.lon > 180) wm_.lon -= 360;
        while (wm_.lon < -180) wm_.lon += 360;
        wm_.lat = std::clamp(wm_.startCY + (y - wm_.downY) * perPx, -90.0, 90.0);
        const double nowS = nowSecs(), dtv = nowS - wm_.dragT;
        if (wm_.dragT > 0 && dtv > 0.002) {   // how fast it is being turned, smoothed
            double dl = wm_.lon - pl;
            while (dl > 180) dl -= 360;
            while (dl < -180) dl += 360;
            wm_.vLon = wm_.vLon * 0.4 + (dl / dtv) * 0.6;
            wm_.vLat = wm_.vLat * 0.4 + ((wm_.lat - pt) / dtv) * 0.6;
        }
        wm_.dragT = nowS;
        wm_.lastMove = GetTickCount64();
        invalidate();
        return true;
    }
    if (wm_.drag == 4) {
        double lon, lat;
        if (wm_.moved && wmGlobePoint(x, y, lon, lat))
            for (auto& p : map->pieces)
                if (p.id == wm_.piece) {
                    const globe::Patch pt = globe::patchOf(*map, wm_.view, p);
                    p.globeWidth = pt.width;   // placed now: it keeps its own patch from here on
                    p.globeLon = std::clamp(lon + wm_.startPX, -180.0, 180.0);
                    p.globeLat = std::clamp(lat + wm_.startPY, -90.0, 90.0);
                    wm_.texKey.clear();
                }
        invalidate();
        return true;
    }
    if (wm_.drag == 7 || wm_.drag == 8) {   // a label: its text, or its spot
        for (auto& l : map->labels) {
            if (l.id != wm_.label) continue;
            float sx = 0, sy = 0;
            for (const auto& lh : wm_.labelHits) if (lh.id == l.id) { sx = lh.sx; sy = lh.sy; }
            if (wm_.drag == 7 && wm_.moved) {
                l.dx = x - wm_.labelDX - sx;
                l.dy = y - wm_.labelDY - sy;
                if (std::abs(l.dx) < 1 && std::abs(l.dy) < 1) l.dy = -1;
            } else if (wm_.drag == 8 && wm_.moved) {
                if (map->shape == "sphere") {
                    double lon, lat, mx, my;
                    if (wmGlobePoint(x, y, lon, lat) && globe::spotAtLonLat(*map, wm_.view, lon, lat, mx, my)) { l.x = mx; l.y = my; }
                } else {
                    l.x = (x - wm_.startPX) / wm_.scale;
                    l.y = (y - wm_.startPY) / wm_.scale;
                }
            }
        }
        invalidate();
        return true;
    }
    const double dx = (x - wm_.downX) / wm_.scale, dy = (y - wm_.downY) / wm_.scale;
    if (wm_.drag == 1) {
        wm_.cx = wm_.startCX - dx;
        wm_.cy = wm_.startCY - dy;
    } else if (wm_.drag == 6) {
        const float x0 = std::min(x, wm_.downX), y0 = std::min(y, wm_.downY);
        wm_.marquee = {x0, y0, std::abs(x - wm_.downX), std::abs(y - wm_.downY)};
        std::vector<std::string> now;
        for (const auto& s : wm_.starts) now.push_back(s.id);
        for (const worldmaps::DrawItem& it : wmItems) {
            const worldmaps::Piece* top = nullptr;
            for (const auto& p : map->pieces) if (p.id == it.pieceId) top = &p;
            if (!top || top->locked) continue;
            const Rect pr{(float)(wm_.startPX + it.rect.x * wm_.scale), (float)(wm_.startPY + it.rect.y * wm_.scale), (float)(it.rect.w * wm_.scale), (float)(it.rect.h * wm_.scale)};
            const bool hit = pr.x < wm_.marquee.right() && pr.right() > wm_.marquee.x && pr.y < wm_.marquee.bottom() && pr.bottom() > wm_.marquee.y;
            if (hit && std::find(now.begin(), now.end(), top->id) == now.end()) now.push_back(top->id);
        }
        wm_.sel = now;
        wm_.piece = now.empty() ? std::string() : now.back();
    } else if (wm_.drag == 5) {   // resize: corners keep the shape unless Shift is held, sides stretch
        const int h = wm_.handle;
        const bool west = h == 1 || h == 7 || h == 8, east = h == 3 || h == 4 || h == 5, north = h == 1 || h == 2 || h == 3, south = h == 5 || h == 6 || h == 7;
        const bool corner = h == 1 || h == 3 || h == 5 || h == 7;
        double nw = wm_.gw, nh = wm_.gh;
        if (west) nw = wm_.gw - dx;
        if (east) nw = wm_.gw + dx;
        if (north) nh = wm_.gh - dy;
        if (south) nh = wm_.gh + dy;
        const double minW = std::max(4.0, wm_.gw * 0.02), minH = std::max(4.0, wm_.gh * 0.02);
        nw = std::max(nw, minW);
        nh = std::max(nh, minH);
        double sx = (west || east) ? nw / wm_.gw : 1.0, sy = (north || south) ? nh / wm_.gh : 1.0;
        if (corner && !keyDown(VK_SHIFT)) sx = sy = std::max(sx, sy);
        const double ax = west ? wm_.gx + wm_.gw : wm_.gx, ay = north ? wm_.gy + wm_.gh : wm_.gy;   // the side that stays put
        for (const auto& s : wm_.starts)
            for (auto& p : map->pieces)
                if (p.id == s.id) {
                    p.x = ax + (s.x - ax) * sx;
                    p.y = ay + (s.y - ay) * sy;
                    p.w = std::max(1.0, s.w * sx);
                    p.h = std::max(1.0, s.h * sy);
                }
        wm_.texKey.clear();
    } else if (wm_.moved && wm_.drag == 2) {
        const bool single = wm_.sel.size() == 1;
        bool layer = false;
        for (auto& p : map->pieces) if (p.id == wm_.piece) layer = p.layer;
        if (single && !layer) {   // one picture: its edges snap to the others'
            worldmaps::moveSnapped(*map, wm_.piece, wm_.startCX + dx, wm_.startCY + dy, 8.0 / wm_.scale);
        } else {
            for (const auto& s : wm_.starts)
                for (auto& p : map->pieces)
                    if (p.id == s.id) { p.x = s.x + dx; p.y = s.y + dy; }
            if (single && layer) worldmaps::attachByPosition(*map, wm_.piece, wm_.view);   // a layer attaches to the picture it lands on
        }
    }
    invalidate();
    return true;
}

bool StudioApp::wmMouseUp(float, float) {
    if (!wm_.drag) return false;
    const int kind = wm_.drag;
    wm_.drag = 0;
    wm_.handle = 0;
    ReleaseCapture();
    if (kind == 6) wm_.marquee = {};
    if ((kind == 2 || kind == 4 || kind == 5 || kind == 7 || kind == 8) && wm_.moved) wmSave();
    else if (kind == 3) {
        wm_.renderKey.clear();   // the full-detail globe, now it has stopped turning
        // Let go while it was still moving and it coasts, slowing, as a globe viewer's does.
        const double sp = std::hypot(wm_.vLon, wm_.vLat);
        if (wm_.moved && wm_.dragT > 0 && nowSecs() - wm_.dragT < 0.09 && sp > 10) {
            const double cap = 360.0 / std::sqrt((double)std::max(1.0f, wm_.zoom));
            if (sp > cap) { wm_.vLon *= cap / sp; wm_.vLat *= cap / sp; }
            wm_.coast = true;
        } else { wm_.vLon = wm_.vLat = 0; }
    }
    invalidate();
    return true;
}

bool StudioApp::wmWheel(float x, float y, float lines) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || !wm_.board.contains(x, y)) return false;
    if (worldmaps::Map* gm = wmCurrent(); gm && gm->shape == "sphere") {
        // Arranging with a picture selected: the wheel scales it; otherwise it zooms the globe.
        if (wm_.arrange)
            for (auto& p : gm->pieces)
                if (p.id == wm_.piece && !p.layer) {
                    const globe::Patch pt = globe::patchOf(*gm, wm_.view, p);
                    p.globeLon = pt.lon;
                    p.globeLat = pt.lat;
                    p.globeWidth = std::clamp(pt.width * (lines > 0 ? 1 / 1.08 : 1.08), 1.0, 360.0);
                    wm_.texKey.clear();
                    wmSave();
                    return true;
                }
        wm_.fly = false;
        wm_.coast = false;
        const bool zin = lines <= 0;
        // Zooming in drifts a little toward what the pointer is over, as a globe viewer does.
        double plon, plat;
        if (zin && wmGlobePoint(x, y, plon, plat)) {
            if (!wm_.follow) { wm_.tLon = wm_.lon; wm_.tLat = wm_.lat; }
            double d = plon - wm_.tLon;
            while (d > 180) d -= 360;
            while (d < -180) d += 360;
            wm_.tLon += d * 0.18;
            wm_.tLat += (plat - wm_.tLat) * 0.18;
            wm_.follow = true;
        }
        wmZoomBy(zin ? 1.15f : 1 / 1.15f, true);
        return true;
    }
    const float before = wm_.zoom, after = std::clamp(before * (lines > 0 ? 1 / 1.15f : 1.15f), 1.0f, 16.0f);
    if (after == before) return true;
    // About the pointer: the map's point under it stays under it.
    const double mx = wm_.cx + (x - (wm_.board.x + wm_.board.w / 2)) / wm_.scale, my = wm_.cy + (y - (wm_.board.y + wm_.board.h / 2)) / wm_.scale;
    const float newScale = wm_.scale / before * after;
    wm_.cx = mx - (x - (wm_.board.x + wm_.board.w / 2)) / newScale;
    wm_.cy = my - (y - (wm_.board.y + wm_.board.h / 2)) / newScale;
    wm_.zoom = after;
    invalidate();
    return true;
}

// The longitude and latitude under a screen point on the globe; false off the globe.
bool StudioApp::wmGlobePoint(float x, float y, double& lon, double& lat) {
    worldmaps::Map* m = wmCurrent();
    if (!m || wm_.scale <= 0) return false;
    globe::Look look;
    look.lon = wm_.lon;
    look.lat = wm_.lat;
    look.tilt = m->tilt;
    look.north = m->north + wm_.roll;
    const double cx = wm_.disc.x + wm_.disc.w / 2, cy = wm_.disc.y + wm_.disc.h / 2;
    return globe::lonLatAt(look, (x - cx) / wm_.scale, (cy - y) / wm_.scale, lon, lat);
}

// The globe menu: its surface, size, north, tilt, how much of the world it covers, and where pictures sit.
void StudioApp::wmGlobeMenu() {
    worldmaps::Map* m = wmCurrent();
    if (!m) return;
    const int i = popupAt(hwnd(), {L"Base colour…", L"Base texture…", L"Remove the base texture", L"Size on the board…", L"Direction of north…", L"Axial tilt…",
                                   L"Unplaced pictures cover…", L"Place a picture by numbers…", L"Put a picture back in the layout",
                                   m->fit == "stretch" ? L"✓ Stretch a picture that isn't 2:1" : L"Stretch a picture that isn't 2:1"});
    auto number = [&](const std::wstring& title, const std::wstring& text, double cur, double lo, double hi, double& out) {
        std::wstring v = std::to_wstring((int)std::lround(cur));
        if (!cjui::askText(hwnd(), title, text, v, L"OK")) return false;
        try { out = std::clamp(std::stod(cjui::narrow(v)), lo, hi); } catch (...) { return false; }
        return true;
    };
    // A picture to work on: the one selected, or chosen from the map's pictures.
    auto choosePiece = [&]() -> worldmaps::Piece* {
        std::vector<worldmaps::Piece*> ps;
        std::vector<std::wstring> names;
        for (auto& p : m->pieces) if (!p.layer) { ps.push_back(&p); names.push_back(w(p.name.empty() ? std::string("picture") : p.name)); }
        if (ps.empty()) return nullptr;
        for (auto* p : ps) if (p->id == wm_.piece) return p;
        const int k = popupAt(hwnd(), names);
        return k < 0 ? nullptr : ps[(size_t)k];
    };
    if (i == 0) {
        cjui::ColourChoice c;
        c.automatic = m->baseColour.empty();
        if (!m->baseColour.empty()) c.colour = m->baseColour;
        if (!cjui::colourBox(hwnd(), L"Base colour", c, {{L"Sea blue", "#2F5D8C"}, {L"Deep blue", "#1D3557"}, {L"Unexplored grey", "#8A8F98"}, {L"Parchment", "#D9C9A3"}, {L"Night", "#10131A"}}, L"Unexplored grey")) return;
        m->baseColour = c.automatic ? std::string() : c.colour;
    } else if (i == 1) {
        IFileOpenDialog* dlg = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
        COMDLG_FILTERSPEC spec[] = {{L"Pictures", L"*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.webp"}};
        dlg->SetFileTypes(1, spec);
        dlg->SetTitle(L"Choose a base texture (a 2:1 picture)");
        std::wstring path;
        if (SUCCEEDED(dlg->Show(hwnd()))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item))) {
                PWSTR p = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = p; CoTaskMemFree(p); }
                item->Release();
            }
        }
        dlg->Release();
        if (path.empty()) return;
        std::ifstream f(path.c_str(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (bytes.empty() || bytes.size() > 120u * 1024 * 1024) { flash(L"That picture couldn't be read (or is over 120 MB).", 6); return; }
        std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
        if (const size_t dot = name.rfind(L'.'); dot != std::wstring::npos) name.resize(dot);
        const Id aid = lib_->addArtwork(bytes, cjui::narrow(name), "Map");
        const Artwork* a = aid.empty() ? nullptr : lib_->artwork(aid);
        if (!a) { flash(w("Couldn't keep the picture: " + lib_->lastError()), 6); return; }
        m->baseTexture = a->blob;
    } else if (i == 2) {
        m->baseTexture.clear();
    } else if (i == 3) {
        double v = 100;
        if (!number(L"Size on the board", L"How much of the board the globe fills, in per cent (30 to 100).", m->globeSize * 100, 30, 100, v)) return;
        m->globeSize = v / 100;
    } else if (i == 4) {
        double v = 0;
        if (!number(L"Direction of north", L"Degrees clockwise from straight up (0 keeps north at the top; -180 to 180).", m->north, -180, 180, v)) return;
        m->north = v;
    } else if (i == 5) {
        double v = 0;
        if (!number(L"Axial tilt", L"Degrees the axis leans towards you (-60 to 60); 23 is like Earth's.", m->tilt, -60, 60, v)) return;
        m->tilt = v;
    } else if (i == 6) {
        double v = 360, lon = 0, lat = 0;
        if (!number(L"How much of the world they cover", L"The width, in degrees of longitude, of the pictures you haven't placed one by one: 360 wraps all the way round, 90 is a quarter of the world. Their height follows their shape.", m->coverage, 2, 360, v)) return;
        if (v < 360) {
            if (!number(L"Where they sit: longitude", L"Degrees east of the prime meridian (-180 to 180) for their middle.", m->centreLon, -180, 180, lon)) return;
            if (!number(L"Where they sit: latitude", L"Degrees north of the equator (-90 to 90) for their middle.", m->centreLat, -90, 90, lat)) return;
            m->centreLon = lon;
            m->centreLat = lat;
            wm_.lon = lon;
            wm_.lat = lat;
        }
        m->coverage = v;
    } else if (i == 7) {
        worldmaps::Piece* p = choosePiece();
        if (!p) { flash(L"Add a picture to the map first.", 5); return; }
        const globe::Patch pt = globe::patchOf(*m, wm_.view, *p);
        double wd = pt.width, lon = pt.lon, lat = pt.lat;
        if (!number(L"Width on the globe", L"Degrees of longitude the picture covers (1 to 360). Its height follows its shape.", pt.width, 1, 360, wd)) return;
        if (!number(L"Longitude", L"Degrees east of the prime meridian for its middle (-180 to 180).", pt.lon, -180, 180, lon)) return;
        if (!number(L"Latitude", L"Degrees north of the equator for its middle (-90 to 90).", pt.lat, -90, 90, lat)) return;
        p->globeWidth = wd; p->globeLon = lon; p->globeLat = lat;
        wm_.lon = lon;
        wm_.lat = lat;
    } else if (i == 8) {
        worldmaps::Piece* p = choosePiece();
        if (!p) return;
        p->globeWidth = 0;
    } else if (i == 9) {
        m->fit = m->fit == "stretch" ? std::string() : std::string("stretch");
    } else return;
    wm_.texKey.clear();
    wmSave();
}

// The map as a globe: its pictures and layers laid on a 2:1 world picture, wrapped round a sphere you turn by dragging.
void StudioApp::wmDrawGlobe(const Rect& board, worldmaps::Map& map) {
    const worldmaps::Rect bb = worldmaps::bounds(map, wm_.view);
    if (bb.empty() && map.baseTexture.empty() && map.baseColour.empty())
        gfx_.text(L"No pictures yet. Add a 2:1 world picture, or pictures to place like a jigsaw (Arrange pictures), to wrap round the globe.", board, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
    const float side = std::min(board.w, board.h);
    const float scale = (float)(wm_.zoom * map.globeSize * 0.95);
    wm_.scale = side / 2 * scale;   // the globe's radius in pixels, for the mouse
    // Sharp at the screen's own resolution (more than the board's size on a high-DPI screen); lighter while it is being turned.
    // Lighter while it is being turned or zoomed, sharp again a moment after it stops.
    const bool busy = wm_.drag == 3 || GetTickCount64() - wm_.lastMove < 220;
    if (busy) SetTimer(hwnd(), kMapsSettleTimer, 260, nullptr);
    const int px = (int)std::clamp(side * gfx_.dpiScale(), 64.0f, busy ? 560.0f : 2000.0f);
    // The 2:1 picture: 4096 wide, 8192 only for a close look or a small part of the world. Layers that fade in by zoom are
    // the only reason it depends on the zoom, so without any it isn't made again for each step.
    bool fades = false;
    for (const auto& p : map.pieces) if (p.layer && p.fadeIn > 0) fades = true;
    const int texW = map.coverage < 200 ? 8192 : (wm_.zoom >= 2.5f ? 8192 : 4096);
    const int zq = fades ? (int)std::lround(wm_.zoom * 4) : 0;
    // The 2:1 picture is made again only when the map, its view or the zoom (layers fade by it) changes.
    const std::string tkey = lib_->setting("worldmaps:" + scope(wb_.world, wb_.book)) + "|" + wm_.map + "|" + wm_.view + "|" + std::to_string(zq) + "|" + std::to_string(texW);
    std::ostringstream mk;   // live changes (a picture being dragged) aren't saved yet
    for (const auto& p : map.pieces) mk << p.id << ':' << p.globeWidth << ',' << p.globeLon << ',' << p.globeLat << ',' << p.x << ',' << p.y << ',' << p.w << ';';
    mk << map.coverage << ',' << map.centreLon << ',' << map.centreLat << ',' << map.fit;
    const std::string fullKey = tkey + "|" + mk.str();
    if (fullKey != wm_.texKey) {
        wm_.texKey = fullKey;
        const std::vector<worldmaps::Map> maps = wm_.maps;
        wm_.tex = globe::composeTexture(maps, map, wm_.view, wm_.zoom, texW, [this](const std::string& blob) {
            std::ifstream f(lib_->blobPath(blob), std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            return globe::decode(bytes);
        });
        wm_.renderKey.clear();
    }
    globe::Look look;
    look.lon = wm_.lon;
    look.lat = wm_.lat;
    look.tilt = map.tilt;
    look.north = map.north + wm_.roll;
    std::uint8_t rgb[3];
    if (globe::parseColour(map.baseColour, rgb)) { look.base[0] = rgb[0]; look.base[1] = rgb[1]; look.base[2] = rgb[2]; }
    std::ostringstream rk;
    rk << fullKey << '|' << std::lround(wm_.lon * 10) << '|' << std::lround(wm_.lat * 10) << '|' << px << '|' << std::lround(scale * 100) << '|' << map.baseColour << '|' << map.tilt << '|' << map.north << '|' << std::lround(wm_.roll * 10);
    const std::wstring key = L"wm:globe";
    const Rect dst{board.x + (board.w - side) / 2, board.y + (board.h - side) / 2, side, side};
    wm_.disc = dst;
    if (rk.str() != wm_.renderKey) {
        wm_.renderKey = rk.str();
        const globe::Image img = globe::render(wm_.tex, look, px, scale);
        gfx_.forgetImage(key);
        gfx_.drawPixels(key, img.w, img.h, img.px.data(), dst, true);
    } else {
        gfx_.drawPixels(key, 0, 0, nullptr, dst, true);
    }
    // Labels: on the near side only, the same size at any turn or zoom.
    {
        const double cx = dst.x + dst.w / 2, cy = dst.y + dst.h / 2, rad = wm_.scale;
        for (const auto& l : map.labels) {
            if (!l.visible || !(l.view.empty() || wm_.view.empty() || l.view == wm_.view)) continue;
            double lon, lat, ux, uy;
            if (!globe::labelLonLat(map, wm_.view, l, lon, lat) || !globe::project(look, lon, lat, ux, uy)) continue;
            const float sx = (float)(cx + ux * rad), sy = (float)(cy - uy * rad);
            const Rect tr = wmDrawLabel(sx, sy, (float)l.dx, (float)l.dy, w(l.text), l.id == wm_.label, !l.entry.empty());
            wm_.labelHits.push_back({l.id, tr, sx, sy});
        }
    }
    // The Measure tool: the shortest way between two places, round the globe.
    if (wm_.rA) {
        const double cx = dst.x + dst.w / 2, cy = dst.y + dst.h / 2, rad = wm_.scale;
        auto scr = [&](double lon, double lat, float& sx, float& sy) {
            double ux, uy;
            if (!globe::project(look, lon, lat, ux, uy)) return false;
            sx = (float)(cx + ux * rad);
            sy = (float)(cy - uy * rad);
            return true;
        };
        const double r = 3.14159265358979 / 180.0;
        auto vec = [&](double lon, double lat, double v[3]) { v[0] = std::cos(lat * r) * std::cos(lon * r); v[1] = std::cos(lat * r) * std::sin(lon * r); v[2] = std::sin(lat * r); };
        float fx, fy;
        if (wm_.rB) {
            double a[3], b[3];
            vec(wm_.rax, wm_.ray, a);
            vec(wm_.rbx, wm_.rby, b);
            const double dotp = std::clamp(a[0] * b[0] + a[1] * b[1] + a[2] * b[2], -1.0, 1.0), om = std::acos(dotp);
            std::vector<std::pair<float, float>> pts;
            std::vector<char> ok;
            for (int i = 0; i <= 64; ++i) {
                const double t = i / 64.0;
                double p[3];
                for (int k = 0; k < 3; ++k) p[k] = om < 1e-6 ? a[k] : (std::sin((1 - t) * om) * a[k] + std::sin(t * om) * b[k]) / std::sin(om);
                float sx = 0, sy = 0;
                const bool vis = scr(std::atan2(p[1], p[0]) / r, std::asin(std::clamp(p[2], -1.0, 1.0)) / r, sx, sy);
                pts.push_back({sx, sy});
                ok.push_back(vis);
            }
            for (int pass = 0; pass < 2; ++pass)
                for (size_t i = 1; i < pts.size(); ++i)
                    if (ok[i] && ok[i - 1]) gfx_.line(pts[i - 1].first, pts[i - 1].second, pts[i].first, pts[i].second, pass == 0 ? pal_.paper : pal_.ribbon, pass == 0 ? 5.0f : 2.5f);
        }
        for (int e = 0; e < (wm_.rB ? 2 : 1); ++e)
            if (scr(e ? wm_.rbx : wm_.rax, e ? wm_.rby : wm_.ray, fx, fy)) {
                gfx_.circle(fx, fy, 6, pal_.paper, true);
                gfx_.circle(fx, fy, 4, pal_.ribbon, true);
            }
    }
    // A picture that isn't 2:1 isn't squeezed quietly: it keeps its shape unless told to stretch.
    if (!bb.empty() && map.coverage >= 359.999 && !globe::isEquirect(bb)) {
        const std::wstring note = map.fit == "stretch"
            ? L"This map isn't 2:1 (" + std::to_wstring((int)bb.w) + L"×" + std::to_wstring((int)bb.h) + L"), so it's stretched to fill the globe."
            : L"This map isn't 2:1 (" + std::to_wstring((int)bb.w) + L"×" + std::to_wstring((int)bb.h) + L"): it keeps its shape, with the base showing round it.";
        gfx_.text(note, {board.x + 14, board.bottom() - 52, board.w - 28, 20}, Font::Small, pal_.ink, {Align::Left, false, true});
        linkText("wm:fit", board.x + 14, board.bottom() - 30, map.fit == "stretch" ? L"Keep its shape instead" : L"Stretch it to fill the globe", [this] {
            if (worldmaps::Map* m = wmCurrent()) { m->fit = m->fit == "stretch" ? std::string() : std::string("stretch"); wm_.texKey.clear(); wmSave(); }
        }, Font::Small);
    }
    if (wm_.arrange) {
        std::wstring sel = L"Arranging: click a picture, drag it over the globe, wheel to scale it. Drag the sea to turn the globe.";
        for (const auto& p : map.pieces)
            if (p.id == wm_.piece && !p.layer) sel = L"Selected: " + w(p.name.empty() ? std::string("picture") : p.name) + L" — drag to move it, wheel to scale it (layers on it go with it).";
        gfx_.text(sel, {board.x + 14, board.y + board.h - 24, board.w - 28, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
    }
}

}  // namespace nrs
