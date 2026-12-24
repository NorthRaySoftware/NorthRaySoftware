// NorthRay Capture's window: the gallery of scene layouts (0.27), opened by + on the Scenes panel. Every layout from
// core/scene_templates as a picture in the stream's theme: the real designs drawn small (chat, now playing, cards,
// frames), your screen and camera as stand-ins. Filters for the kind of stream and with or without chat, a search, and a
// big preview of the one picked with Add this scene.
#include "capture_window.hpp"
#include "video/design_render.hpp"

#include "ncap/design.hpp"
#include "ncap/scene_templates.hpp"

#include <algorithm>
#include <cctype>

namespace ncap {

using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::narrow;
using cjui::Rect;
using cjui::widen;
namespace st = scene_templates;
namespace dz = design;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Every word of the search in the layout's name, description or kind.
bool matches(const st::SceneTemplate& t, const std::string& query) {
    const std::string hay = lower(std::string(t.name) + " " + t.description + " " + t.type);
    std::size_t i = 0;
    while (i < query.size()) {
        while (i < query.size() && query[i] == ' ') ++i;
        std::size_t j = i;
        while (j < query.size() && query[j] != ' ') ++j;
        if (j > i && hay.find(lower(query.substr(i, j - i))) == std::string::npos) return false;
        i = j;
    }
    return true;
}

std::wstring partWords(const st::SceneTemplate& t) {
    std::vector<std::wstring> w;
    auto add = [&](const std::wstring& s) {
        if (std::find(w.begin(), w.end(), s) == w.end()) w.push_back(s);
    };
    for (auto& p : t.parts) {
        switch (p.kind) {
            case st::PartKind::Display: add(L"your screen"); break;
            case st::PartKind::Camera: add(L"your camera in a frame"); break;
            case st::PartKind::AuroraSky: add(L"an aurora sky"); break;
            case st::PartKind::AuroraPulse: add(L"an aurora that moves with the music"); break;
            case st::PartKind::Design: {
                const std::string d = p.design;
                if (d == "chat-box") add(L"chat");
                else if (d == "now-playing") add(L"what's playing (only while music plays)");
                else if (d == "lower-third") add(L"your name");
                else if (d == "show-title") add(L"the show's title");
                else if (d == "socials-bar") add(L"your socials");
                else if (d == "logo-watermark") add(L"your logo");
                else if (d == "writing") add(L"the Writing card");
                else if (d == "starting-soon") add(L"the Starting Soon screen");
                else if (d == "be-right-back") add(L"the Be Right Back screen");
                else if (d == "ending") add(L"the Ending screen");
                break;
            }
        }
    }
    std::wstring out;
    for (std::size_t i = 0; i < w.size(); ++i) out += (i ? (i + 1 == w.size() ? L" and " : L", ") : L"") + w[i];
    if (!out.empty()) out[0] = (wchar_t)towupper(out[0]);
    return out + L".";
}

}  // namespace

void CaptureWindow::openSceneGallery() {
    openSettings(true);
    galleryOpen_ = true;
    invalidate();
}

// A layout drawn into `r`: backgrounds and stand-ins drawn here, designs rendered small and kept. `budget` limits how
// many designs are rendered in one paint (the rest come on the next frames).
void CaptureWindow::drawLayoutPicture(const st::SceneTemplate& t, const Rect& r, int& budget) {
    const dz::Theme theme = currentTheme();
    const dz::SkyLook sky = dz::skyLook(theme);
    auto col = [](dz::Rgba c, float a = 1.0f) { return Color{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, a}; };
    gfx_.pushClip(r);
    gfx_.fill(r, Color{0.06f, 0.07f, 0.1f, 1});
    std::vector<st::Rect> placed(t.parts.size(), st::Rect{0, 0, 0, 0});
    const float dpi = gfx_.dpiScale();
    for (std::size_t i = 0; i < t.parts.size(); ++i) {
        const st::Part& p = t.parts[i];
        dz::Document doc;
        if (p.kind == st::PartKind::Design) doc = dz::themedTemplate(p.design, theme);
        st::Rect q = st::place(p, r.w, r.h, p.kind == st::PartKind::Design ? (float)doc.width : 0, p.kind == st::PartKind::Design ? (float)doc.height : 0);
        if (p.follows >= 0 && !doc.elements.empty()) {
            const auto& h = doc.elements[0];
            q = st::frameAround(placed[(size_t)p.follows], (float)doc.width, (float)doc.height, {h.x, h.y, h.w, h.h});
        }
        placed[i] = q;
        const Rect at{r.x + q.x, r.y + q.y, q.w, q.h};
        switch (p.kind) {
            case st::PartKind::Display: {   // your screen: a plain desktop with a window on it
                gfx_.fillGradient(at, 0, Color{0.16f, 0.19f, 0.25f, 1}, Color{0.10f, 0.12f, 0.17f, 1});
                const Rect win{at.x + at.w * 0.18f, at.y + at.h * 0.16f, at.w * 0.6f, at.h * 0.62f};
                gfx_.fillRounded(win, 3, Color{0.22f, 0.25f, 0.32f, 1});
                gfx_.fill({win.x, win.y, win.w, std::max(3.0f, win.h * 0.07f)}, Color{0.3f, 0.34f, 0.42f, 1});
                if (r.w > 360) gfx_.text(L"Your screen", {win.x, win.y + win.h * 0.4f, win.w, 22}, Font::Small, Color{1, 1, 1, 0.35f}, {Align::Center, false, true});
                break;
            }
            case st::PartKind::AuroraSky:
            case st::PartKind::AuroraPulse: {   // the theme's sky with a glow of its colours
                gfx_.fillGradient(at, 0, col(sky.night), col(sky.night, 1).mix(col(sky.c2), 0.25f));
                gfx_.glow(at.x + at.w * 0.3f, at.y + at.h * 0.35f, at.w * 0.45f, at.h * 0.3f, col(sky.c1, 0.45f));
                gfx_.glow(at.x + at.w * 0.72f, at.y + at.h * 0.3f, at.w * 0.35f, at.h * 0.25f, col(sky.c2, 0.35f));
                break;
            }
            case st::PartKind::Camera: {   // a stand-in: head and shoulders
                gfx_.fill(at, Color{0.2f, 0.22f, 0.27f, 1});
                const float cx = at.x + at.w / 2, s = at.h;
                gfx_.circle(cx, at.y + s * 0.42f, s * 0.17f, Color{0.45f, 0.48f, 0.55f, 1}, true);
                gfx_.fillRounded({cx - s * 0.32f, at.y + s * 0.64f, s * 0.64f, s * 0.5f}, s * 0.2f, Color{0.45f, 0.48f, 0.55f, 1});
                break;
            }
            case st::PartKind::Design: {
                // Rendered at the size it shows, kept by theme, layout, part and size.
                const int pxW = std::max(8, (int)std::lround(at.w * dpi));
                const std::string key = galleryThemeKey_ + "|" + t.id + "|" + std::to_string(i) + "|" + std::to_string(pxW);
                auto it = galleryPics_.find(key);
                if (it == galleryPics_.end() && budget > 0) {
                    --budget;
                    video::DesignPicture pic;
                    std::wstring err;
                    // Sample details where yours aren't set yet, so the picture shows what goes where.
                    video::Placeholders v = profile_;
                    const std::pair<const char*, const char*> samples[] = {
                        {"name", "Your name"}, {"song", "Song title"}, {"artist", "Artist"}, {"show", "Your show"}, {"episode", "Episode 12"},
                        {"twitch", "twitch.tv/you"}, {"tagline", "Streaming tonight"}};
                    for (auto& [k, s] : samples) {
                        bool have = false;
                        for (auto& x : v) have |= x.first == k && !x.second.empty();
                        if (!have) v.push_back({k, s});
                    }
                    ThemePic out;
                    if (video::renderDesign(doc, 1e9f, (float)pxW / (float)std::max(1, doc.width), v, pic, err, true)) {
                        out.w = pic.w, out.h = pic.h;
                        out.bgra.resize(pic.bgra.size());
                        for (std::size_t k = 0; k < pic.bgra.size(); k += 4)   // BGRA → RGBA
                            out.bgra[k] = pic.bgra[k + 2], out.bgra[k + 1] = pic.bgra[k + 1], out.bgra[k + 2] = pic.bgra[k], out.bgra[k + 3] = pic.bgra[k + 3];
                    }
                    it = galleryPics_.emplace(key, std::move(out)).first;
                }
                if (it == galleryPics_.end()) {   // not drawn yet: a faint box where it goes
                    gfx_.fillRounded(at, 4, Color{1, 1, 1, 0.08f});
                    break;
                }
                if (!it->second.bgra.empty())
                    gfx_.drawPixels(widen("gallery:" + key), it->second.w, it->second.h, it->second.bgra.data(), at, true);
                break;
            }
        }
    }
    gfx_.popClip();
}

void CaptureWindow::drawSceneGallery(const Rect& area) {
    gfx_.fill(area, pal_.paper);
    // The pictures are kept for the theme and details as they are; they're drawn again when either changes.
    const dz::Theme theme = currentTheme();
    std::string themeKey = dz::themesToJson({[&] { dz::Theme c = theme; c.builtIn = false; return c; }()});
    for (auto& [k, v] : profile_) themeKey += k + "=" + v + ";";
    if (themeKey != galleryThemeKey_) {
        for (auto& [k, v] : galleryPics_) gfx_.forgetImage(widen("gallery:" + k));
        galleryPics_.clear();
        galleryThemeKey_ = themeKey;
    }
    int budget = 10;

    const auto& all = st::all();
    std::vector<const st::SceneTemplate*> shown;
    for (auto& t : all) {
        if (!galleryType_.empty() && galleryType_ != t.type) continue;
        if (galleryChat_ == 1 && !t.chat) continue;
        if (galleryChat_ == 2 && t.chat) continue;
        if (!galleryQuery_.empty() && !matches(t, galleryQuery_)) continue;
        shown.push_back(&t);
    }
    const st::SceneTemplate* sel = nullptr;
    for (auto& t : all)
        if (gallerySel_ == t.id) sel = &t;

    // The preview on the right.
    const float panelW = std::clamp(area.w * 0.34f, 320.0f, 520.0f);
    const Rect panel{area.right() - panelW, area.y, panelW, area.h};
    const Rect left{area.x, area.y, area.w - panelW, area.h};
    {
        gfx_.fill(panel, pal_.ink.withAlpha(0.03f));
        float px = panel.x + 20, py = panel.y + 22;
        const float pw = panel.w - 40;
        if (!sel) {
            gfx_.text(L"Pick a layout", {px, py, pw, 28}, Font::Heading, pal_.ink, {Align::Left, false, true});
            py += 34;
            gfx_.text(L"Each one is a whole scene in your theme: your screen or a sky, your camera in its frame, and designs you can edit "
                      L"afterwards. Every layout has what's playing, shown only while music plays.",
                      {px, py, pw, 120}, Font::Small, pal_.inkMuted);
        } else {
            const Rect pic{px, py, pw, pw * 9 / 16};
            int big = 6;
            drawLayoutPicture(*sel, pic, big);
            if (big <= 0) invalidate();
            gfx_.strokeRounded(pic, 4, pal_.rule, 1);
            py += pic.h + 14;
            gfx_.text(widen(sel->name), {px, py, pw, 28}, Font::Heading, pal_.ink, {Align::Left, false, true, true});
            py += 32;
            float tw = 0;
            tag(px, py, widen(sel->type), pal_.ribbon, &tw);
            tag(px + tw + 8, py, sel->chat ? L"With chat" : L"Without chat", pal_.inkMuted);
            py += 30;
            py += gfx_.text(partWords(*sel), {px, py, pw, 80}, Font::Small, pal_.inkMuted) + 16;
            button("gal:add", {px, py, pw, 38}, L"Add this scene", [this, sel] {
                const st::SceneTemplate& t = *sel;
                galleryOpen_ = false;
                openSettings(false);
                sceneFromTemplate(t);
            }, true);
            py += 48;
            gfx_.text(L"Double-click a layout to add it straight away.", {px, py, pw, 20}, Font::Small, pal_.inkFaint, {Align::Left, false, true});
        }
    }

    // The gallery on the left.
    const float top = beginScroll(left);
    const float pad = 24, x = left.x + pad, w = left.w - 2 * pad;
    float y = top + 20;
    gfx_.text(L"New scene", {x, y, 300, 34}, Font::Title, pal_.ink, {Align::Left, false});
    button("gal:close", {x + w - 90, y + 2, 90, 32}, L"Close", [this] {
        galleryOpen_ = false;
        openSettings(false);
    });
    button("gal:empty", {x + w - 260, y + 2, 160, 32}, L"An empty scene…", [this] {
        galleryOpen_ = false;
        openSettings(false);
        newScene();
    });
    y += 46;
    // Filters: the kind of stream, with or without chat, and a search.
    {
        float fx = x;
        auto chip = [&](const std::string& id, const std::wstring& label, bool on, std::function<void()> act) {
            const float cw = gfx_.measureWidth(label, Font::Small) + 26;
            if (fx + cw > x + w) fx = x, y += 36;
            const Rect c{fx, y, cw, 28};
            accessible(id, label, cjui::AccRole::CheckBox, on ? 1 : 0);
            addHit(id, c, act);
            gfx_.fillRounded(c, 14, on ? pal_.ribbon.withAlpha(0.22f) : pal_.ink.withAlpha(0.05f + 0.05f * hoverAmount(id)));
            gfx_.strokeRounded(c, 14, on ? pal_.ribbon : pal_.rule, 1);
            gfx_.text(label, {c.x, c.y + 5, c.w, 20}, Font::Small, on ? pal_.ink : pal_.inkMuted, {Align::Center, false, true});
            fx += cw + 8;
        };
        auto count = [&](const char* type) {
            int n = 0;
            for (auto& t : all) n += !type || std::string(t.type) == type;
            return n;
        };
        chip("gal:type:", L"All (" + std::to_wstring(count(nullptr)) + L")", galleryType_.empty(), [this] {
            galleryType_.clear();
            invalidate();
        });
        for (const char* ty : st::types())
            chip(std::string("gal:type:") + ty, widen(ty) + L" (" + std::to_wstring(count(ty)) + L")", galleryType_ == ty, [this, ty] {
                galleryType_ = ty;
                invalidate();
            });
        y += 38;
        fx = x;
        const wchar_t* chats[] = {L"With or without chat", L"With chat", L"Without chat"};
        for (int k = 0; k < 3; ++k)
            chip("gal:chat:" + std::to_string(k), chats[k], galleryChat_ == k, [this, k] {
                galleryChat_ = k;
                invalidate();
            });
        const float sw = std::min(300.0f, x + w - fx);
        if (sw > 140) {
            button("gal:search", {fx + 8, y - 3, sw - 8, 34}, galleryQuery_.empty() ? L"Search…" : L"Search: " + widen(galleryQuery_), [this] {
                askText(L"Search the layouts (every word must match its name or what's in it)", widen(galleryQuery_), [this](const std::wstring& v) {
                    galleryQuery_ = narrow(v);
                    invalidate();
                });
            });
        }
        y += 44;
    }
    if (shown.empty()) {
        gfx_.text(L"No layout matches. Choose All, or clear the search.", {x, y, w, 30}, Font::Body, pal_.inkFaint);
        endScroll(y - top + 60);
        return;
    }
    const int cols = std::max(1, (int)((w + 16) / 280));
    const float cw = (w - 16.0f * (cols - 1)) / cols, ph = cw * 9 / 16;
    std::string typeNow;
    int col = 0;
    for (const st::SceneTemplate* t : shown) {
        if (typeNow != t->type) {   // a heading for each kind of stream
            if (col) y += ph + 64, col = 0;
            typeNow = t->type;
            gfx_.text(widen(t->type), {x, y, w, 24}, Font::Heading, pal_.ink, {Align::Left, false, true});
            y += 32;
        }
        const float cx = x + (cw + 16) * col, cy = y;
        const Rect card{cx, cy, cw, ph + 52};
        const bool visible = cy + card.h >= left.y && cy <= left.bottom();
        const std::string hid = std::string("gal:card:") + t->id;
        accessible(hid, widen(t->name), cjui::AccRole::ListItem);
        addHit(hid, card, [this, t] {
            // A second click on the one picked within half a second adds it.
            const ULONGLONG now = GetTickCount64();
            if (gallerySel_ == t->id && now - galleryClickAt_ < 500) {
                const st::SceneTemplate& tt = *t;
                galleryOpen_ = false;
                openSettings(false);
                sceneFromTemplate(tt);
                return;
            }
            gallerySel_ = t->id;
            galleryClickAt_ = now;
            invalidate();
        });
        tooltip(hid, widen(t->description));
        if (visible) {
            const bool on = gallerySel_ == t->id;
            gfx_.fillRounded(card, 10, pal_.ink.withAlpha(0.04f + 0.04f * hoverAmount(hid)));
            drawLayoutPicture(*t, {cx, cy, cw, ph}, budget);
            gfx_.strokeRounded(card, 10, on ? pal_.ribbon : pal_.rule, on ? 3.0f : 1.0f);
            gfx_.text(widen(t->name), {cx + 12, cy + ph + 8, cw - 24, 22}, Font::Body, pal_.ink, {Align::Left, false, true, true});
            gfx_.text(t->chat ? L"With chat" : L"Without chat", {cx + 12, cy + ph + 28, cw - 24, 18}, Font::Small, pal_.inkMuted,
                      {Align::Left, false, true});
        }
        if (++col == cols) col = 0, y += ph + 64;
    }
    if (col) y += ph + 64;
    if (budget <= 0) invalidate();   // more pictures to draw
    endScroll(y - top + 24);
}

}  // namespace ncap
