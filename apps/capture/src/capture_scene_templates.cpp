// NorthRay Capture's window: new scenes from templates (core/scene_templates). The parts become sources and
// items: the screen is the main monitor (one already captured is reused), the camera is the one already in
// use or the first Windows lists (none: those parts are left out and you're told), the facecam frame
// follows the camera, the aurora sky and designs take the brand kit's colours.
#include "capture_window.hpp"

#include "log.hpp"
#include "video/devices.hpp"

#include "ncap/aurora_sky.hpp"
#include "ncap/design.hpp"
#include "ncap/scene_templates.hpp"

#include "cjui/menu.hpp"

#include <nlohmann/json.hpp>

namespace ncap {

using cjui::MenuItem;
using cjui::narrow;
using cjui::widen;
using nlohmann::json;
namespace st = scene_templates;

void CaptureWindow::newSceneMenu() {
    // Layouts with chat and without (0.24), each grouped by the kind of stream.
    const auto& ts = st::all();
    auto group = [&](bool chat) {
        std::vector<MenuItem> sub;
        for (const char* type : st::types()) {
            bool any = false;
            for (std::size_t i = 0; i < ts.size(); ++i) {
                if (ts[i].chat != chat || std::string(ts[i].type) != type) continue;
                if (!any) sub.push_back(MenuItem::heading(widen(type)));
                any = true;
                sub.push_back(MenuItem::item(widen(ts[i].name) + L"  ·  " + widen(ts[i].description), 100 + (UINT)i));
            }
        }
        return sub;
    };
    int withChat = 0;
    for (auto& t : ts) withChat += t.chat;
    std::vector<MenuItem> items = {MenuItem::item(L"An empty scene…", 1), MenuItem::sep(),
                                   MenuItem::sub(L"A layout with chat (" + std::to_wstring(withChat) + L")", group(true)),
                                   MenuItem::sub(L"A layout without chat (" + std::to_wstring(ts.size() - withChat) + L")", group(false))};
    POINT pt;
    GetCursorPos(&pt);
    const UINT cmd = cjui::showMenu(hwnd(), items, pt, pal_);
    if (cmd == 1) newScene();
    else if (cmd >= 100 && cmd < 100 + ts.size()) sceneFromTemplate(ts[cmd - 100]);
}

void CaptureWindow::sceneFromTemplate(const st::SceneTemplate& t) {
    const float cw = (float)scenes_.canvasWidth, ch = (float)scenes_.canvasHeight;
    const Id scene = scenes_.addScene(t.name);
    std::vector<Id> items(t.parts.size());
    std::vector<st::Rect> rects(t.parts.size(), st::Rect{0, 0, 0, 0});
    std::vector<std::wstring> notes;
    // The designs in the stream's theme (0.21).
    std::vector<design::Document> made;
    made.reserve(t.parts.size());
    auto designDoc = [&](const char* id) -> const design::Document* {
        design::Document d = design::themedTemplate(id, currentTheme());
        if (d.name.empty()) return nullptr;
        made.push_back(d);
        return &made.back();
    };
    for (std::size_t i = 0; i < t.parts.size(); ++i) {
        const st::Part& p = t.parts[i];
        Id source;
        const design::Document* doc = p.kind == st::PartKind::Design ? designDoc(p.design) : nullptr;
        st::Rect r = st::place(p, cw, ch, doc ? (float)doc->width : 0, doc ? (float)doc->height : 0);
        if (p.follows >= 0) {
            if (items[(size_t)p.follows].empty()) continue;   // what it goes with isn't there
            const design::Element* hole = doc && !doc->elements.empty() ? &doc->elements[0] : nullptr;
            if (doc && hole) r = st::frameAround(rects[(size_t)p.follows], (float)doc->width, (float)doc->height, {hole->x, hole->y, hole->w, hole->h});
        }
        switch (p.kind) {
            case st::PartKind::Display: {
                std::string monitor;
                for (auto& m : video::listMonitors())
                    if (m.primary || monitor.empty()) monitor = narrow(m.device);
                if (monitor.empty()) {
                    notes.push_back(L"no screen was found");
                    break;
                }
                for (auto& s : scenes_.sources())   // the screen already captured: the same source
                    if (s.kind == SourceKind::Display && s.settings.find(json(monitor).dump()) != std::string::npos) source = s.id;
                if (source.empty())
                    source = scenes_.addSource(SourceKind::Display, "Main screen", json{{"monitor", monitor}, {"method", "auto"}, {"cursor", true}}.dump());
                break;
            }
            case st::PartKind::Camera: {
                for (auto& s : scenes_.sources())   // a camera can only be opened once: use the one in use
                    if (s.kind == SourceKind::Camera) {
                        source = s.id;
                        break;
                    }
                if (source.empty()) {
                    const auto cams = video::listCameras();
                    if (cams.empty()) {
                        notes.push_back(L"no camera was found, so the camera and its frame were left out");
                        break;
                    }
                    source = scenes_.addSource(SourceKind::Camera, narrow(cams[0].name), json{{"device", narrow(cams[0].link)}, {"name", narrow(cams[0].name)}}.dump());
                }
                break;
            }
            case st::PartKind::AuroraSky:
            case st::PartKind::AuroraPulse: {
                aurora_sky::Settings a;
                themeSky(a);
                a.width = (int)cw;
                a.height = (int)ch;
                const bool pulse = p.kind == st::PartKind::AuroraPulse;
                source = scenes_.addSource(pulse ? SourceKind::AuroraPulse : SourceKind::AuroraSky, pulse ? "Aurora pulse" : "Aurora sky", aurora_sky::toJson(a));
                break;
            }
            case st::PartKind::Design:
                if (doc) source = scenes_.addSource(SourceKind::Design, doc->name, design::toJson(*doc));
                break;
        }
        if (source.empty()) continue;
        items[i] = scenes_.addItem(scene, source, Transform{r.x, r.y, r.w, r.h});
        rects[i] = r;
        if (p.follows >= 0 && !items[i].empty()) {
            std::string err;
            if (!scenes_.followItem(scene, items[i], items[(size_t)p.follows], err)) log::warn("Scene template: a frame couldn't follow its camera: " + err);
        }
    }
    scenes_.setCurrent(scene);
    syncSources();
    syncAudio();
    scenesChanged();
    log::info(std::string("Scene added from the template \"") + t.id + "\": " + scenes_.scene(scene)->name);
    std::wstring msg = L"Added the " + widen(t.name) + L" scene. Right-click its designs to edit them; Your details fills in names and links.";
    for (auto& n : notes) msg += L" (" + n + L".)";
    flash(msg, 9);
}

}  // namespace ncap
