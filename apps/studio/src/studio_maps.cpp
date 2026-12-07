// World maps (0.166): a world's maps built from pictures placed side by side, with views to switch between.
// Pictures keep their transparency (the library's loader makes premultiplied BGRA, drawn with alpha).
#include "studio_app.hpp"
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <fstream>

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
void StudioApp::wmAddPicture() {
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
        worldmaps::placeBeside(*m, p, m->views.empty() ? std::string() : v);
        wm_.piece = p.id;
        m->pieces.push_back(std::move(p));
        ++added;
    }
    if (added) {
        wmSave();
        flash(added == 1 ? L"Added the picture beside the others: drag it into place; its edges snap to the others'." : L"Added the pictures side by side: drag them into place.", 8);
    }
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
        linkText("wm:pick", x, y, cur + (wm_.maps.size() > 1 ? L"  ▾" : L""), [this] {
            std::vector<std::wstring> items;
            int cur = -1;
            for (size_t i = 0; i < wm_.maps.size(); ++i) { items.push_back(w(wm_.maps[i].name)); if (wm_.maps[i].id == wm_.map) cur = (int)i; }
            if (items.size() < 2) return;
            const int i = popupAt(hwnd(), items, cur);
            if (i < 0) return;
            wm_.map = wm_.maps[(size_t)i].id;
            wm_.view.clear();
            wm_.piece.clear();
            wm_.zoom = 1;
            invalidate();
        }, Font::Heading);
        x += gfx_.measureWidth(cur + (wm_.maps.size() > 1 ? L"  ▾" : L""), Font::Heading) + 28;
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
        act("wm:wrap", map->wrap ? L"✓ Wraps east to west" : L"Wrap east to west", [this] {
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
    if (bb.empty()) {
        gfx_.text(L"No pictures yet. Add one, or several to place side by side.", board, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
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
        const auto ps = worldmaps::shown(*map, wm_.view);
        // A wrapping map is drawn again to each side while it still shows.
        int lo = 0, hi = 0;
        if (map->wrap) {
            const float mapW = (float)bb.w * wm_.scale;
            lo = -(int)std::ceil(std::max(0.0f, ox - board.x) / mapW) - 0;
            hi = (int)std::ceil(std::max(0.0f, board.right() - (ox + mapW)) / mapW);
        }
        for (int k = lo; k <= hi; ++k)
            for (const worldmaps::Piece* p : ps) {
                const Rect pr{ox + (float)(p->x + k * bb.w) * wm_.scale, oy + (float)p->y * wm_.scale, (float)p->w * wm_.scale, (float)p->h * wm_.scale};
                if (pr.right() < board.x || pr.x > board.right() || pr.bottom() < board.y || pr.y > board.bottom()) continue;
                if (!gfx_.drawImage(w(lib_->blobPath(p->blob)), pr, false))
                    gfx_.text(L"A picture is missing.", pr, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
                if (k == 0 && p->id == wm_.piece) gfx_.strokeRounded(pr, 2, pal_.ribbon, 2);
            }
        wm_.board = board;
        // Where the first copy's origin is, for the mouse.
        wm_.startPX = ox;   // reused as the screen origin of the map between frames
        wm_.startPY = oy;
    }
    gfx_.popClip();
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

// The picture under a screen point, topmost first (the first copy of a wrapping map, or any copy).
static const worldmaps::Piece* pieceAt(const worldmaps::Map& map, const std::string& view, float x, float y, float ox, float oy, float sc, double mapW, bool wrap, int* copy) {
    const auto ps = worldmaps::shown(map, view);
    for (auto it = ps.rbegin(); it != ps.rend(); ++it) {
        const worldmaps::Piece* p = *it;
        for (int k = wrap ? -8 : 0; k <= (wrap ? 8 : 0); ++k) {
            const Rect pr{ox + (float)(p->x + k * mapW) * sc, oy + (float)p->y * sc, (float)p->w * sc, (float)p->h * sc};
            if (pr.contains(x, y)) { if (copy) *copy = k; return p; }
        }
    }
    return nullptr;
}

bool StudioApp::wmMouseDown(float x, float y) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || !wm_.board.contains(x, y)) return false;
    const std::string id = hitAt(x, y);
    if (id.rfind("wm:z", 0) == 0) return false;   // the zoom buttons click as usual
    worldmaps::Map* map = wmCurrent();
    if (!map) return false;
    wm_.downX = x, wm_.downY = y, wm_.moved = false;
    const worldmaps::Rect bb = worldmaps::bounds(*map, wm_.view);
    int copy = 0;
    const worldmaps::Piece* p = pieceAt(*map, wm_.view, x, y, (float)wm_.startPX, (float)wm_.startPY, wm_.scale, bb.w, map->wrap, &copy);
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
    const double dx = (x - wm_.downX) / wm_.scale, dy = (y - wm_.downY) / wm_.scale;
    if (wm_.drag == 1) {
        wm_.cx = wm_.startCX - dx;
        wm_.cy = wm_.startCY - dy;
    } else if (wm_.moved) {
        worldmaps::moveSnapped(*map, wm_.piece, wm_.startCX + dx, wm_.startCY + dy, 8.0 / wm_.scale);
    }
    invalidate();
    return true;
}

bool StudioApp::wmMouseUp(float, float) {
    if (!wm_.drag) return false;
    const int kind = wm_.drag;
    wm_.drag = 0;
    ReleaseCapture();
    if (kind == 2 && wm_.moved) wmSave();
    else if (kind == 1 && !wm_.moved) { wm_.piece.clear(); }
    invalidate();
    return true;
}

bool StudioApp::wmWheel(float x, float y, float lines) {
    if (ws_ != Workspace::Worldbuilding || !wm_.open || !wm_.board.contains(x, y)) return false;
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

}  // namespace nrs
