#include "studio/map_site.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>

#include "studio/globe.hpp"
#include "studio/worldmaps.hpp"

namespace studio::mapsite {

namespace {
constexpr double kPi = 3.14159265358979323846;

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '&': o += "&amp;"; break;
            case '<': o += "&lt;"; break;
            case '>': o += "&gt;"; break;
            case '"': o += "&quot;"; break;
            default: o += c;
        }
    }
    return o;
}
std::string num(double v, int dp = 2) { char b[40]; std::snprintf(b, sizeof b, "%.*f", dp, v); return b; }

globe::Image loadBlob(const Library& lib, const std::string& blob) {
    std::ifstream f(lib.blobPath(blob), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return globe::decode(bytes);
}

bool labelShown(const worldmaps::Label& l, const std::string& view, const std::function<bool(const Id&)>& shows) {
    if (!l.visible) return false;
    if (!l.view.empty() && !view.empty() && l.view != view) return false;
    return l.entry.empty() || !shows || shows(l.entry);
}

// A label as live text over a picture: a dot at the spot (x, y as per cent), a line, and the text where it floats.
std::string labelHtml(const worldmaps::Label& l, double xPct, double yPct, const Callbacks& cb) {
    const double len = std::hypot(l.dx, l.dy), ang = std::atan2(l.dy, l.dx) * 180.0 / kPi;
    const std::string href = !l.entry.empty() && cb.pageOf ? cb.pageOf(l.entry) : std::string();
    std::string h = href.empty() ? "<span class=\"wl\"" : "<a class=\"wl\" href=\"" + esc(href) + "\"";
    h += " style=\"left:" + num(xPct) + "%;top:" + num(yPct) + "%\"><i></i><s style=\"width:" + num(len, 1) + "px;transform:rotate(" + num(ang, 1) + "deg)\"></s><b style=\"left:" +
         num(l.dx, 1) + "px;top:" + num(l.dy, 1) + "px\">" + esc(l.text.empty() ? std::string("Label") : l.text) + "</b>";
    return h + (href.empty() ? "</span>" : "</a>");
}

const char* kCss = R"CSS(<style>
.wmap{margin:0 0 40px}.wmap h2{margin:0 0 10px}
.wtabs{display:flex;gap:8px;flex-wrap:wrap;margin:0 0 12px}.wtabs button{font:inherit;border:1px solid var(--rule,#ccd);background:var(--card,#fff);color:inherit;border-radius:999px;padding:5px 14px;cursor:pointer}
.wtabs button.on{background:var(--accent,#c0392b);color:#fff;border-color:transparent}
.wstage{position:relative;width:100%;background:#8884;border-radius:12px;overflow:hidden}.wstage img{position:absolute;display:block}
.wlayers{display:flex;gap:6px 18px;flex-wrap:wrap;margin:10px 0 0;font-size:14px}
.wl{position:absolute;width:0;height:0;text-decoration:none;color:#1d2330}
.wl i{position:absolute;left:-6px;top:-6px;width:12px;height:12px;border-radius:50%;background:var(--accent,#c0392b);border:2px solid #fff;box-shadow:0 1px 4px #0006}
.wl s{position:absolute;left:0;top:0;height:0;border-top:1.5px solid #1d2330;transform-origin:0 0;filter:drop-shadow(0 0 2px #fff)}
.wl b{position:absolute;transform:translate(-50%,-50%);white-space:nowrap;background:#fffffff2;color:#1d2330;border-radius:8px;padding:2px 9px;font:600 13px/1.5 system-ui,sans-serif;box-shadow:0 1px 4px #0004}
a.wl:hover b{background:#fff;outline:2px solid var(--accent,#c0392b)}
</style>)CSS";

const char* kJs = R"JS(<script>(function(){
document.querySelectorAll('.wmap').forEach(function(m){
  var tabs=m.querySelectorAll('.wtabs button'),views=m.querySelectorAll('.wview');
  tabs.forEach(function(t,i){t.addEventListener('click',function(){tabs.forEach(function(x,j){x.classList.toggle('on',i===j)});views.forEach(function(v,j){v.hidden=i!==j})})});
  m.querySelectorAll('.wlayers input').forEach(function(c){c.addEventListener('change',function(){
    c.closest('.wview').querySelectorAll('[data-p="'+c.dataset.p+'"]').forEach(function(e){e.style.display=c.checked?'':'none'})})});
});
})();</script>)JS";
}  // namespace

Page buildPage(const Library& lib, const Id& world, const Id& book, const Callbacks& cb) {
    Page page;
    const std::vector<worldmaps::Map> maps = worldmaps::load(lib, worldmaps::scopeOf(world, book));
    if (maps.empty()) return page;
    std::string body = "<h1>Maps</h1>";
    for (const worldmaps::Map& m : maps) {
        if (!m.realm.empty() && cb.shows && !cb.shows(m.realm)) continue;   // a realm not yet met
        const std::vector<std::string> viewIds = m.views.empty() ? std::vector<std::string>{std::string()} : [&] {
            std::vector<std::string> v;
            for (const auto& x : m.views) v.push_back(x.id);
            return v;
        }();
        std::string sec = "<section class=\"wmap\" id=\"m-" + esc(m.id) + "\"><h2>" + esc(m.name) + "</h2>";
        if (m.views.size() > 1) {
            sec += "<div class=\"wtabs\">";
            for (size_t i = 0; i < m.views.size(); ++i) sec += std::string("<button type=\"button\"") + (i == 0 ? " class=\"on\"" : "") + ">" + esc(m.views[i].name) + "</button>";
            sec += "</div>";
        }
        bool any = false;
        for (size_t vi = 0; vi < viewIds.size(); ++vi) {
            const std::string& view = viewIds[vi];
            std::string v = std::string("<div class=\"wview\"") + (vi == 0 ? "" : " hidden") + ">";
            {
                const worldmaps::Rect bb = worldmaps::bounds(m, view);
                if (bb.empty()) continue;
                v += "<div class=\"wstage\" style=\"aspect-ratio:" + num(bb.w, 3) + "/" + num(bb.h, 3) + "\">";
                for (const worldmaps::DrawItem& it : worldmaps::drawList(maps, m, view, 64)) {
                    const std::string src = cb.picture ? cb.picture(it.blob) : std::string();
                    if (src.empty()) continue;
                    v += "<img data-p=\"" + esc(it.pieceId) + "\" src=\"" + esc(src) + "\" alt=\"\" loading=\"lazy\" style=\"left:" + num((it.rect.x - bb.x) / bb.w * 100, 3) + "%;top:" + num((it.rect.y - bb.y) / bb.h * 100, 3) +
                         "%;width:" + num(it.rect.w / bb.w * 100, 3) + "%;height:" + num(it.rect.h / bb.h * 100, 3) + "%" + (it.alpha < 0.999 ? ";opacity:" + num(it.alpha, 2) : "") + "\">";
                }
                for (const worldmaps::Label& l : m.labels)
                    if (labelShown(l, view, cb.shows)) v += labelHtml(l, (l.x - bb.x) / bb.w * 100, (l.y - bb.y) / bb.h * 100, cb);
                v += "</div>";
                std::string layers;
                for (const worldmaps::Piece* p : worldmaps::layersShown(m, view))
                    layers += "<label><input type=\"checkbox\" data-p=\"" + esc(p->id) + "\" checked> " + esc(p->name.empty() ? std::string("Layer") : p->name) + "</label>";
                if (!layers.empty()) v += "<div class=\"wlayers\">" + layers + "</div>";
            }
            v += "</div>";
            sec += v;
            any = true;
        }
        if (!any) continue;
        body += sec + "</section>";
        ++page.maps;
    }
    if (page.maps) page.html = std::string(kCss) + body + kJs;
    return page;
}

std::vector<Figure> figures(const Library& lib, const Id& world, const Id& book, const std::function<bool(const Id&)>& shows) {
    std::vector<Figure> out;
    const std::vector<worldmaps::Map> maps = worldmaps::load(lib, worldmaps::scopeOf(world, book));
    auto load = [&](const std::string& blob) { return loadBlob(lib, blob); };
    for (const worldmaps::Map& m : maps) {
        if (!m.realm.empty() && shows && !shows(m.realm)) continue;
        const std::vector<std::string> viewIds = m.views.empty() ? std::vector<std::string>{std::string()} : [&] {
            std::vector<std::string> v;
            for (const auto& x : m.views) v.push_back(x.id);
            return v;
        }();
        for (size_t vi = 0; vi < viewIds.size(); ++vi) {
            const std::string& view = viewIds[vi];
            const std::string viewName = m.views.empty() ? std::string() : m.views[vi].name;
            const std::string title = m.name + (viewName.empty() ? std::string() : " \xC2\xB7 " + viewName);
            // The labels this picture shows, numbered in the map's order.
            std::vector<const worldmaps::Label*> shown;
            for (const auto& l : m.labels) if (labelShown(l, view, shows)) shown.push_back(&l);
            auto legendFor = [&](const std::vector<int>& used) {
                std::vector<std::string> lg;
                for (int i : used) lg.push_back(std::to_string(i + 1) + "  " + (shown[(size_t)i]->text.empty() ? std::string("Label") : shown[(size_t)i]->text));
                return lg;
            };
            {
                globe::Image flat = globe::flatten(maps, m, view, 64, 1600, load);
                if (flat.empty()) continue;
                const worldmaps::Rect bb = worldmaps::bounds(m, view);
                std::vector<int> used;
                for (size_t i = 0; i < shown.size(); ++i) {
                    globe::drawMarker(flat, (shown[i]->x - bb.x) / bb.w * flat.w, (shown[i]->y - bb.y) / bb.h * flat.h, (int)i + 1, std::max(9.0, flat.w / 90.0));
                    used.push_back((int)i);
                }
                out.push_back({title, globe::encodePng(flat), legendFor(used)});
            }
        }
    }
    return out;
}

}  // namespace studio::mapsite
