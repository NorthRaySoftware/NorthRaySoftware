// Colour palettes on bible pages (0.149): named swatches under the page, taken from its picture with a click or
// suggested from it, palette files for artists (.gpl, .ase) both ways, and a printable artist sheet.
#include "studio_app.hpp"
#include "cjui/menu.hpp"
#include "cjui/dialog.hpp"
#include "studio/palette.hpp"
#include "studio/cover.hpp"
#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

namespace nrs {

using namespace studio;
using cjui::Align;
using cjui::Font;
using cjui::Rect;

static std::wstring w(const std::string& s) { return widen(s); }

namespace {

cjui::Color colourOfHex(const std::string& hex) { return cjui::hexColor(hex.c_str()); }

// A picture's pixels, kept while the same file is shown (a click takes the colour under it).
const palette::Pixels& pixelsOf(const std::string& path) {
    static std::string lastPath;
    static palette::Pixels px;
    if (path != lastPath) { px = palette::loadPicture(path); lastPath = path; }
    return px;
}

void copyToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t))) {
        if (void* p = GlobalLock(h)) {
            memcpy(p, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
        }
    }
    CloseClipboard();
}

std::string fileName(const std::string& s) {
    std::string o;
    for (char c : s) o += std::strchr("\\/:*?\"<>|", c) ? '-' : c;
    return o.empty() ? std::string("Palette") : o;
}

}  // namespace

void StudioApp::setPalette(const Id& entryId, const std::vector<Entry::Swatch>& pal, const std::wstring& said) {
    const Entry* x = lib_->entry(entryId);
    if (!x || x->palette == pal) return;
    const Entry before = *x;
    Entry u = *x;
    u.palette = pal;
    lib_->updateEntry(u);
    flashUndo(said, [this, before] { lib_->updateEntry(before); invalidate(); });
    invalidate();
}

void StudioApp::addPaletteColour(const Id& entryId, const std::string& hex0, const std::wstring& name0) {
    const Entry* e = lib_->entry(entryId);
    if (!e) return;
    std::string hex = hex0;
    if (hex.empty()) {   // the colour wheel first, the page's own colours as swatches
        std::vector<std::pair<std::wstring, std::string>> sw;
        for (const auto& s : e->palette) sw.push_back({w(s.name.empty() ? s.hex : s.name), s.hex});
        cjui::ColourChoice c;
        c.colour = e->palette.empty() ? (e->colour.empty() ? std::string("#8A5A3C") : e->colour) : e->palette.back().hex;
        if (!cjui::colourBox(hwnd(), L"A colour for " + w(e->name) + L"'s palette", c, sw)) return;
        hex = c.colour;
    }
    std::wstring name = name0;
    if (!cjui::askText(hwnd(), L"Name the colour",
                       L"What it's the colour of (" + w(hex) + L"): hair, eyes, a cloak; stone, banners. Leave it blank for none.", name, L"Add it"))
        return;
    const Entry* x = lib_->entry(entryId);
    if (!x) return;
    auto pal = x->palette;
    pal.push_back({narrow(name), hex});
    setPalette(entryId, pal, L"Added " + (name.empty() ? w(hex) : name) + L" to the palette.");
}

void StudioApp::paletteSwatchMenu(const Id& entryId, size_t i) {
    const Entry* e = lib_->entry(entryId);
    if (!e || i >= e->palette.size()) return;
    const Entry::Swatch s = e->palette[i];
    std::vector<cjui::MenuItem> menu;
    menu.push_back(cjui::MenuItem::item(L"Change the colour…", 1));
    menu.push_back(cjui::MenuItem::item(L"Rename…", 2));
    menu.push_back(cjui::MenuItem::item(L"Copy " + w(s.hex), 3));
    menu.push_back(cjui::MenuItem::sep());
    menu.push_back(cjui::MenuItem::item(L"Move earlier", 4, {}, i > 0));
    menu.push_back(cjui::MenuItem::item(L"Move later", 5, {}, i + 1 < e->palette.size()));
    menu.push_back(cjui::MenuItem::sep());
    menu.push_back(cjui::MenuItem::item(L"Remove", 6));
    POINT pt;
    GetCursorPos(&pt);
    const UINT ch = cjui::showMenu(hwnd(), menu, pt, pal_);
    const Entry* x = lib_->entry(entryId);
    if (!ch || !x || i >= x->palette.size()) return;
    auto p = x->palette;
    const std::wstring label = w(s.name.empty() ? s.hex : s.name);
    if (ch == 1) {
        std::vector<std::pair<std::wstring, std::string>> sw;
        for (const auto& o : x->palette) sw.push_back({w(o.name.empty() ? o.hex : o.name), o.hex});
        cjui::ColourChoice c;
        c.colour = s.hex;
        if (!cjui::colourBox(hwnd(), L"The colour of " + label, c, sw)) return;
        p[i].hex = c.colour;
        setPalette(entryId, p, L"Changed " + label + L" to " + w(c.colour) + L".");
    } else if (ch == 2) {
        std::wstring name = w(s.name);
        if (!cjui::askText(hwnd(), L"Rename the colour", L"What it's the colour of:", name, L"Rename")) return;
        p[i].name = narrow(name);
        setPalette(entryId, p, L"Renamed it " + (name.empty() ? w(s.hex) : name) + L".");
    } else if (ch == 3) {
        copyToClipboard(hwnd(), w(s.hex));
        flash(L"Copied " + w(s.hex) + L".", 3);
    } else if (ch == 4 || ch == 5) {
        std::swap(p[i], p[ch == 4 ? i - 1 : i + 1]);
        setPalette(entryId, p, L"Moved " + label + L".");
    } else if (ch == 6) {
        p.erase(p.begin() + (long)i);
        setPalette(entryId, p, L"Removed " + label + L" from the palette.");
    }
}

void StudioApp::suggestPaletteFromPicture(const Id& entryId) {
    const Entry* e = lib_->entry(entryId);
    if (!e || e->imageBlob.empty()) return;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    const auto all = palette::mainColours(palette::loadPicture(lib_->blobPath(e->imageBlob)), 6);
    if (all.empty()) { flash(L"Its picture couldn't be read.", 5); return; }
    std::vector<std::string> main;   // those not in the palette already
    for (const std::string& h : all)
        if (std::none_of(e->palette.begin(), e->palette.end(), [&](const Entry::Swatch& s) { return s.hex == h; })) main.push_back(h);
    if (main.empty()) { flash(L"Its picture's main colours are all in the palette already.", 5); return; }
    // Each main colour offered with a tick; the ones picked are added, named after.
    std::vector<cjui::MenuItem> menu;
    for (size_t k = 0; k < main.size(); ++k) menu.push_back(cjui::MenuItem::item(L"Add " + w(main[k]) + L"\u2026", (UINT)(k + 1)));
    menu.push_back(cjui::MenuItem::sep());
    menu.push_back(cjui::MenuItem::item(main.size() == 1 ? std::wstring(L"Add it, unnamed") : L"Add all " + std::to_wstring(main.size()) + L", unnamed", 100));
    POINT pt;
    GetCursorPos(&pt);
    const UINT ch = cjui::showMenu(hwnd(), menu, pt, pal_);
    if (!ch) return;
    if (ch == 100) {
        const Entry* x = lib_->entry(entryId);
        if (!x) return;
        auto p = x->palette;
        for (const std::string& h : main) palette::mergeInto(p, {{"", h}});
        setPalette(entryId, p, L"Added its picture's main colours. Click one to name it.");
        return;
    }
    addPaletteColour(entryId, main[ch - 1]);
}

void StudioApp::importPaletteFile(const Id& entryId) {
    const std::wstring path = askOpenPath(L"Palette files (.gpl, .ase)", L"*.gpl;*.ase", L"Add colours from a palette file");
    if (path.empty()) return;
    std::ifstream in(path.c_str(), std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    const auto got = palette::fromFile(ss.str());
    if (got.empty()) { cjui::messageBox(hwnd(), L"That file has no colours this can read. It reads GIMP and Krita (.gpl) and Adobe (.ase) palettes.", L"Palette", MB_OK | MB_ICONWARNING); return; }
    const Entry* x = lib_->entry(entryId);
    if (!x) return;
    auto p = x->palette;
    const size_t before = p.size();
    palette::mergeInto(p, got);
    const size_t added = p.size() - before;
    if (!added) { flash(L"Every colour in that file is in the palette already.", 5); return; }
    setPalette(entryId, p, L"Added " + std::to_wstring(added) + (added == 1 ? L" colour" : L" colours") +
                               (added < got.size() ? L" (the others are in the palette by name already)." : L"."));
}

void StudioApp::exportPaletteFile(const Id& entryId, bool ase) {
    const Entry* e = lib_->entry(entryId);
    if (!e || e->palette.empty()) return;
    const std::wstring path = ase ? askSavePath(L"Adobe palette", L"*.ase", L"ase", w(fileName(e->name)) + L" palette", L"Export the palette for Adobe apps")
                                  : askSavePath(L"GIMP and Krita palette", L"*.gpl", L"gpl", w(fileName(e->name)) + L" palette",
                                                L"Export the palette for GIMP and Krita");
    if (path.empty()) return;
    std::ofstream out(path.c_str(), std::ios::binary);
    out << (ase ? palette::toAse(e->name, e->palette) : palette::toGpl(e->name, e->palette));
    if (!out) { cjui::messageBox(hwnd(), L"Couldn't save the palette there.", L"Palette", MB_OK | MB_ICONWARNING); return; }
    flash(L"Saved " + std::to_wstring(e->palette.size()) + (e->palette.size() == 1 ? L" colour" : L" colours") + L" as " + (ase ? L".ase." : L".gpl."), 5);
}

void StudioApp::exportArtistSheet(const Id& entryId) {
    const Entry* e = lib_->entry(entryId);
    if (!e) return;
    const std::wstring path = askSavePath(L"PDF", L"*.pdf", L"pdf", w(fileName(e->name)) + L" - artist sheet", L"Save the artist sheet");
    if (path.empty()) return;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    cover::Sheet sh;
    sh.title = e->name;
    sh.kindLine = entryKindLabel(e->kind);
    if (const World* wo = lib_->world(e->worldId)) sh.kindLine += " · " + wo->name;
    if (!e->imageBlob.empty()) sh.picturePath = lib_->blobPath(e->imageBlob);
    for (const auto& s : e->palette) sh.swatches.push_back({s.name, s.hex});
    sh.letter = GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IMEASURE, nullptr, 0) > 0 && [] {
        wchar_t m[4] = {};
        GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IMEASURE, m, 4);
        return m[0] == L'1';   // US measurement: Letter
    }();
    const auto r = cover::artistSheet(sh, narrow(exeDir() + L"\\fonts"));
    if (!r.ok) { cjui::messageBox(hwnd(), w(r.error), L"Artist sheet", MB_OK | MB_ICONWARNING); return; }
    std::ofstream out(path.c_str(), std::ios::binary);
    out << r.pdf;
    if (!out) { cjui::messageBox(hwnd(), L"Couldn't save the sheet there.", L"Artist sheet", MB_OK | MB_ICONWARNING); return; }
    flash(L"Saved the artist sheet (" + std::to_wstring(r.pages) + (r.pages == 1 ? L" page" : L" pages") + L").", 5);
}

std::vector<StudioApp::ToolItem> StudioApp::paletteTools(const Entry& e) {
    std::vector<ToolItem> t;
    t.push_back(ToolItem::item(L"Add a colour…", [this, id = e.id] { addPaletteColour(id); }));
    t.push_back(ToolItem::item(L"Take a colour from its picture", [this] {
        wb_.palettePicking = true;
        for (auto& [name, at] : wb_.anchors)   // where the palette was last drawn: go there
            if (name == L"Palette") wb_.scroll = std::clamp(at - 16, 0.0f, std::max(0.0f, wb_.content - pageRect_.h));
        invalidate();
    }));
    if (e.imageBlob.empty()) t.back().enabled = false;
    t.push_back(ToolItem::item(L"Suggest colours from its picture…", [this, id = e.id] { suggestPaletteFromPicture(id); }));
    if (e.imageBlob.empty()) t.back().enabled = false;
    t.push_back(ToolItem::item(L"Add colours from a palette file…", [this, id = e.id] { importPaletteFile(id); }));
    t.push_back(ToolItem::item(L"Export for GIMP and Krita (.gpl)…", [this, id = e.id] { exportPaletteFile(id, false); }));
    if (e.palette.empty()) t.back().enabled = false;
    t.push_back(ToolItem::item(L"Export for Adobe apps (.ase)…", [this, id = e.id] { exportPaletteFile(id, true); }));
    if (e.palette.empty()) t.back().enabled = false;
    t.push_back(ToolItem::item(L"Artist sheet (PDF)…", [this, id = e.id] { exportArtistSheet(id); }));
    return t;
}

// The palette on the page: its swatches, and the picture to take a colour from while picking.
float StudioApp::drawPaletteSection(const Rect& m, float y, const Entry& e) {
    const float cw = m.w;
    wb_.anchors.push_back({L"Palette", y - m.y});
    gfx_.text(L"PALETTE" + (e.palette.empty() ? std::wstring() : L"  ·  " + std::to_wstring(e.palette.size())), {m.x, y, cw, 18}, Font::Label,
              pal_.inkFaint, {Align::Left, false});
    {
        float lx = m.right();
        auto act = [&](const std::string& id, const std::wstring& t, std::function<void()> f) {
            lx -= gfx_.measureWidth(t, Font::Small);
            linkText(id, lx, y - 2, t, std::move(f));
            lx -= 22;
        };
        act("wb:paldraw", L"Draw with it\u2026", [this, id = e.id] { openInDrawing("--page", id); });
        if (!e.palette.empty()) act("wb:palsheet", L"Artist sheet…", [this, id = e.id] { exportArtistSheet(id); });
        if (!e.imageBlob.empty() && !wb_.palettePicking)
            act("wb:palpickon", L"Take one from its picture", [this] { wb_.palettePicking = true; invalidate(); });
        act("wb:paladd", L"+ Add a colour…", [this, id = e.id] { addPaletteColour(id); });
    }
    y += 30;
    if (e.palette.empty() && !wb_.palettePicking)
        y += gfx_.text(L"Named colours for it: hair, eyes, a cloak; stone, banners. Artists can have them as a palette file or a printed sheet "
                       L"(Palette in the panel).",
                       {m.x, y, std::min(cw, 640.0f), 40}, Font::Small, pal_.inkFaint) + 14;
    // The swatches: a block of the colour, its name and its hex. Click (or right-click) one for what can be done with it.
    if (!e.palette.empty()) {
        const float tw = 128, bh = 54, th = bh + 42, gap = 12;
        float lx = m.x;
        for (size_t i = 0; i < e.palette.size(); ++i) {
            if (lx + tw > m.right() && lx > m.x) { lx = m.x; y += th + gap; }
            const auto& s = e.palette[i];
            const Rect tr{lx, y, tw, th}, br{lx, y, tw, bh};
            const std::string id = "wb:sw:" + std::to_string(i);
            addHit(id, tr, [this, i, eid = e.id] { paletteSwatchMenu(eid, i); });
            tooltip(id, L"Change, rename, copy, move or remove it");
            softShadow(br, 8, 0.25f + 0.75f * hoverAmount(id));
            gfx_.fillRounded(br, 8, colourOfHex(s.hex));
            gfx_.strokeRounded(br, 8, pal_.rule);
            gfx_.text(s.name.empty() ? std::wstring(L"Unnamed") : w(s.name), {lx + 2, y + bh + 6, tw - 4, 18}, Font::Small,
                      s.name.empty() ? pal_.inkFaint : pal_.ink, {Align::Left, false, true, true});
            gfx_.text(w(s.hex), {lx + 2, y + bh + 24, tw - 4, 16}, Font::Label, pal_.inkMuted, {Align::Left, false, true, true});
            if (focused(id)) focusRing(tr);
            lx += tw + gap;
        }
        y += th + 20;
    }
    // Taking a colour from the picture: the picture shown here, and a click on it takes the colour there.
    if (wb_.palettePicking) {
        if (e.imageBlob.empty()) { wb_.palettePicking = false; return y; }
        const Rect band{m.x, y, cw, 34};
        gfx_.fillRounded(band, 6, pal_.ribbon.withAlpha(0.14f));
        gfx_.text(L"Click on the picture where the colour is.", {band.x + 12, band.y, band.w - 100, band.h}, Font::Body, pal_.ink,
                  {Align::Left, false, true, true});
        linkText("wb:palpickstop", band.right() - 60, band.y + 9, L"Stop", [this] { wb_.palettePicking = false; invalidate(); });
        y += 44;
        const std::string path = lib_->blobPath(e.imageBlob);
        const auto [iw, ih] = gfx_.imageSize(w(path));
        float pw = std::min(cw, 640.0f), ph = iw > 0 ? pw * ih / (float)iw : pw * 0.75f;
        if (ph > 520) { ph = 520; pw = iw > 0 ? ph * iw / (float)ih : pw; }
        const Rect pr{m.x, y, pw, ph};
        addHit("wb:palpick", pr, [this, pr, path, eid = e.id] {
            const float fx = std::clamp((mouseX() - pr.x) / pr.w, 0.0f, 1.0f), fy = std::clamp((mouseY() - pr.y) / pr.h, 0.0f, 1.0f);
            const std::string hex = palette::colourAt(pixelsOf(path), fx, fy, 2);
            if (hex.empty()) { flash(L"Its picture couldn't be read.", 5); return; }
            wb_.palettePicking = false;
            addPaletteColour(eid, hex);
        }, false);
        softShadow(pr, 4, 0.35f);
        if (!gfx_.drawImage(w(path), pr, false)) {
            gfx_.fillRounded(pr, 4, pal_.sunken);
            gfx_.text(L"The picture is missing.", pr, Font::Small, pal_.inkFaint, {Align::Center, false, false, true});
        }
        gfx_.strokeRounded(pr, 4, pal_.ribbon, 2);
        y += ph + 24;
    }
    return y + 8;
}

}  // namespace nrs
