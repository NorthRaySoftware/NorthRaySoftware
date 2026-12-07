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
std::string jsonStr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else if (c == '<') o += "\\u003c";   // never ends the script
        else o += (char)c;
    }
    return o + "\"";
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

struct Side { const char* name; double lon, lat; };
const Side kSides[6] = {{"Front", 0, 0}, {"Back", 180, 0}, {"West", -90, 0}, {"East", 90, 0}, {"North pole", 0, 90}, {"South pole", 0, -90}};

globe::Look lookFor(const worldmaps::Map& m, double lon, double lat) {
    globe::Look look;
    look.lon = lon; look.lat = lat; look.tilt = m.tilt; look.north = m.north;
    std::uint8_t rgb[3];
    if (globe::parseColour(m.baseColour, rgb)) { look.base[0] = rgb[0]; look.base[1] = rgb[1]; look.base[2] = rgb[2]; }
    return look;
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
.shots{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:14px}.shots figure{margin:0}
.shot{position:relative;aspect-ratio:1;border-radius:12px;overflow:hidden}.shot img{width:100%;height:100%;display:block}
.shots figcaption{text-align:center;font-size:13px;color:var(--muted,#667);margin-top:4px}
.gturn{position:relative;max-width:560px;margin:0 auto 18px;aspect-ratio:1;touch-action:none;cursor:grab}.gturn canvas{width:100%;height:100%;display:block}
.gturn .hint{position:absolute;left:0;right:0;bottom:2px;text-align:center;font-size:12px;color:var(--muted,#667);margin:0;pointer-events:none}
</style>)CSS";

const char* kJs = R"JS(<script>(function(){
document.querySelectorAll('.wmap').forEach(function(m){
  var tabs=m.querySelectorAll('.wtabs button'),views=m.querySelectorAll('.wview');
  tabs.forEach(function(t,i){t.addEventListener('click',function(){tabs.forEach(function(x,j){x.classList.toggle('on',i===j)});views.forEach(function(v,j){v.hidden=i!==j})})});
  m.querySelectorAll('.wlayers input').forEach(function(c){c.addEventListener('change',function(){
    c.closest('.wview').querySelectorAll('[data-p="'+c.dataset.p+'"]').forEach(function(e){e.style.display=c.checked?'':'none'})})});
});
var R=Math.PI/180;
document.querySelectorAll('.gturn').forEach(function(box){
  var img=new Image();
  img.onerror=function(){box.remove()};
  img.onload=function(){try{
    var c=document.createElement('canvas');c.width=img.width;c.height=img.height;var cx=c.getContext('2d');cx.drawImage(img,0,0);
    var tex=cx.getImageData(0,0,c.width,c.height);go(tex);}catch(e){box.remove()}};
  img.src=box.dataset.tex;
  function go(tex){
    var cv=box.querySelector('canvas'),g=cv.getContext('2d'),N=cv.width,K=.95,lon=0,lat=15,north=+box.dataset.north||0,tilt=+box.dataset.tilt||0;
    var b=(box.dataset.base||'#8a8f98').replace('#','');var base=[parseInt(b.substr(0,2),16),parseInt(b.substr(2,2),16),parseInt(b.substr(4,2),16)];
    var labels=JSON.parse(box.dataset.labels||'[]'),els=labels.map(function(l){var e=document.createElement(l.u?'a':'span');e.className='wl';if(l.u)e.href=l.u;
      e.innerHTML='<i></i><s></s><b></b>';e.querySelector('b').textContent=l.t;e.querySelector('b').style.left=l.dx+'px';e.querySelector('b').style.top=l.dy+'px';
      var s=e.querySelector('s');s.style.width=Math.hypot(l.dx,l.dy)+'px';s.style.transform='rotate('+Math.atan2(l.dy,l.dx)/R+'deg)';box.appendChild(e);return e});
    var W=tex.width,H=tex.height,td=tex.data;
    function draw(){
      var out=g.createImageData(N,N),d=out.data,r=north*R,cr=Math.cos(r),sr=Math.sin(r),phi=(lat+tilt)*R,cp=Math.cos(phi),sp=Math.sin(phi);
      for(var y=0;y<N;y++)for(var x=0;x<N;x++){
        var X=((x+.5)/N*2-1)/K,Y=(1-(y+.5)/N*2)/K,xr=X*cr-Y*sr,yr=X*sr+Y*cr,d2=xr*xr+yr*yr;if(d2>1)continue;
        var z=Math.sqrt(1-d2),y2=yr*cp+z*sp,z2=-yr*sp+z*cp,la=Math.asin(Math.max(-1,Math.min(1,y2))),lo=Math.atan2(xr,z2)+lon*R;
        var u=lo/(2*Math.PI)+.5;u-=Math.floor(u);var v=.5-la/Math.PI;
        var tx=Math.min(W-1,Math.floor(u*W)),ty=Math.min(H-1,Math.max(0,Math.floor(v*H))),ti=(ty*W+tx)*4,a=td[ti+3]/255,sh=.6+.4*z,o=(y*N+x)*4;
        d[o]=(td[ti]*a+base[0]*(1-a))*sh;d[o+1]=(td[ti+1]*a+base[1]*(1-a))*sh;d[o+2]=(td[ti+2]*a+base[2]*(1-a))*sh;d[o+3]=255;}
      g.putImageData(out,0,0);
      labels.forEach(function(l,i){var la=l.lat*R,dl=(l.lon-lon)*R,X=Math.cos(la)*Math.sin(dl),Y=Math.sin(la),Z=Math.cos(la)*Math.cos(dl),
        yr=Y*cp-Z*sp,zr=Y*sp+Z*cp;if(zr<=0){els[i].style.display='none';return}
        var rr=north*R,sx=X*Math.cos(rr)+yr*Math.sin(rr),sy=-X*Math.sin(rr)+yr*Math.cos(rr);
        els[i].style.display='';els[i].style.left=((sx*K+1)/2*100)+'%';els[i].style.top=((1-sy*K)/2*100)+'%';});
    }
    var drag=null;
    box.addEventListener('pointerdown',function(e){if(e.target.closest&&e.target.closest('a'))return;drag={x:e.clientX,y:e.clientY,lon:lon,lat:lat};box.setPointerCapture(e.pointerId);box.style.cursor='grabbing'});
    box.addEventListener('pointermove',function(e){if(!drag)return;var k=57.3/(box.clientWidth/2*K);lon=drag.lon-(e.clientX-drag.x)*k;lat=Math.max(-90,Math.min(90,drag.lat+(e.clientY-drag.y)*k));draw()});
    box.addEventListener('pointerup',function(){drag=null;box.style.cursor=''});
    draw();
  }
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
            if (m.shape != "sphere") {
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
            } else {
                if (worldmaps::bounds(m, view).empty() && m.baseTexture.empty() && m.baseColour.empty()) continue;
                auto load = [&](const std::string& blob) { return loadBlob(lib, blob); };
                const std::string tag = "images/map-" + m.id + "-" + std::to_string(vi);
                // The texture, for the globe that turns; the shots, for everything else.
                const globe::Image tex = globe::composeTexture(maps, m, view, 64, 2048, load);
                const bool texOk = cb.write && cb.write(tag + "-tex.png", globe::encodePng(tex));
                std::string lj = "[";
                for (const worldmaps::Label& l : m.labels) {
                    double lon, lat;
                    if (!labelShown(l, view, cb.shows) || !globe::labelLonLat(m, view, l, lon, lat)) continue;
                    if (lj.size() > 1) lj += ",";
                    lj += "{\"t\":" + jsonStr(l.text) + ",\"lon\":" + num(lon, 3) + ",\"lat\":" + num(lat, 3) + ",\"dx\":" + num(l.dx, 1) + ",\"dy\":" + num(l.dy, 1) + ",\"u\":" +
                          jsonStr(!l.entry.empty() && cb.pageOf ? cb.pageOf(l.entry) : std::string()) + "}";
                }
                lj += "]";
                const std::string hex = m.baseColour.empty() ? std::string("#8a8f98") : m.baseColour;
                if (texOk)
                    v += "<div class=\"gturn\" data-tex=\"" + esc(tag + "-tex.png") + "\" data-north=\"" + num(m.north, 1) + "\" data-tilt=\"" + num(m.tilt, 1) + "\" data-base=\"" + esc(hex) + "\" data-labels='" +
                         [&] { std::string s; for (char c : lj) { if (c == '\'') s += "&#39;"; else if (c == '&') s += "&amp;"; else s += c; } return s; }() +
                         "'><canvas width=\"560\" height=\"560\"></canvas><p class=\"hint\">Drag to turn the globe</p></div>";
                v += "<div class=\"shots\">";
                for (int si = 0; si < 6; ++si) {
                    const globe::Look look = lookFor(m, kSides[si].lon, kSides[si].lat);
                    const globe::Image shot = globe::render(tex, look, 800, 0.95);
                    const std::string rel = tag + "-" + std::to_string(si) + ".png";
                    if (!cb.write || !cb.write(rel, globe::encodePng(shot))) continue;
                    v += "<figure><div class=\"shot\"><img src=\"" + esc(rel) + "\" alt=\"" + esc(m.name) + ", " + kSides[si].name + "\" loading=\"lazy\">";
                    for (const worldmaps::Label& l : m.labels) {
                        double lon, lat, ux, uy;
                        if (!labelShown(l, view, cb.shows) || !globe::labelLonLat(m, view, l, lon, lat) || !globe::project(look, lon, lat, ux, uy)) continue;
                        v += labelHtml(l, (ux * 0.95 + 1) / 2 * 100, (1 - uy * 0.95) / 2 * 100, cb);
                    }
                    v += std::string("</div><figcaption>") + kSides[si].name + "</figcaption></figure>";
                }
                v += "</div>";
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
            if (m.shape != "sphere") {
                globe::Image flat = globe::flatten(maps, m, view, 64, 1600, load);
                if (flat.empty()) continue;
                const worldmaps::Rect bb = worldmaps::bounds(m, view);
                std::vector<int> used;
                for (size_t i = 0; i < shown.size(); ++i) {
                    globe::drawMarker(flat, (shown[i]->x - bb.x) / bb.w * flat.w, (shown[i]->y - bb.y) / bb.h * flat.h, (int)i + 1, std::max(9.0, flat.w / 90.0));
                    used.push_back((int)i);
                }
                out.push_back({title, globe::encodePng(flat), legendFor(used)});
            } else {
                if (worldmaps::bounds(m, view).empty() && m.baseTexture.empty() && m.baseColour.empty()) continue;
                const globe::Image tex = globe::composeTexture(maps, m, view, 64, 2048, load);
                for (int si = 0; si < 6; ++si) {
                    const globe::Look look = lookFor(m, kSides[si].lon, kSides[si].lat);
                    globe::Image shot = globe::render(tex, look, 900, 0.95);
                    std::vector<int> used;
                    for (size_t i = 0; i < shown.size(); ++i) {
                        double lon, lat, ux, uy;
                        if (!globe::labelLonLat(m, view, *shown[i], lon, lat) || !globe::project(look, lon, lat, ux, uy)) continue;
                        globe::drawMarker(shot, (ux * 0.95 + 1) / 2 * shot.w, (1 - uy * 0.95) / 2 * shot.h, (int)i + 1, 11);
                        used.push_back((int)i);
                    }
                    out.push_back({title + " \xC2\xB7 " + kSides[si].name, globe::encodePng(shot), legendFor(used)});
                }
            }
        }
    }
    return out;
}

}  // namespace studio::mapsite
