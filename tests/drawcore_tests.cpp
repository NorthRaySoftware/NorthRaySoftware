// NorthRay Drawing's core: tiles shared with the history, shapes, brushes, map brushes, selections, blend modes, masks,
// undo, text from a font, the .nrdraw file and the timelapse GIF.
#include "draw/draw.hpp"

#include <cmath>
#include <cstdio>
#include <string>

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

using namespace draw;

static const std::string kFont = std::string(CJ_SOURCE_DIR) + "/apps/studio/fonts/crimson-text/CrimsonText-Regular.ttf";

static Rgba px(const Document& d, int x, int y) { return sample(d, x, y); }
static const std::uint8_t* raw(const Layer& l, int x, int y) { return l.pixels.at(x, y); }
static int coveredCount(const Coverage& c) { int n = 0; for (auto v : c.a) n += v > 127; return n; }
static int alphaSum(const Layer& l, const IRect& r) {
    int n = 0;
    for (int y = r.y0; y < r.y1; ++y) for (int x = r.x0; x < r.x1; ++x) { auto p = l.pixels.at(x, y); n += p ? p[3] : 0; }
    return n;
}

static void testBasics() {
    CHECK(hex(hex("#1A2B3C")) == "#1A2B3C");
    CHECK(hex("#11223344").a == 0x44);
    CHECK(hex("nonsense") == (Rgba{0, 0, 0, 255}));
    CHECK((IRect{0, 0, 10, 10}.intersect({5, 5, 20, 20}).w() == 5));
    CHECK((IRect{0, 0, 10, 10}.intersect({20, 20, 30, 30}).empty()));
    CHECK((IRect{}.unite({1, 2, 3, 4}).x0 == 1));
}

static void testTiles() {
    Pixels a;
    a.resize(200, 130, 0);
    CHECK(a.tw == 4 && a.th == 3);
    CHECK(a.at(10, 10) == nullptr);
    a.editPixel(10, 10)[3] = 200;
    Pixels b = a;   // shares tiles
    CHECK(b.tileAt(0, 0) == a.tileAt(0, 0));
    b.editPixel(11, 10)[3] = 50;   // copy on write
    CHECK(b.tileAt(0, 0) != a.tileAt(0, 0));
    CHECK(a.at(11, 10) == nullptr || a.at(11, 10)[3] == 0);
    CHECK(b.at(10, 10)[3] == 200);
    CHECK(a.tileAt(1, 0) == nullptr);   // untouched tiles cost nothing
    // read and write a rectangle across tiles
    std::vector<std::uint8_t> buf;
    b.read({5, 5, 75, 20}, buf);
    CHECK(buf.size() == 70u * 15 * 4);
    CHECK(buf[((10 - 5) * 70 + (10 - 5)) * 4 + 3] == 200);
    Pixels c;
    c.resize(200, 130, 0);
    c.write({5, 5, 75, 20}, buf.data());
    CHECK(c.at(10, 10)[3] == 200);
    CHECK(c.tileAt(2, 2) == nullptr);
    // blank tiles are dropped again
    a.editPixel(150, 100)[3] = 0;
    a.compact();
    CHECK(a.tileAt(2, 1) == nullptr);
    Mask m;
    m.resize(70, 70, 255);
    CHECK(m.at(3, 3) == nullptr && m.blank == 255);
    *m.editPixel(3, 3) = 0;
    CHECK(*m.at(4, 4) == 255);
}

static void testCoverage() {
    const IRect clip{0, 0, 100, 100};
    Coverage c = fill({rectPolygon(10, 10, 20, 20)}, clip);
    CHECK(c.at(15, 15) == 255);
    CHECK(c.at(9, 15) == 0 && c.at(20, 15) == 0);
    CHECK(coveredCount(c) == 100);
    Coverage half = fill({rectPolygon(10.5f, 10, 20, 20)}, clip);
    CHECK(std::abs(half.at(10, 15) - 128) <= 2);
    // a circle's area
    Coverage e = fill({ellipsePolygon(50, 50, 20, 20)}, clip);
    double area = 0;
    for (auto v : e.a) area += v / 255.0;
    CHECK(std::abs(area - 3.14159 * 400) < 20);
    // a hole (the other way round) is left empty
    Coverage ring = fill({ellipsePolygon(50, 50, 30, 30), reversed(ellipsePolygon(50, 50, 15, 15))}, clip);
    CHECK(ring.at(50, 50) == 0 && ring.at(50, 25) == 255);
    // clipped to the canvas
    Coverage big = fill({rectPolygon(-50, -50, 500, 500)}, clip);
    CHECK(big.box.x0 == 0 && big.box.x1 == 100 && big.at(99, 99) == 255);
    // a stroke's outline: as wide as asked, solid along its length
    Coverage s = fill(strokeOutline({{10, 50, 1}, {90, 50, 1}, {90, 90, 1}}, 8), clip);
    CHECK(s.at(50, 50) == 255 && s.at(50, 53) > 200 && s.at(50, 56) == 0);
    CHECK(s.at(90, 70) == 255);
    // pressure narrows it
    Coverage thin = fill(strokeOutline({{10, 20, 0.25f}, {90, 20, 0.25f}}, 16, true), clip);
    CHECK(thin.at(50, 20) == 255 && thin.at(50, 24) < 60);
    // a halo grows it
    Coverage d = dilate(c, 3, clip);
    CHECK(d.at(8, 15) == 255 && d.at(6, 15) == 0 && d.at(7, 15) == 255);
    CHECK(signedArea(rectPolygon(0, 0, 10, 10)) == -signedArea(reversed(rectPolygon(0, 0, 10, 10))));
}

static void testPaintAndComposite() {
    Document d = newDocument(100, 80);
    CHECK(d.layers.size() == 1 && d.layers[0].kind == Layer::Kind::Raster);
    CHECK(px(d, 5, 5) == (Rgba{255, 255, 255, 255}));   // the paper
    Layer& l = d.layers[0];
    paint(l.pixels, fill({rectPolygon(10, 10, 30, 30)}, {0, 0, 100, 80}), {255, 0, 0, 255}, 1, PaintMode::Normal);
    CHECK(px(d, 20, 20) == (Rgba{255, 0, 0, 255}));
    CHECK(raw(l, 20, 20)[0] == 255 && raw(l, 5, 5)[3] == 0);
    CHECK(l.pixels.tileAt(1, 0) == nullptr);
    // half opacity over white
    paint(l.pixels, fill({rectPolygon(40, 10, 60, 30)}, {0, 0, 100, 80}), {0, 0, 255, 255}, 0.5f, PaintMode::Normal);
    Rgba c = px(d, 50, 20);
    CHECK(std::abs(c.r - 127) <= 2 && c.b == 255);
    // erase
    paint(l.pixels, fill({rectPolygon(10, 10, 20, 30)}, {0, 0, 100, 80}), {0, 0, 0, 255}, 1, PaintMode::Erase);
    CHECK(px(d, 15, 20) == (Rgba{255, 255, 255, 255}));
    // alpha lock recolours without spreading
    paint(l.pixels, fill({rectPolygon(0, 0, 100, 80)}, {0, 0, 100, 80}), {0, 255, 0, 255}, 1, PaintMode::Normal, nullptr, true);
    CHECK(px(d, 25, 20) == (Rgba{0, 255, 0, 255}));
    CHECK(px(d, 5, 5) == (Rgba{255, 255, 255, 255}));

    // blend modes: red multiplied over a grey layer
    Document b = newDocument(10, 10, {255, 255, 255, 255});
    paint(b.layers[0].pixels, fill({rectPolygon(0, 0, 10, 10)}, {0, 0, 10, 10}), {128, 128, 128, 255}, 1, PaintMode::Normal);
    Layer& top = addLayer(b, Layer::Kind::Raster, "Top");
    paint(top.pixels, fill({rectPolygon(0, 0, 10, 10)}, {0, 0, 10, 10}), {255, 0, 0, 255}, 1, PaintMode::Normal);
    top.blend = Blend::Multiply;
    c = px(b, 5, 5);
    CHECK(std::abs(c.r - 128) <= 1 && c.g == 0);
    b.layers[1].blend = Blend::Screen;
    c = px(b, 5, 5);
    CHECK(c.r == 255 && std::abs(c.g - 128) <= 1);
    b.layers[1].blend = Blend::Normal;
    b.layers[1].opacity = 0.5f;
    c = px(b, 5, 5);
    CHECK(std::abs(c.r - 191) <= 2 && std::abs(c.g - 64) <= 2);
    b.layers[1].visible = false;
    CHECK(std::abs(px(b, 5, 5).r - 128) <= 1);
    CHECK(blendFromKey(blendKey(Blend::SoftLight)) == Blend::SoftLight);
    CHECK(blendModes().size() == 9);

    // a mask hides part of a layer
    b.layers[1].visible = true;
    b.layers[1].opacity = 1;
    b.layers[1].hasMask = true;
    paintMask(b.layers[1].mask, fill({rectPolygon(0, 0, 5, 10)}, {0, 0, 10, 10}), 0, 1);
    CHECK(std::abs(px(b, 2, 5).r - 128) <= 1);    // hidden: the grey shows
    CHECK(px(b, 7, 5) == (Rgba{255, 0, 0, 255}));
    b.layers[1].maskOn = false;
    CHECK(px(b, 2, 5) == (Rgba{255, 0, 0, 255}));
    b.layers[1].maskOn = true;
    // merging down keeps the look
    const Rgba before2 = px(b, 2, 5), before7 = px(b, 7, 5);
    CHECK(mergeDown(b, 1));
    CHECK(b.layers.size() == 1);
    CHECK(px(b, 2, 5) == before2 && px(b, 7, 5) == before7);

    // transparent paper composites to transparent
    Document t = newDocument(4, 4, {0, 0, 0, 0});
    CHECK(px(t, 1, 1).a == 0);
}

static void testStrokes() {
    Document d = newDocument(200, 100);
    Layer& l = d.layers[0];
    Brush b = presetFor(Brush::Kind::Pen);
    b.size = 10;
    b.smoothing = 0;
    b.opacity = 0.5f;
    b.pressureSize = false;
    {
        Stroke s(b, {0, 0, 0, 255}, l.pixels, nullptr, false);
        // Back and forth over the same place within one stroke: it doesn't build up past its opacity.
        for (int i = 0; i < 4; ++i) {
            for (int x = 20; x <= 180; x += 3) s.add({(float)x, 50, 1}, &l.pixels, nullptr);
            for (int x = 180; x >= 20; x -= 3) s.add({(float)x, 50, 1}, &l.pixels, nullptr);
        }
        s.finish(&l.pixels, nullptr);
    }
    CHECK(std::abs(raw(l, 100, 50)[3] - 128) <= 3);
    CHECK(raw(l, 100, 60) == nullptr || raw(l, 100, 60)[3] == 0);
    // a second stroke does build on the first
    {
        Stroke s(b, {0, 0, 0, 255}, l.pixels, nullptr, false);
        for (int x = 20; x <= 180; x += 3) s.add({(float)x, 50, 1}, &l.pixels, nullptr);
        s.finish(&l.pixels, nullptr);
    }
    CHECK(raw(l, 100, 50)[3] > 180);
    // pressure: lighter pressure, a thinner line
    Document p = newDocument(200, 100);
    Brush pb = presetFor(Brush::Kind::Pen);
    pb.size = 20;
    pb.smoothing = 0;
    {
        Stroke s(pb, {0, 0, 0, 255}, p.layers[0].pixels, nullptr, false);
        for (int x = 10; x <= 90; x += 2) s.add({(float)x, 50, 1.0f}, &p.layers[0].pixels, nullptr);
        s.finish(&p.layers[0].pixels, nullptr);
    }
    {
        Stroke s(pb, {0, 0, 0, 255}, p.layers[0].pixels, nullptr, false);
        for (int x = 110; x <= 190; x += 2) s.add({(float)x, 50, 0.2f}, &p.layers[0].pixels, nullptr);
        s.finish(&p.layers[0].pixels, nullptr);
    }
    const int heavy = alphaSum(p.layers[0], {40, 30, 60, 70}), light = alphaSum(p.layers[0], {140, 30, 160, 70});
    CHECK(heavy > light * 2);
    // erasing
    Brush e = pb;
    e.erase = true;
    e.size = 30;   // wider than the line, so its soft edge goes too
    {
        Stroke s(e, {0, 0, 0, 255}, p.layers[0].pixels, nullptr, false);
        for (int x = 10; x <= 90; x += 2) s.add({(float)x, 50, 1.0f}, &p.layers[0].pixels, nullptr);
        s.finish(&p.layers[0].pixels, nullptr);
    }
    CHECK(alphaSum(p.layers[0], {40, 30, 60, 70}) == 0);
    // smoothing lags, then catches up at the end
    Document q = newDocument(200, 100);
    Brush sm = pb;
    sm.smoothing = 0.9f;
    {
        Stroke s(sm, {0, 0, 0, 255}, q.layers[0].pixels, nullptr, false);
        s.add({10, 50, 1}, &q.layers[0].pixels, nullptr);
        s.add({150, 50, 1}, &q.layers[0].pixels, nullptr);
        CHECK(s.path().back().x < 150);
        s.finish(&q.layers[0].pixels, nullptr);
    }
    CHECK(raw(q.layers[0], 148, 50) != nullptr);
    // the airbrush builds up while held
    Document a = newDocument(100, 100);
    Brush ab = presetFor(Brush::Kind::Airbrush);
    ab.opacity = 1;
    {
        Stroke s(ab, {0, 0, 0, 255}, a.layers[0].pixels, nullptr, false);
        s.add({50, 50, 1}, &a.layers[0].pixels, nullptr);
        const int once = raw(a.layers[0], 50, 50)[3];
        for (int i = 0; i < 6; ++i) s.add({50, 50.2f, 1}, &a.layers[0].pixels, nullptr);
        for (int i = 0; i < 6; ++i) s.add({50.4f, 50, 1}, &a.layers[0].pixels, nullptr);
        s.finish(&a.layers[0].pixels, nullptr);
        CHECK(raw(a.layers[0], 50, 50)[3] > once);
    }
    // painting a mask
    Document m = newDocument(60, 60);
    m.layers[0].hasMask = true;
    {
        Brush mb = presetFor(Brush::Kind::Pen);
        mb.size = 10;
        mb.smoothing = 0;
        Stroke s(mb, (std::uint8_t)0, m.layers[0].mask, nullptr);
        for (int x = 5; x <= 55; x += 2) s.add({(float)x, 30, 1}, nullptr, &m.layers[0].mask);
        s.finish(nullptr, &m.layers[0].mask);
    }
    CHECK(*m.layers[0].mask.at(30, 30) < 10);
    CHECK(m.layers[0].mask.at(30, 5) == nullptr || *m.layers[0].mask.at(30, 5) == 255);
    for (auto k : {Brush::Kind::Pen, Brush::Kind::Forest, Brush::Kind::Road}) CHECK(brushFromKey(brushKey(k)) == k);
    CHECK(isMapBrush(Brush::Kind::Coast) && !isMapBrush(Brush::Kind::Marker));
}

static void testMapBrushes() {
    std::vector<Pt> path;
    for (int x = 20; x <= 380; x += 4) path.push_back({(float)x, 150 + 20 * std::sin(x / 40.0f), 1});
    for (auto k : {Brush::Kind::Coast, Brush::Kind::River, Brush::Kind::Mountains, Brush::Kind::Hills, Brush::Kind::Forest, Brush::Kind::Road}) {
        Brush b = presetFor(k);
        b.ripples = 1;
        const auto parts = mapBrushParts(b, path);
        CHECK(!parts.empty());
        // The same stroke, the same shapes.
        const auto again = mapBrushParts(b, path);
        CHECK(again.size() == parts.size());
        CHECK(again[0].polys.size() == parts[0].polys.size() && again[0].polys[0][0].x == parts[0].polys[0][0].x);
        Document d = newDocument(400, 300);
        Stroke s(b, {40, 30, 20, 255}, d.layers[0].pixels, nullptr, false);
        for (const Pt& p : path) s.add(p, &d.layers[0].pixels, nullptr);
        CHECK(alphaSum(d.layers[0], {0, 0, 400, 300}) == 0);   // nothing until the stroke ends
        const IRect r = s.finish(&d.layers[0].pixels, nullptr);
        CHECK(!r.empty());
        CHECK(alphaSum(d.layers[0], {0, 0, 400, 300}) > 1000);
        bool paper = false;
        for (const auto& part : parts) paper = paper || part.paperFill;
        CHECK(paper == (k == Brush::Kind::Mountains || k == Brush::Kind::Hills || k == Brush::Kind::Forest));
    }
    // coast ripples add water lines
    Brush c = presetFor(Brush::Kind::Coast);
    c.ripples = 0;
    const std::size_t plain = mapBrushParts(c, path).size();
    c.ripples = -1;
    CHECK(mapBrushParts(c, path).size() == plain + 2);
    // the river widens from source to mouth
    Document r = newDocument(400, 300);
    Brush rb = presetFor(Brush::Kind::River);
    rb.size = 40;
    Stroke s(rb, {30, 80, 160, 255}, r.layers[0].pixels, nullptr, false);
    for (int x = 20; x <= 380; x += 4) s.add({(float)x, 150, 1}, &r.layers[0].pixels, nullptr);
    s.finish(&r.layers[0].pixels, nullptr);
    int startW = 0, endW = 0;
    for (int y = 100; y < 200; ++y) {
        auto a = r.layers[0].pixels.at(60, y), e = r.layers[0].pixels.at(340, y);
        startW += a && a[3] > 127;
        endW += e && e[3] > 127;
    }
    CHECK(endW > startW * 2);
}

static void testSelections() {
    Document d = newDocument(100, 100);
    CHECK(!d.hasSelection);
    select(d, fill({rectPolygon(20, 20, 40, 40)}, {0, 0, 100, 100}), SelectOp::Replace);
    CHECK(d.hasSelection);
    const IRect b = selectionBounds(d);
    CHECK(b.x0 == 20 && b.x1 == 40 && b.y0 == 20 && b.y1 == 40);
    select(d, fill({rectPolygon(60, 60, 70, 70)}, {0, 0, 100, 100}), SelectOp::Add);
    CHECK(selectionBounds(d).x1 == 70);
    select(d, fill({rectPolygon(60, 60, 70, 70)}, {0, 0, 100, 100}), SelectOp::Subtract);
    CHECK(selectionBounds(d).x1 == 40);
    // painting stays inside
    fillSelection(d, 0, {0, 0, 0, 255});
    CHECK(px(d, 30, 30) == (Rgba{0, 0, 0, 255}));
    CHECK(px(d, 50, 50) == (Rgba{255, 255, 255, 255}));
    Brush br = presetFor(Brush::Kind::Pen);
    br.size = 20;
    br.smoothing = 0;
    {
        Stroke s(br, {255, 0, 0, 255}, d.layers[0].pixels, &d.selection, false);
        for (int x = 0; x <= 100; x += 2) s.add({(float)x, 30, 1}, &d.layers[0].pixels, nullptr);
        s.finish(&d.layers[0].pixels, nullptr);
    }
    CHECK(px(d, 30, 30).r == 255 && px(d, 70, 30) == (Rgba{255, 255, 255, 255}));
    // move what's selected
    moveSelection(d, 0, 30, 0);
    CHECK(px(d, 60, 30).r == 255);
    CHECK(px(d, 30, 30) == (Rgba{255, 255, 255, 255}));
    CHECK(selectionBounds(d).x0 == 50);
    // clear, invert, none
    clearSelection(d, 0);
    CHECK(px(d, 60, 30) == (Rgba{255, 255, 255, 255}));
    invertSelection(d);
    CHECK(selectionBounds(d).x0 == 0);
    selectNone(d);
    CHECK(!d.hasSelection);
    selectAll(d);
    CHECK(selectionBounds(d).x1 == 100 && selectionBounds(d).y1 == 100);
    // flood fill: inside a ring, not out of it
    Document f = newDocument(100, 100);
    paint(f.layers[0].pixels, fill(strokeOutline({{50, 20, 1}, {80, 50, 1}, {50, 80, 1}, {20, 50, 1}, {50, 20, 1}}, 4), {0, 0, 100, 100}),
          {0, 0, 0, 255}, 1, PaintMode::Normal);
    const Coverage in = floodArea(f, 0, 50, 50, 32, true);
    CHECK(in.at(50, 50) == 255 && in.at(5, 5) == 0 && in.at(50, 30) == 255);
    const Coverage out = floodArea(f, 0, 2, 2, 32, true);
    CHECK(out.at(50, 50) == 0 && out.at(95, 95) == 255);
}

static void testHistory() {
    Document d = newDocument(512, 512);
    History h;
    h.push(d, "Paint");
    paint(d.layers[0].pixels, fill({rectPolygon(10, 10, 20, 20)}, {0, 0, 512, 512}), {0, 0, 0, 255}, 1, PaintMode::Normal);
    h.push(d, "Add a layer");
    addLayer(d, Layer::Kind::Vector, "Labels");
    CHECK(d.layers.size() == 2);
    CHECK(h.undoName() == "Add a layer");
    CHECK(h.undo(d) && d.layers.size() == 1);
    CHECK(px(d, 15, 15) == (Rgba{0, 0, 0, 255}));
    CHECK(h.undo(d));
    CHECK(px(d, 15, 15) == (Rgba{255, 255, 255, 255}));
    CHECK(!h.canUndo() && h.canRedo());
    CHECK(h.redo(d) && px(d, 15, 15) == (Rgba{0, 0, 0, 255}));
    CHECK(h.redo(d) && d.layers.size() == 2);
    // A step costs only the tiles it changed, not the canvas.
    for (int i = 0; i < 200; ++i) {
        h.push(d, "Dot");
        paint(d.layers[0].pixels, fill({rectPolygon(100 + i % 50, 100, 101 + i % 50, 101)}, {0, 0, 512, 512}), {0, 0, 0, 255}, 0.1f, PaintMode::Normal);
    }
    CHECK(h.steps() == 202);
    CHECK(h.bytes(d) <= 210 * sizeof(Pixels::Tile));
    CHECK(h.bytes(d) > 0);
    // a new change clears what could be redone
    h.undo(d);
    CHECK(h.canRedo());
    h.push(d, "Other");
    CHECK(!h.canRedo());
}

static void testLayers() {
    Document d = newDocument(64, 64);
    Layer& v = addLayer(d, Layer::Kind::Vector, "Shapes");
    Shape box;
    box.kind = Shape::Kind::Rect;
    box.pts = {{10, 10, 1}, {30, 30, 1}};
    box.fill = {0, 0, 255, 255};
    box.width = 2;
    v.shapes.push_back(box);
    CHECK(px(d, 20, 20) == (Rgba{0, 0, 255, 255}));
    std::vector<VectorCache> caches;
    updateCaches(d, caches);
    CHECK(caches.size() == 1 && caches[0].pixels.at(20, 20) != nullptr);
    const std::size_t v1 = caches[0].version;
    updateCaches(d, caches);
    CHECK(caches[0].version == v1);
    d.layers[1].shapes[0].fill = {255, 0, 0, 255};
    updateCaches(d, caches);
    CHECK(caches[0].version != v1);
    CHECK(sample(d, 20, 20, &caches) == (Rgba{255, 0, 0, 255}));
    CHECK(shapeAt(d.layers[1].shapes, 20, 20, 2) == 0 && shapeAt(d.layers[1].shapes, 50, 50, 2) == -1);
    duplicateLayer(d, 1);
    CHECK(d.layers.size() == 3 && d.layers[2].name == "Shapes copy" && d.layers[2].id != d.layers[1].id);
    flattenVector(d.layers[2], d.w, d.h);
    CHECK(d.layers[2].kind == Layer::Kind::Raster && d.layers[2].pixels.at(20, 20) != nullptr);
    CHECK(layerIndex(d, d.layers[1].id) == 1 && layerById(d, 9999) == nullptr);
    // canvas size: what's drawn moves with the offset
    resizeCanvas(d, 100, 80, 10, 5);
    CHECK(d.w == 100 && d.h == 80);
    CHECK(px(d, 30, 25) == (Rgba{255, 0, 0, 255}));
    CHECK(d.layers[1].shapes[0].pts[0].x == 20);
    // a picture as a layer, fitted
    std::vector<std::uint8_t> pic(200 * 50 * 4, 255);
    for (std::size_t i = 0; i < pic.size(); i += 4) pic[i + 1] = pic[i + 2] = 0;
    Layer& pl = addPictureLayer(d, "Scan", 200, 50, pic, true);
    CHECK(pl.pixels.at(50, 40) != nullptr && pl.pixels.at(50, 40)[0] > 250);
    CHECK(pl.pixels.at(50, 10)[3] == 0);   // fitted to 100 wide: 25 tall, centred
    Document fromPic = documentFromPicture(200, 50, pic, "Scan");
    CHECK(fromPic.w == 200 && px(fromPic, 100, 25) == (Rgba{255, 0, 0, 255}));
}

static void testText() {
    const TextShape t = textShape(kFont, "Map", 40);
    CHECK(t.glyphs.size() == 3);
    CHECK(t.width > 40 && t.width < 120);
    CHECK(!t.glyphs[0].empty());
    // along a straight path: centred on it
    const auto polys = textOnPath(t, {{100, 100, 1}, {300, 100, 1}});
    const Coverage c = fill(polys, {0, 0, 400, 200});
    CHECK(coveredCount(c) > 200);
    CHECK(c.box.x0 > 140 && c.box.x1 < 260);
    CHECK(c.box.y0 < 100 && c.box.y1 > 100);
    // drawn right to left, it still reads left to right (the same place)
    const Coverage back = fill(textOnPath(t, {{300, 100, 1}, {100, 100, 1}}), {0, 0, 400, 200});
    CHECK(std::abs(back.box.x0 - c.box.x0) <= 1);
    // a curved path turns the letters
    std::vector<Pt> arc;
    for (int i = 0; i <= 20; ++i) arc.push_back({100 + i * 10.f, 150 - 60 * std::sin(i / 20.0f * 3.14159f), 1});
    CHECK(!textOnPath(t, arc).empty());
    // an unreadable font: nothing, unless there's a fallback
    CHECK(textShape("/no/such/font.ttf", "A", 20).glyphs.empty());
    setFallbackFonts({kFont});
    CHECK(!textShape("/no/such/font.ttf", "A", 20).glyphs.empty());
    setFallbackFonts({});
    // a label, a compass rose and a scale bar on a vector layer
    Document d = newDocument(400, 300, {240, 230, 210, 255}, true);
    CHECK(d.map && d.layers[0].name == "Land");
    Layer& v = addLayer(d, Layer::Kind::Vector, "Labels");
    Shape label;
    label.kind = Shape::Kind::Label;
    label.text = "Northern Sea";
    label.font = kFont;
    label.size = 30;
    label.pts = {{50, 60, 1}, {350, 60, 1}};
    label.stroke = {20, 20, 60, 255};
    v.shapes.push_back(label);
    Shape rose;
    rose.kind = Shape::Kind::Compass;
    rose.font = kFont;
    rose.pts = {{300, 200, 1}, {350, 200, 1}};
    v.shapes.push_back(rose);
    Shape bar;
    bar.kind = Shape::Kind::ScaleBar;
    bar.font = kFont;
    bar.text = "50 leagues";
    bar.size = 20;
    bar.pts = {{40, 260, 1}, {200, 260, 1}};
    v.shapes.push_back(bar);
    Pixels out;
    out.resize(400, 300, 0);
    renderShapes(v.shapes, out, d.paper, {0, 0, 400, 300});
    int ink = 0, halo = 0, roseInk = 0, barInk = 0;
    for (int y = 30; y < 90; ++y)
        for (int x = 50; x < 350; ++x) {
            const auto p = out.at(x, y);
            if (!p || p[3] < 200) continue;
            if (p[0] < 80) ++ink;
            else ++halo;
        }
    for (int y = 140; y < 250; ++y) for (int x = 250; x < 351; ++x) { auto p = out.at(x, y); roseInk += p && p[3] > 200; }
    for (int y = 230; y < 270; ++y) for (int x = 40; x < 201; ++x) { auto p = out.at(x, y); barInk += p && p[3] > 200; }
    CHECK(ink > 300);
    CHECK(halo > 100);   // the paper-coloured halo
    CHECK(roseInk > 500);
    CHECK(barInk > 300);
    CHECK(shapeFromKey(shapeKey(Shape::Kind::ScaleBar)) == Shape::Kind::ScaleBar);
}

static void testFiles() {
    Document d = newDocument(300, 200, {250, 245, 235, 255}, true);
    d.title = "Coast";
    d.mapEntryId = "entry-1";
    d.pieceKey = "w1,map1,piece1";
    d.pageIds = {"page-a", "page-b"};
    paint(d.layers[0].pixels, fill({ellipsePolygon(150, 100, 60, 40)}, {0, 0, 300, 200}), {90, 140, 60, 255}, 1, PaintMode::Normal);
    Layer& w = addLayer(d, Layer::Kind::Raster, "Water");
    paint(w.pixels, fill({rectPolygon(0, 0, 300, 40)}, {0, 0, 300, 200}), {60, 110, 200, 200}, 1, PaintMode::Normal);
    w.blend = Blend::Multiply;
    w.opacity = 0.75f;
    w.hasMask = true;
    paintMask(w.mask, fill({rectPolygon(0, 0, 100, 200)}, {0, 0, 300, 200}), 0, 1);
    Layer& v = addLayer(d, Layer::Kind::Vector, "Labels");
    Shape s;
    s.kind = Shape::Kind::Stroke;
    s.pts = {{10, 10, 0.5f}, {100, 150, 1}};
    s.width = 6;
    v.shapes.push_back(s);
    Shape l;
    l.kind = Shape::Kind::Label;
    l.text = "Bay";
    l.font = kFont;
    l.pts = {{100, 180, 1}, {200, 180, 1}};
    v.shapes.push_back(l);
    d.layers[0].locked = true;
    Timelapse t;
    t.capture(d, 0);
    t.capture(d, 500);      // too soon
    t.capture(d, 1500);
    t.capture(d, 1600, true);
    CHECK(t.frames.size() == 3);
    const std::string bytes = saveFile(d, &t);
    CHECK(bytes.size() > 500);
    Document back;
    Timelapse t2;
    std::string err;
    CHECK(loadFile(bytes, back, &t2, err));
    CHECK(back.w == 300 && back.h == 200 && back.title == "Coast" && back.map && back.mapEntryId == "entry-1" && back.pieceKey == "w1,map1,piece1");
    CHECK(back.pageIds == std::vector<std::string>({"page-a", "page-b"}));   // 0.2: linked bible pages
    CHECK(back.paper == d.paper);
    CHECK(back.layers.size() == 3);
    CHECK(back.layers[0].locked && !back.layers[1].locked);
    CHECK(back.layers[1].blend == Blend::Multiply && std::abs(back.layers[1].opacity - 0.75f) < 0.001f && back.layers[1].hasMask);
    CHECK(back.layers[2].kind == Layer::Kind::Vector && back.layers[2].shapes.size() == 2);
    CHECK(std::abs(back.layers[2].shapes[0].pts[0].pressure - 0.5f) < 0.01f);
    CHECK(back.layers[2].shapes[1].text == "Bay" && back.layers[2].shapes[1].font == kFont);
    CHECK(back.nextId == d.nextId);
    CHECK(t2.frames.size() == 3);
    // the pixels come back as they were (within rounding through straight colour)
    int worst = 0;
    for (int y = 0; y < 200; y += 3)
        for (int x = 0; x < 300; x += 3) {
            const Rgba a = px(d, x, y), b = px(back, x, y);
            worst = std::max({worst, std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b), std::abs(a.a - b.a)});
        }
    CHECK(worst <= 3);
    // not a drawing
    CHECK(!loadFile("hello", back, nullptr, err) && !err.empty());
    // PNG out and back in
    const std::string png = flattenPng(d);
    int pw = 0, ph = 0;
    std::vector<std::uint8_t> rgba;
    CHECK(decodeImage(png, pw, ph, rgba) && pw == 300 && ph == 200);
    CHECK(decodeImage(flattenPng(d, 100), pw, ph, rgba) && pw == 100 && ph == 67);
    // the timelapse as a GIF: it decodes, at the frames' size
    const std::string gif = timelapseGif(t2);
    CHECK(gif.compare(0, 6, "GIF89a") == 0 && gif.back() == ';');
    CHECK(decodeImage(gif, pw, ph, rgba) && pw == 300 && ph == 200);
    const Rgba mid = px(d, 150, 100);
    const std::uint8_t* g = &rgba[((std::size_t)100 * 300 + 150) * 4];
    CHECK(std::abs(g[0] - mid.r) <= 12 && std::abs(g[1] - mid.g) <= 12 && std::abs(g[2] - mid.b) <= 12);
    CHECK(timelapseGif(Timelapse{}).empty());
}

int main() {
    testBasics();
    testTiles();
    testCoverage();
    testPaintAndComposite();
    testStrokes();
    testMapBrushes();
    testSelections();
    testHistory();
    testLayers();
    testText();
    testFiles();
    std::printf("drawcore: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
