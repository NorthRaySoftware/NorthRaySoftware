// World maps (0.166): a world's maps built from pictures placed side by side, with views to switch between.
// Pictures keep their transparency (the library's loader makes premultiplied BGRA, drawn with alpha).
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

void StudioApp::drawWorldMaps(const Rect& r) {
    wmReload();
    worldmaps::Map* map = wmCurrent();
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    float y = r.y + 22;
    linkText("wm:back", r.x + pad, y, L"‹ World", [this] { wm_.open = false; invalidate(); });
    gfx_.text(L"MAPS", {r.x + pad + 90, y + 2, 100, 18}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 34;
    // The maps: a chooser and a way to make one.
    {
        float x = r.x + pad;
        const std::wstring cur = map ? w(map->name) : L"No maps yet";
        linkText("wm:pick", x, y, cur + L"  ▾", [this] {
            std::vector<std::wstring> items;
            std::vector<Id> realmFor;   // for an item that makes a map for a realm
            int cur = -1;
            auto realmName = [this](const Id& id) { const Entry* e = lib_->entry(id); return e && !e->deleted ? e->name : std::string(); };
            for (size_t i = 0; i < wm_.maps.size(); ++i) {
                const std::string rn = realmName(wm_.maps[i].realm);
                items.push_back(w(wm_.maps[i].name) + (rn.empty() ? L"" : L"  (" + w(rn) + L")"));
                realmFor.push_back({});
                if (wm_.maps[i].id == wm_.map) cur = (int)i;
            }
            // A realm or plane with no map yet can be given one.
            std::set<Id> has;
            for (const auto& m2 : wm_.maps) if (!m2.realm.empty()) has.insert(m2.realm);
            for (const Entry* e : lib_->entriesOf(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                if (e->kind == "realm" && !has.count(e->id)) { items.push_back(L"+ Make a map for " + w(e->name)); realmFor.push_back(e->id); }
            if (items.size() < 2) return;
            const int i = popupAt(hwnd(), items, cur);
            if (i < 0) return;
            if (!realmFor[(size_t)i].empty()) {
                const Entry* e = lib_->entry(realmFor[(size_t)i]);
                worldmaps::Map nm;
                nm.id = worldmaps::newId();
                nm.name = e ? e->name : "Map";
                nm.realm = realmFor[(size_t)i];
                wm_.maps.push_back(nm);
                wm_.map = nm.id;
                wm_.view.clear();
                wm_.piece.clear();
                wmSave();
                return;
            }
            wm_.map = wm_.maps[(size_t)i].id;
            wm_.view.clear();
            wm_.piece.clear();
            wm_.zoom = 1;
            invalidate();
        }, Font::Heading);
        x += gfx_.measureWidth(cur + L"  ▾", Font::Heading) + 28;
        auto act = [&](const std::string& id, const std::wstring& t, std::function<void()> f) {
            linkText(id, x, y + 6, t, std::move(f), Font::Small);
            x += gfx_.measureWidth(t, Font::Small) + 20;
        };
        act("wm:new", L"+ New map…", [this] {
            std::wstring name = L"The world";
            if (const World* wd = lib_->world(wb_.world)) name = w(wd->name);
            if (!wm_.maps.empty()) name = L"Map " + std::to_wstring(wm_.maps.size() + 1);
            if (!cjui::askText(hwnd(), L"New map", L"What is this map called? (A plane for now; a globe comes later.)", name, L"Make it")) return;
            worldmaps::Map m;
            m.id = worldmaps::newId();
            m.name = cjui::narrow(name).empty() ? "Map" : cjui::narrow(name);
            wm_.maps.push_back(m);
            wm_.map = m.id;
            wm_.view.clear();
            wm_.piece.clear();
            wmSave();
        });
        if (map) {
            act("wm:rename", L"Rename", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                std::wstring name = w(m->name);
                if (!cjui::askText(hwnd(), L"Rename the map", L"Map name", name, L"Rename") || name.empty()) return;
                m->name = cjui::narrow(name);
                wmSave();
            });
            act("wm:delete", L"Delete the map", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                if (cjui::messageBox(hwnd(), L"Delete the map “" + w(m->name) + L"”? Its pictures stay in Artwork.", L"Delete the map", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                const std::vector<worldmaps::Map> before = wm_.maps;
                wm_.maps.erase(std::remove_if(wm_.maps.begin(), wm_.maps.end(), [&](const worldmaps::Map& x) { return x.id == wm_.map; }), wm_.maps.end());
                wm_.map = wm_.maps.empty() ? std::string() : wm_.maps.front().id;
                wmSave();
                flashUndo(L"Deleted the map.", [this, before] { wm_.maps = before; wm_.map = before.front().id; wmSave(); });
            });
        }
    }
    y += 40;
    if (!map) {
        y += gfx_.text(L"A map is built from one or more pictures placed side by side (two halves of a world, a large map drawn in sections), with views to switch between: terrain, political, a map as it stood in an earlier era. Pictures keep their transparency. Make one with + New map.",
                       {r.x + pad, y, std::min(r.w - pad * 2, 680.0f), 90}, Font::Small, pal_.inkFaint) + 12;
        wm_.board = {};
        gfx_.popClip();
        return;
    }
    // The views, and what can be done with the picture selected.
    {
        float x = r.x + pad;
        const std::string curView = map->views.empty() ? std::string() : (std::any_of(map->views.begin(), map->views.end(), [&](const worldmaps::View& v) { return v.id == wm_.view; }) ? wm_.view : map->views.front().id);
        for (const worldmaps::View& v : map->views) {
            const std::wstring nm = w(v.name);
            const float cw = gfx_.measureWidth(nm, Font::Small) + 26;
            const Rect chip{x, y, cw, 28};
            const std::string id = "wm:view:" + v.id;
            addHit(id, chip, [this, vid = v.id] { wm_.view = vid; wm_.piece.clear(); invalidate(); });
            const bool on = v.id == curView;
            gfx_.fillRounded(chip, 14, on ? pal_.ribbon : pal_.surface.mix(pal_.sunken, 0.4f * hoverAmount(id)));
            if (!on) gfx_.strokeRounded(chip, 14, pal_.rule);
            gfx_.text(nm, chip, Font::Small, on ? pal_.paper : pal_.ink, {Align::Center, false, true, true});
            x += cw + 8;
        }
        linkText("wm:addview", x + 4, y + 4, L"+ View…", [this] {
            worldmaps::Map* m = wmCurrent();
            if (!m) return;
            std::wstring name = m->views.empty() ? L"Terrain" : L"View " + std::to_wstring(m->views.size() + 1);
            if (!cjui::askText(hwnd(), L"New view", L"A view is a way of seeing the same place: Terrain, Political, Night, or the map as it was in an earlier era. Pictures you add while it's shown belong to it; a picture can also be put in every view.", name, L"Make it")) return;
            worldmaps::View v{worldmaps::newId(), cjui::narrow(name).empty() ? "View" : cjui::narrow(name)};
            // The first view takes the pictures the map already has.
            if (m->views.empty()) for (auto& p : m->pieces) p.view.clear();
            m->views.push_back(v);
            wm_.view = v.id;
            wm_.piece.clear();
            wmSave();
        }, Font::Small);
        if (!map->views.empty()) {
            const float vx = x + 4 + gfx_.measureWidth(L"+ View…", Font::Small) + 20;
            linkText("wm:viewmenu", vx, y + 4, L"This view ▾", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m || m->views.empty()) return;
                const std::string vid = wm_.view.empty() ? m->views.front().id : wm_.view;
                const int i = popupAt(hwnd(), {L"Rename this view…", L"Remove this view and its pictures"});
                if (i == 0) {
                    for (auto& v : m->views)
                        if (v.id == vid) {
                            std::wstring name = w(v.name);
                            if (cjui::askText(hwnd(), L"Rename the view", L"View name", name, L"Rename") && !name.empty()) { v.name = cjui::narrow(name); wmSave(); }
                        }
                } else if (i == 1) {
                    if (cjui::messageBox(hwnd(), L"Remove this view and the pictures made for it? The pictures stay in Artwork.", L"Remove the view", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                    const std::vector<worldmaps::Map> before = wm_.maps;
                    worldmaps::removeView(*m, vid);
                    wm_.view.clear();
                    wm_.piece.clear();
                    wmSave();
                    flashUndo(L"Removed the view.", [this, before] { wm_.maps = before; wmSave(); });
                }
            }, Font::Small);
        }
        y += 38;
        float ax = r.x + pad;
        auto act = [&](const std::string& id, const std::wstring& t, std::function<void()> f) {
            linkText(id, ax, y, t, std::move(f), Font::Small);
            ax += gfx_.measureWidth(t, Font::Small) + 20;
        };
        act("wm:addpic", L"+ Add pictures…", [this] { wmAddPicture(); });
        act("wm:addlayer", L"+ Layer picture…", [this] { wmAddPicture(true); });
        act("wm:placemap", L"+ Place a map here…", [this] { wmPlaceMap(); });
        {
            const Entry* re = lib_->entry(map->realm);
            const std::wstring rl = re && !re->deleted ? L"Realm: " + w(re->name) + L" ▾" : L"Realm: none ▾";
            act("wm:realm", rl, [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                std::vector<std::wstring> items{L"None (the world's own map)"};
                std::vector<Id> ids{Id{}};
                int cur = m->realm.empty() ? 0 : -1;
                for (const Entry* e : lib_->entriesOf(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                    if (e->kind == "realm") { items.push_back(w(e->name)); ids.push_back(e->id); if (e->id == m->realm) cur = (int)ids.size() - 1; }
                if (items.size() == 1) { flash(L"Add a realm or plane to the bible first, then give it a map here.", 7); return; }
                const int i = popupAt(hwnd(), items, cur);
                if (i < 0) return;
                m->realm = ids[(size_t)i];
                wmSave();
            });
        }
        act("wm:shape", map->shape == "sphere" ? L"Shape: Globe ▾" : L"Shape: Plane ▾", [this] {
            worldmaps::Map* m = wmCurrent();
            if (!m) return;
            const int i = popupAt(hwnd(), {L"Plane: a flat map you pan and zoom", L"Globe: the map wrapped round a sphere"}, m->shape == "sphere" ? 1 : 0);
            if (i < 0) return;
            m->shape = i == 1 ? "sphere" : "plane";
            wm_.zoom = 1;
            wm_.texKey.clear();
            wm_.arrange = false;
            wmSave();
        });
        if (map->shape == "sphere") {
            act("wm:globe", L"Globe ▾", [this] { wmGlobeMenu(); });
            act("wm:arrange", wm_.arrange ? L"✓ Arranging pictures" : L"Arrange pictures", [this] { wm_.arrange = !wm_.arrange; wm_.piece.clear(); invalidate(); });
        } else act("wm:wrap", map->wrap ? L"✓ Wraps east to west" : L"Wrap east to west", [this] {
            if (worldmaps::Map* m = wmCurrent()) { m->wrap = !m->wrap; wmSave(); }
        });
        // The picture selected.
        const worldmaps::Piece* sel = nullptr;
        for (const auto& p : map->pieces) if (p.id == wm_.piece) sel = &p;
        if (sel) {
            ax += 8;
            gfx_.text(L"Selected: " + w(sel->name.empty() ? std::string("picture") : sel->name), {ax, y, 240, 20}, Font::SmallStrong, pal_.ink, {Align::Left, false, true});
            ax += std::min(240.0f, gfx_.measureWidth(L"Selected: " + w(sel->name.empty() ? std::string("picture") : sel->name), Font::SmallStrong)) + 16;
            act("wm:fwd", L"Bring forward", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                for (size_t i = 0; i + 1 < m->pieces.size(); ++i) if (m->pieces[i].id == wm_.piece) { std::swap(m->pieces[i], m->pieces[i + 1]); break; }
                wmSave();
            });
            act("wm:back2", L"Send back", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                for (size_t i = 1; i < m->pieces.size(); ++i) if (m->pieces[i].id == wm_.piece) { std::swap(m->pieces[i], m->pieces[i - 1]); break; }
                wmSave();
            });
            if (sel->layer) {
                act("wm:lock", sel->locked ? L"Unlock" : L"Lock", [this] {
                    if (worldmaps::Map* m = wmCurrent()) for (auto& p : m->pieces) if (p.id == wm_.piece) p.locked = !p.locked;
                    wmSave();
                });
                act("wm:fade", L"Fade ▾", [this] {
                    worldmaps::Map* m = wmCurrent();
                    if (!m) return;
                    const int i = popupAt(hwnd(), {L"Solid (100%)", L"75%", L"50%", L"25%"});
                    if (i < 0) return;
                    for (auto& p : m->pieces) if (p.id == wm_.piece) p.opacity = i == 0 ? 1.0 : i == 1 ? 0.75 : i == 2 ? 0.5 : 0.25;
                    wmSave();
                });
                act("wm:fadein", L"Fade in on zoom ▾", [this] {
                    worldmaps::Map* m = wmCurrent();
                    if (!m) return;
                    const int i = popupAt(hwnd(), {L"Always shown", L"When zoomed in to 2×", L"When zoomed in to 4×", L"When zoomed in to 8×"});
                    if (i < 0) return;
                    for (auto& p : m->pieces) if (p.id == wm_.piece) p.fadeIn = i == 0 ? 0 : i == 1 ? 2 : i == 2 ? 4 : 8;
                    wmSave();
                });
                auto resize = [this](double k) {
                    worldmaps::Map* m = wmCurrent();
                    if (!m) return;
                    for (auto& p : m->pieces)
                        if (p.id == wm_.piece) {   // about its centre
                            const double cx = p.x + p.w / 2, cy = p.y + p.h / 2;
                            p.w *= k; p.h *= k; p.x = cx - p.w / 2; p.y = cy - p.h / 2;
                        }
                    wmSave();
                };
                act("wm:larger", L"Larger", [resize] { resize(1.1); });
                act("wm:smaller", L"Smaller", [resize] { resize(1 / 1.1); });
                if (!sel->submap.empty())
                    act("wm:openmap", L"Open that map ›", [this, id = sel->submap] { wm_.map = id; wm_.view.clear(); wm_.piece.clear(); wm_.zoom = 1; invalidate(); });
            }
            if (!map->views.empty())
                act("wm:inview", L"Which view…", [this] {
                    worldmaps::Map* m = wmCurrent();
                    if (!m) return;
                    std::vector<std::wstring> items{L"Every view"};
                    int cur = 0;
                    worldmaps::Piece* pc = nullptr;
                    for (auto& p : m->pieces) if (p.id == wm_.piece) pc = &p;
                    if (!pc) return;
                    for (size_t i = 0; i < m->views.size(); ++i) { items.push_back(L"Only in " + w(m->views[i].name)); if (pc->view == m->views[i].id) cur = (int)i + 1; }
                    const int i = popupAt(hwnd(), items, cur);
                    if (i < 0) return;
                    pc->view = i == 0 ? std::string() : m->views[(size_t)i - 1].id;
                    wmSave();
                });
            act("wm:remove", L"Remove", [this] {
                worldmaps::Map* m = wmCurrent();
                if (!m) return;
                const std::vector<worldmaps::Map> before = wm_.maps;
                m->pieces.erase(std::remove_if(m->pieces.begin(), m->pieces.end(), [&](const worldmaps::Piece& p) { return p.id == wm_.piece; }), m->pieces.end());
                wm_.piece.clear();
                wmSave();
                flashUndo(L"Took the picture off the map. It stays in Artwork.", [this, before] { wm_.maps = before; wmSave(); });
            });
        }
        y += 34;
    }
    // The board.
    const Rect board{r.x + pad, y, r.w - pad * 2, std::max(200.0f, r.bottom() - y - 44)};
    wm_.board = board;
    gfx_.fillRounded(board, 10, pal_.sunken.mix(pal_.paper, 0.45f));
    const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
    gfx_.pushClip(board);
    if (map->shape == "sphere") {
        wmDrawGlobe(board, *map);
    } else if (bb.empty()) {
        gfx_.text(L"No pictures yet. Add one, or several to place side by side. Layers go over a map\u2019s own pictures.", board, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
    } else {
        const float fit = (float)std::min((board.w - 24) / bb.w, (board.h - 24) / bb.h);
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
        // A wrapping map is drawn again to each side while it still shows.
        int lo = 0, hi = 0;
        if (map->wrap) {
            const float mapW = (float)bb.w * wm_.scale;
            lo = -(int)std::ceil(std::max(0.0f, ox - board.x) / mapW) - 0;
            hi = (int)std::ceil(std::max(0.0f, board.right() - (ox + mapW)) / mapW);
        }
        Rect selBox{};
        bool anySel = false;
        for (int k = lo; k <= hi; ++k)
            for (const worldmaps::DrawItem& it : wmItems) {
                const Rect pr{ox + (float)(it.rect.x + k * bb.w) * wm_.scale, oy + (float)it.rect.y * wm_.scale, (float)it.rect.w * wm_.scale, (float)it.rect.h * wm_.scale};
                if (pr.right() < board.x || pr.x > board.right() || pr.bottom() < board.y || pr.y > board.bottom()) continue;
                if (!gfx_.drawImage(w(lib_->blobPath(it.blob)), pr, false, (float)it.alpha))
                    gfx_.text(L"A picture is missing.", pr, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
                if (k == 0 && it.pieceId == wm_.piece) {
                    if (!anySel) selBox = pr; else {
                        const float x0 = std::min(selBox.x, pr.x), y0 = std::min(selBox.y, pr.y);
                        selBox = {x0, y0, std::max(selBox.right(), pr.right()) - x0, std::max(selBox.bottom(), pr.bottom()) - y0};
                    }
                    anySel = true;
                }
            }
        if (anySel) gfx_.strokeRounded(selBox, 2, pal_.ribbon, 2);
        wm_.board = board;
        // Where the first copy's origin is, for the mouse.
        wm_.startPX = ox;   // reused as the screen origin of the map between frames
        wm_.startPY = oy;
    }
    gfx_.popClip();
    // The layers, listed in the board's corner: show or hide, lock, select.
    {
        std::vector<const worldmaps::Piece*> ls;
        for (auto it = map->pieces.rbegin(); it != map->pieces.rend(); ++it) if (it->layer) ls.push_back(&*it);
        if (!ls.empty()) {
            const float lw = 230, rowH = 26;
            const float lh = std::min(board.h - 60, 34 + (float)ls.size() * rowH);
            const Rect lr{board.x + 10, board.y + 10, lw, lh};
            gfx_.fillRounded(lr, 8, pal_.surface.withAlpha(0.95f));
            gfx_.strokeRounded(lr, 8, pal_.rule);
            gfx_.text(L"LAYERS", {lr.x + 12, lr.y + 8, 100, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
            float ry = lr.y + 30;
            for (const worldmaps::Piece* p : ls) {
                if (ry + rowH > lr.bottom()) break;
                const std::string pid = p->id;
                const Rect eye{lr.x + 8, ry, 26, rowH - 2}, lock{lr.x + 34, ry, 26, rowH - 2}, name{lr.x + 64, ry, lw - 72, rowH - 2};
                addHit("wm:eye:" + pid, eye, [this, pid] {
                    if (worldmaps::Map* m = wmCurrent()) for (auto& q : m->pieces) if (q.id == pid) q.visible = !q.visible;
                    wmSave();
                });
                addHit("wm:lk:" + pid, lock, [this, pid] {
                    if (worldmaps::Map* m = wmCurrent()) for (auto& q : m->pieces) if (q.id == pid) q.locked = !q.locked;
                    wmSave();
                });
                addHit("wm:ln:" + pid, name, [this, pid] { wm_.piece = pid; invalidate(); });
                tooltip("wm:eye:" + pid, p->visible ? L"Hide this layer" : L"Show this layer");
                tooltip("wm:lk:" + pid, p->locked ? L"Unlock: it can be moved again" : L"Lock: it can't be moved or picked by mistake");
                if (p->id == wm_.piece) gfx_.fillRounded(name, 5, pal_.sunken);
                gfx_.text(p->visible ? L"●" : L"○", eye, Font::Small, p->visible ? pal_.ink : pal_.inkFaint, {Align::Center, false, false, true});
                gfx_.text(p->locked ? L"▣" : L"▢", lock, Font::Small, p->locked ? pal_.ink : pal_.inkFaint, {Align::Center, false, false, true});
                const bool isMap = !p->submap.empty();
                gfx_.text((isMap ? L"▦ " : L"") + w(p->name.empty() ? std::string("layer") : p->name), name, Font::Small, p->visible ? pal_.ink : pal_.inkFaint, {Align::Left, false, true, true});
                ry += rowH;
            }
        }
    }
    // Zoom, in the board's corner.
    {
        const float zy = board.y + 10, zx = board.right() - 10 - 3 * 34;
        const Rect zr{zx - 4, zy - 4, 3 * 34 + 8, 36};
        gfx_.fillRounded(zr, 8, pal_.surface);
        gfx_.strokeRounded(zr, 8, pal_.rule);
        auto zbtn = [&](int i, const std::string& id, const std::wstring& lbl, std::function<void()> fn, const std::wstring& tip) {
            const Rect br{zx + i * 34.0f, zy, 30, 28};
            addHit(id, br, std::move(fn));
            tooltip(id, tip);
            gfx_.fillRounded(br, 6, pal_.sunken.withAlpha(hoverAmount(id)));
            gfx_.text(lbl, br, Font::SmallStrong, pal_.ink, {Align::Center, false, false, true});
        };
        zbtn(0, "wm:zout", L"−", [this] { wm_.zoom = std::max(1.0f, wm_.zoom / 1.4f); invalidate(); }, L"Zoom out");
        zbtn(1, "wm:zfit", L"Fit", [this] { wm_.zoom = 1; invalidate(); }, L"The whole map");
        zbtn(2, "wm:zin", L"+", [this] { wm_.zoom = std::min(16.0f, wm_.zoom * 1.4f); invalidate(); }, L"Zoom in");
    }
    gfx_.text(L"Wheel to zoom · drag the background to move about · drag a picture to place it (its edges snap to the others') · click one to select it",
              {r.x + pad, board.bottom() + 10, r.w - pad * 2, 20}, Font::Small, pal_.inkFaint, {Align::Left, false, true});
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

bool StudioApp::wmMouseDown(float x, float y) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || !wm_.board.contains(x, y)) return false;
    const std::string id = hitAt(x, y);
    if (id.rfind("wm:", 0) == 0) return false;   // the zoom buttons and the layer list click as usual
    worldmaps::Map* map = wmCurrent();
    if (!map) return false;
    wm_.downX = x, wm_.downY = y, wm_.moved = false;
    if (map->shape == "sphere") {
        double lon, lat;
        const bool on = wmGlobePoint(x, y, lon, lat);
        if (wm_.arrange && on) {
            if (const worldmaps::Piece* gp = globe::pieceAtLonLat(*map, wm_.view, lon, lat)) {   // a picture: drag it over the sphere
                wm_.piece = gp->id;
                const globe::Patch pt = globe::patchOf(*map, wm_.view, *gp);
                wm_.drag = 4;
                wm_.startPX = pt.lon - lon;   // where it was grabbed, so it doesn't jump
                wm_.startPY = pt.lat - lat;
                SetCapture(hwnd());
                invalidate();
                return true;
            }
        }
        wm_.drag = 3;   // anywhere else a globe turns
        wm_.startCX = wm_.lon;
        wm_.startCY = wm_.lat;
        SetCapture(hwnd());
        return true;
    }
    const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
    const worldmaps::Piece* p = pieceAt(*map, wmItems, x, y, (float)wm_.startPX, (float)wm_.startPY, wm_.scale, bb.w, map->wrap);
    if (p) {
        wm_.piece = p->id;
        wm_.drag = 2;
        wm_.startCX = p->x;
        wm_.startCY = p->y;
    } else {
        wm_.drag = 1;
        wm_.startCX = wm_.cx;
        wm_.startCY = wm_.cy;
    }
    SetCapture(hwnd());
    invalidate();
    return true;
}

bool StudioApp::wmMouseMove(float x, float y, bool leftDown) {
    if (!wm_.drag) return false;
    if (!leftDown) { wmMouseUp(x, y); return true; }
    if (std::hypot(x - wm_.downX, y - wm_.downY) > 4) wm_.moved = true;
    worldmaps::Map* map = wmCurrent();
    if (!map || wm_.scale <= 0) return true;
    if (wm_.drag == 3) {
        const double perPx = 57.3 / std::max(50.0f, wm_.scale);   // wm_.scale is the globe's radius in pixels
        wm_.lon = wm_.startCX - (x - wm_.downX) * perPx;
        while (wm_.lon > 180) wm_.lon -= 360;
        while (wm_.lon < -180) wm_.lon += 360;
        wm_.lat = std::clamp(wm_.startCY + (y - wm_.downY) * perPx, -90.0, 90.0);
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
    const double dx = (x - wm_.downX) / wm_.scale, dy = (y - wm_.downY) / wm_.scale;
    if (wm_.drag == 1) {
        wm_.cx = wm_.startCX - dx;
        wm_.cy = wm_.startCY - dy;
    } else if (wm_.moved) {
        bool layer = false;
        for (auto& p : map->pieces) if (p.id == wm_.piece) layer = p.layer;
        if (layer) {   // a layer goes where it's put, and attaches to the picture it lands on
            for (auto& p : map->pieces) if (p.id == wm_.piece) { p.x = wm_.startCX + dx; p.y = wm_.startCY + dy; }
            worldmaps::attachByPosition(*map, wm_.piece, wm_.view);
        } else {
            worldmaps::moveSnapped(*map, wm_.piece, wm_.startCX + dx, wm_.startCY + dy, 8.0 / wm_.scale);
        }
    }
    invalidate();
    return true;
}

bool StudioApp::wmMouseUp(float, float) {
    if (!wm_.drag) return false;
    const int kind = wm_.drag;
    wm_.drag = 0;
    ReleaseCapture();
    if ((kind == 2 || kind == 4) && wm_.moved) wmSave();
    else if (kind == 1 && !wm_.moved) { wm_.piece.clear(); }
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
        wm_.zoom = std::clamp(wm_.zoom * (lines > 0 ? 1 / 1.15f : 1.15f), 1.0f, 6.0f);
        invalidate();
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
    look.north = m->north;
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
    const int px = (int)std::clamp(side, 64.0f, 1000.0f);
    const int zq = (int)std::lround(wm_.zoom * 4);
    // The 2:1 picture is made again only when the map, its view or the zoom (layers fade by it) changes.
    const std::string tkey = lib_->setting("worldmaps:" + scope(wb_.world, wb_.book)) + "|" + wm_.map + "|" + wm_.view + "|" + std::to_string(zq);
    std::ostringstream mk;   // live changes (a picture being dragged) aren't saved yet
    for (const auto& p : map.pieces) mk << p.id << ':' << p.globeWidth << ',' << p.globeLon << ',' << p.globeLat << ',' << p.x << ',' << p.y << ',' << p.w << ';';
    mk << map.coverage << ',' << map.centreLon << ',' << map.centreLat << ',' << map.fit;
    const std::string fullKey = tkey + "|" + mk.str();
    if (fullKey != wm_.texKey) {
        wm_.texKey = fullKey;
        const std::vector<worldmaps::Map> maps = wm_.maps;
        wm_.tex = globe::composeTexture(maps, map, wm_.view, wm_.zoom, map.coverage < 200 ? 4096 : 2048, [this](const std::string& blob) {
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
    look.north = map.north;
    std::uint8_t rgb[3];
    if (globe::parseColour(map.baseColour, rgb)) { look.base[0] = rgb[0]; look.base[1] = rgb[1]; look.base[2] = rgb[2]; }
    std::ostringstream rk;
    rk << fullKey << '|' << std::lround(wm_.lon * 10) << '|' << std::lround(wm_.lat * 10) << '|' << px << '|' << std::lround(scale * 100) << '|' << map.baseColour << '|' << map.tilt << '|' << map.north;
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
