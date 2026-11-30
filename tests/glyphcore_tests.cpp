// NorthRay Glyph's core: shapes, storage, SVG, the TrueType font (read back with FreeType) and the shared catalogue.
#include "glyph/glyph.hpp"
#include "glyph/tools.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace fs = std::filesystem;

static glyph::Set sample() {
    glyph::Set s;
    s.name = "Test Marks";
    glyph::Glyph star;
    star.name = "Star";
    star.code = glyph::nextCode(s);
    star.contours.push_back(glyph::star(500, 350, 300, 120, 5));
    s.glyphs.push_back(star);
    glyph::Glyph ring;
    ring.name = "Ring";
    ring.code = glyph::nextCode(s);
    ring.contours.push_back(glyph::ellipse(500, 350, 300, 300));
    ring.contours.push_back(glyph::reverse(glyph::ellipse(500, 350, 200, 200)));
    s.glyphs.push_back(ring);
    glyph::Glyph box;
    box.name = "Box";
    box.code = 0x2042;   // a chosen code outside the private-use area
    box.advance = 800;
    box.contours.push_back(glyph::rect(100, 0, 600, 600));
    s.glyphs.push_back(box);
    return s;
}

static void testShapes() {
    const auto r = glyph::rect(0, 0, 10, 10);
    CHECK(r.points.size() == 4 && glyph::clockwise(r) && !glyph::clockwise(glyph::reverse(r)));
    const auto e = glyph::ellipse(0, 0, 100, 50);
    CHECK(e.points.size() == 16 && e.points[0].on && !e.points[1].on && glyph::clockwise(e));
    CHECK(std::fabs(e.points[0].y - 50) < 1e-9 && std::fabs(e.points[0].x) < 1e-9);
    CHECK(glyph::star(0, 0, 10, 4, 5).points.size() == 10 && glyph::clockwise(glyph::star(0, 0, 10, 4, 5)));
    CHECK(glyph::polygon(0, 0, 10, 6).points.size() == 6 && glyph::polygon(0, 0, 10, 2).points.size() == 3);
    glyph::Glyph g;
    g.contours.push_back(glyph::rect(0, 0, 10, 20));
    glyph::translate(g, 5, -5);
    auto b = glyph::bounds(g);
    CHECK(!b.empty && b.xMin == 5 && b.yMin == -5 && b.xMax == 15 && b.yMax == 15);
    glyph::scale(g, -2, 1, 10, 0);   // a flip keeps the fill turning the same way
    CHECK(glyph::clockwise(g.contours[0]));
    b = glyph::bounds(g);
    CHECK(std::fabs(b.xMax - 20) < 1e-9 && std::fabs(b.xMin - 0) < 1e-9);
    CHECK(glyph::bounds(glyph::Glyph{}).empty);
}

static void testStorage() {
    const glyph::Set s = sample();
    std::string err;
    const auto back = glyph::fromJson(glyph::toJson(s), &err);
    CHECK(back.has_value());
    if (back) {
        CHECK(back->name == s.name && back->glyphs.size() == 3 && back->glyphs[0].code == 0xE000 && back->glyphs[1].code == 0xE001);
        CHECK(back->glyphs[2].advance == 800 && back->glyphs[1].contours.size() == 2 && back->glyphs[1].contours[0].points.size() == 16);
        CHECK(!back->glyphs[1].contours[0].points[1].on);
    }
    CHECK(!glyph::fromJson("{\"format\":\"other\"}", &err) && !err.empty());
    CHECK(!glyph::fromJson("not json"));
    CHECK(!glyph::fromJson(R"({"format":"nrglyph","version":9})", &err) && err.find("newer") != std::string::npos);
    // Bad points are dropped, not trusted.
    const auto odd = glyph::fromJson(R"({"format":"nrglyph","glyphs":[{"name":"x","code":57344,"contours":[[[0,0],[1,"a"],[2,2,0],[3,3]]]}]})");
    CHECK(odd && odd->glyphs[0].contours[0].points.size() == 3 && !odd->glyphs[0].contours[0].points[1].on);
    CHECK(glyph::problems(s).empty());
    glyph::Set clash = s;
    clash.glyphs[1].code = clash.glyphs[0].code;
    CHECK(glyph::problems(clash).size() == 1);
    clash.glyphs[1].code = 0x20;
    CHECK(glyph::problems(clash).size() == 1);
    std::string why;
    CHECK(glyph::ttf(clash, &why).empty() && !why.empty());
    CHECK(glyph::slug("My Marks! (v2)") == "my-marks-v2" && glyph::slug("***") == "symbols");
    CHECK(glyph::utf8(0xE000) == "\xEE\x80\x80" && glyph::utf8(0x1F600) == "\xF0\x9F\x98\x80" && glyph::utf8('A') == "A");
}

static void testSvg() {
    const glyph::Set s = sample();
    const std::string d = glyph::svgPathData(s.glyphs[2], s);
    CHECK(d == "M100 800L100 200L700 200L700 800Z");   // y down from the em's top (ascent 800)
    const std::string ring = glyph::svgPathData(s.glyphs[1], s);
    CHECK(ring.find('Q') != std::string::npos && std::count(ring.begin(), ring.end(), 'Z') == 2);
    const std::string file = glyph::svg(s.glyphs[0], s);
    CHECK(file.find("<svg") == 0 && file.find("viewBox=\"0 0 1000 1000\"") != std::string::npos);
    // A contour of control points only still closes on itself.
    glyph::Glyph blob;
    glyph::Contour c;
    c.points = {{0, 0, false}, {100, 0, false}, {100, 100, false}, {0, 100, false}};
    blob.contours.push_back(c);
    const std::string bd = glyph::svgPathData(blob, s);
    CHECK(bd.rfind("M0 750", 0) == 0 && std::count(bd.begin(), bd.end(), 'Q') == 4);
}

static std::uint32_t sum(const std::string& f) {
    std::uint32_t t = 0;
    for (size_t i = 0; i + 3 < f.size(); i += 4)
        t += ((std::uint32_t)(std::uint8_t)f[i] << 24) | ((std::uint32_t)(std::uint8_t)f[i + 1] << 16) | ((std::uint32_t)(std::uint8_t)f[i + 2] << 8) | (std::uint8_t)f[i + 3];
    return t;
}

static void testTtf() {
    const glyph::Set s = sample();
    std::string err;
    const std::string font = glyph::ttf(s, &err);
    CHECK(!font.empty() && err.empty());
    CHECK(font.size() % 4 == 0 && sum(font) == 0xB1B0AFBAu);   // the whole-font checksum TrueType asks for
    FT_Library ft = nullptr;
    CHECK(FT_Init_FreeType(&ft) == 0);
    FT_Face face = nullptr;
    CHECK(FT_New_Memory_Face(ft, (const FT_Byte*)font.data(), (FT_Long)font.size(), 0, &face) == 0);
    if (face) {
        CHECK(face->num_glyphs == 5);
        CHECK(std::string(face->family_name) == "Test Marks" && std::string(face->style_name) == "Regular");
        CHECK(face->units_per_EM == 1000 && face->ascender == 800 && face->descender == -200);
        CHECK(FT_Select_Charmap(face, FT_ENCODING_UNICODE) == 0);
        const FT_UInt star = FT_Get_Char_Index(face, 0xE000), ring = FT_Get_Char_Index(face, 0xE001), box = FT_Get_Char_Index(face, 0x2042);
        CHECK(star && ring && box && FT_Get_Char_Index(face, 0x20) == 1 && FT_Get_Char_Index(face, 'A') == 0);
        CHECK(FT_Load_Glyph(face, ring, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING) == 0);
        CHECK(face->glyph->outline.n_contours == 2 && face->glyph->outline.n_points == 32);
        CHECK(FT_Load_Glyph(face, box, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING) == 0);
        CHECK(face->glyph->metrics.horiAdvance == 800 && face->glyph->outline.n_points == 4);
        FT_BBox bb;
        FT_Outline_Get_CBox(&face->glyph->outline, &bb);
        CHECK(bb.xMin == 100 && bb.yMin == 0 && bb.xMax == 700 && bb.yMax == 600);
        // Rendered: the ring has ink on it and a hole in the middle.
        CHECK(FT_Set_Pixel_Sizes(face, 0, 100) == 0);
        CHECK(FT_Load_Glyph(face, ring, FT_LOAD_RENDER | FT_LOAD_NO_HINTING) == 0);
        const FT_Bitmap& bm = face->glyph->bitmap;
        CHECK(bm.width > 50 && bm.rows > 50);
        if (bm.width > 50 && bm.rows > 50) {
            const unsigned char* row = bm.buffer + (bm.rows / 2) * bm.pitch;
            CHECK(row[bm.width / 2] == 0);   // the hole
            int ink = 0;
            for (unsigned x = 0; x < bm.width; ++x) ink += row[x] > 128;
            CHECK(ink > 10);
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(ft);
    // An empty set still makes a font (the .notdef and the space).
    glyph::Set empty;
    CHECK(!glyph::ttf(empty).empty());
}

static void testCatalogue() {
    const fs::path dir = fs::temp_directory_path() / "nrglyph_tests";
    fs::remove_all(dir);
    glyph::Set s = sample();
    std::string err;
    CHECK(glyph::publish(s, dir.string(), &err));
    CHECK(fs::exists(dir / "test-marks.ttf") && fs::exists(dir / "test-marks.nrglyph") && fs::exists(dir / "catalogue.json"));
    auto c = glyph::catalogue(dir.string());
    CHECK(c.size() == 1 && c[0].family == "Test Marks" && c[0].font == "test-marks.ttf" && c[0].glyphs.size() == 3 && c[0].glyphs[0].name == "Star");
    // Saved again with another symbol: one entry, updated.
    glyph::Glyph dot;
    dot.name = "Dot";
    dot.code = glyph::nextCode(s);
    dot.contours.push_back(glyph::ellipse(500, 300, 80, 80));
    s.glyphs.push_back(dot);
    CHECK(glyph::publish(s, dir.string()));
    c = glyph::catalogue(dir.string());
    CHECK(c.size() == 1 && c[0].glyphs.size() == 4);
    glyph::Set other;
    other.name = "Second Set";
    CHECK(glyph::publish(other, dir.string()));
    CHECK(glyph::catalogue(dir.string()).size() == 2);
    // A catalogue entry pointing outside the folder, or at a missing font, is ignored.
    {
        std::ofstream out(dir / "catalogue.json", std::ios::app);
    }
    {
        std::ifstream in(dir / "catalogue.json");
        std::stringstream ss;
        ss << in.rdbuf();
        std::string t = ss.str();
        const size_t at = t.find("\"sets\"");
        t.insert(t.find('[', at) + 1, "{\"name\":\"Evil\",\"font\":\"../x.ttf\"},{\"name\":\"Gone\",\"font\":\"gone.ttf\"},");
        std::ofstream o(dir / "catalogue.json", std::ios::trunc);
        o << t;
    }
    CHECK(glyph::catalogue(dir.string()).size() == 2);
    {
        const auto files = glyph::fontFiles(dir.string());
        CHECK(files.size() == 2 && files[0].find("test-marks.ttf") != std::string::npos);
        const std::string before = glyph::stamp(dir.string());
        CHECK(!before.empty());
        glyph::Set more = other;
        glyph::Glyph g;
        g.name = "Bar";
        g.code = glyph::nextCode(more);
        g.contours.push_back(glyph::rect(0, 0, 100, 400));
        more.glyphs.push_back(g);
        std::filesystem::last_write_time(dir / "catalogue.json", std::filesystem::last_write_time(dir / "catalogue.json") - std::chrono::seconds(5));
        CHECK(glyph::publish(more, dir.string()));
        CHECK(glyph::stamp(dir.string()) != before);   // a changed set: the apps see a new stamp
    }
    CHECK(glyph::sharedFolder("/home/u/.local/").find("NorthRay") != std::string::npos);
    CHECK(glyph::unpublish("Second Set", dir.string()));
    CHECK(glyph::catalogue(dir.string()).size() == 1 && !fs::exists(dir / "second-set.ttf"));
    CHECK(glyph::unpublish("Not there", dir.string()));
    CHECK(glyph::catalogue((dir / "nowhere").string()).empty());
    fs::remove_all(dir);
}

// ---------------------------------------------------------------- 0.2
static double areaOf(const std::vector<glyph::Contour>& cs) {   // filled area, holes taken out (signed: clockwise filled)
    double a = 0;
    for (const auto& c : cs) {
        const glyph::Poly p = glyph::flatten(c, 0.2);
        double s = 0;
        for (size_t i = 0; i < p.size(); ++i) { const auto& u = p[i]; const auto& v = p[(i + 1) % p.size()]; s += u.x * v.y - v.x * u.y; }
        a += -s / 2;   // clockwise (y up) is negative in the usual sum
    }
    return a;
}
static glyph::Bounds boundsOne(const glyph::Contour& c) { glyph::Glyph g; g.contours.push_back(c); return glyph::bounds(g); }
static int countClockwise(const std::vector<glyph::Contour>& cs) { int n = 0; for (const auto& c : cs) n += glyph::clockwise(c); return n; }

static void testFitting() {
    // A circle flattened finely comes back as a few curves, within the tolerance.
    const glyph::Poly p = glyph::flatten(glyph::ellipse(500, 300, 200, 200), 0.05);
    const glyph::Contour c = glyph::fitCurves(p, 1.0);
    CHECK(c.points.size() >= 4 && c.points.size() <= 24);
    double worst = 0;
    for (const auto& q : glyph::flatten(c, 0.1)) worst = std::max(worst, std::fabs(std::hypot(q.x - 500, q.y - 300) - 200));
    CHECK(worst < 2.0);
    // A square's corners stay corners, its sides lines: four points.
    const glyph::Contour sq = glyph::fitCurves(glyph::flatten(glyph::rect(0, 0, 300, 300)), 1.0);
    CHECK(sq.points.size() == 4);
    bool allOn = true;
    for (const auto& q : sq.points) allOn = allOn && q.on;
    CHECK(allOn);
    // A D shape: two corners, a straight side and a curve.
    glyph::Contour d;
    d.points = {{0, 0}, {0, 400}, {300, 400, false}, {300, 0, false}};
    const glyph::Contour df = glyph::fitCurves(glyph::flatten(d, 0.1), 1.0);
    CHECK(std::fabs(areaOf({df}) - areaOf({d})) < areaOf({d}) * 0.01);
}

static void testCombine() {
    using glyph::Combine;
    const auto a = glyph::rect(0, 0, 200, 200), b = glyph::rect(100, 100, 200, 200), far = glyph::rect(1000, 0, 50, 50);
    auto j = glyph::combine({a}, {b}, Combine::Join);
    CHECK(j.size() == 1 && std::fabs(areaOf(j) - 70000) < 50 && countClockwise(j) == 1);
    auto o = glyph::combine({a}, {b}, Combine::Overlap);
    CHECK(o.size() == 1 && std::fabs(areaOf(o) - 10000) < 20);
    auto cut = glyph::combine({a}, {b}, Combine::CutOut);
    CHECK(cut.size() == 1 && std::fabs(areaOf(cut) - 30000) < 30);
    // A hole cut in the middle: an outline and a hole turning the other way.
    auto ring = glyph::combine({glyph::rect(0, 0, 300, 300)}, {glyph::ellipse(150, 150, 80, 80)}, Combine::CutOut);
    CHECK(ring.size() == 2 && countClockwise(ring) == 1 && std::fabs(areaOf(ring) - (90000 - 3.14159265 * 6400)) < 150);
    // Something touching nothing is kept exactly as drawn (Join) or dropped (Overlap).
    auto kept = glyph::combine({a, far}, {b}, Combine::Join);
    CHECK(kept.size() == 2 && std::find(kept.begin(), kept.end(), far) != kept.end());
    CHECK(glyph::combine({a, far}, {b}, Combine::Overlap).size() == 1);
    // Overlapping circles merged into one outline.
    auto m = glyph::merged({glyph::ellipse(0, 0, 100, 100), glyph::ellipse(120, 0, 100, 100), glyph::rect(900, 900, 10, 10)});
    CHECK(m.size() == 2);
}

static void testLinesAndSymmetry() {
    glyph::Line l;
    l.points = {{0, 0}, {400, 0}};
    l.width = 40;
    auto o = glyph::outlineLine(l);
    CHECK(o.size() == 1 && std::fabs(areaOf(o) - (400 * 40 + 3.14159265 * 400)) < 120);
    l.round = false;
    o = glyph::outlineLine(l);
    CHECK(o.size() == 1 && std::fabs(areaOf(o) - 16000) < 30);
    // A curved line outlines too.
    glyph::Line arc;
    arc.points = {{0, 0}, {200, 300, false}, {400, 0}};
    arc.width = 30;
    CHECK(glyph::outlineLine(arc).size() == 1);
    // Mirror: the copy flipped and turned the other way round, so it stays filled.
    glyph::Symmetry s;
    s.mirror = 1;
    s.cx = 500;
    const auto half = glyph::rect(300, 100, 200, 300);
    auto copies = glyph::symmetryCopies(half, s);
    CHECK(copies.size() == 1 && glyph::clockwise(copies[0]) == glyph::clockwise(half));
    CHECK(boundsOne(copies[0]).xMin == 500);
    s.mirror = 3;
    CHECK(glyph::symmetryCopies(half, s).size() == 3);
    s.mirror = 0;
    s.radial = 6;
    s.cy = 300;
    CHECK(glyph::symmetryCopies(half, s).size() == 5);
    s.mirror = 1;
    CHECK(glyph::symmetryCopies(half, s).size() == 11);   // the drawing and its mirror image, each turned five times
    // A glyph: its outlines are what the font gets; baking joins them into one shape.
    glyph::Glyph g;
    g.contours.push_back(half);
    g.symmetry.mirror = 1;
    g.symmetry.cx = 500;
    g.symmetry.cy = 300;
    g.lines.push_back(l);
    CHECK(glyph::outlines(g).size() == 4);
    glyph::Set set;
    set.name = "Sym";
    g.code = glyph::nextCode(set);
    set.glyphs.push_back(g);
    const std::string font = glyph::ttf(set);
    FT_Library ft = nullptr;
    FT_Init_FreeType(&ft);
    FT_Face face = nullptr;
    CHECK(FT_New_Memory_Face(ft, (const FT_Byte*)font.data(), (FT_Long)font.size(), 0, &face) == 0);
    if (face) {
        FT_Select_Charmap(face, FT_ENCODING_UNICODE);
        CHECK(FT_Load_Glyph(face, FT_Get_Char_Index(face, 0xE000), FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING) == 0);
        CHECK(face->glyph->outline.n_contours == 4);
        FT_Done_Face(face);
    }
    FT_Done_FreeType(ft);
    glyph::Glyph b = g;
    b.lines.clear();
    glyph::bake(b);
    CHECK(b.contours.size() == 1 && !b.symmetry.active() && std::fabs(areaOf(b.contours) - 400 * 300) < 50);
    // Templates.
    const glyph::Glyph br = glyph::fromTemplate(glyph::Kind::Break);
    CHECK(br.kind == glyph::Kind::Break && br.advance == 2000 && br.symmetry.mirror == 1 && br.symmetry.cx == 1000);
    CHECK(glyph::fromTemplate(glyph::Kind::Icon).symmetry.mirror == 0 && glyph::printSizeOf(glyph::Kind::Ornament) == 18);
    CHECK(glyph::kindFromKey(glyph::kindKey(glyph::Kind::Inline)) == glyph::Kind::Inline && glyph::kindFromKey("nonsense") == glyph::Kind::Any);
}

static void testTrace() {
    // A black ring with a speck of dirt, on a grey-white page.
    glyph::Gray img;
    img.w = img.h = 200;
    img.px.assign(200 * 200, 235);
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 200; ++x) {
            const double r = std::hypot(x - 100, y - 100);
            if (r < 80 && r > 40) img.px[y * 200 + x] = 20;
        }
    img.px[5 * 200 + 5] = 0;   // dirt
    const int t = glyph::autoThreshold(img);
    CHECK(t > 20 && t < 235);
    glyph::TraceOptions o;
    o.threshold = t;
    o.x = 0;
    o.y = 800;
    o.width = 1000;   // 5 units a pixel
    const auto cs = glyph::trace(img, o);
    CHECK(cs.size() == 2 && countClockwise(cs) == 1);
    const double want = 3.14159265 * (400.0 * 400 - 200.0 * 200);   // radii 80 and 40 pixels at 5 units
    CHECK(std::fabs(areaOf(cs) - want) < want * 0.03);
    size_t pts = 0;
    for (const auto& c : cs) pts += c.points.size();
    CHECK(pts < 80);   // smooth curves, not a staircase of pixels
    glyph::TraceOptions inv = o;
    inv.invert = true;   // light ink on dark: the page becomes the shape
    CHECK(!glyph::trace(img, inv).empty());
    // Pictures from files (a PNG written here and read back, transparent parts as paper).
    glyph::Glyph sq;
    sq.advance = 800;
    sq.contours.push_back(glyph::rect(100, 0, 600, 600));
    glyph::Set s;
    const std::string png = glyph::png(sq, s, 100);
    CHECK(png.size() > 8 && png.compare(1, 3, "PNG") == 0);
    glyph::Gray back;
    std::string err;
    CHECK(glyph::loadGrayFromMemory(png, back, 1200, &err) && back.w == 80 && back.h == 100);
    if (back.w == 80) CHECK(back.px[50 * 80 + 40] < 30 && back.px[5 * 80 + 40] > 220);
    CHECK(!glyph::loadGrayFromMemory("not a picture", back));
}

static void testSvgImport() {
    glyph::Set s;   // ascent 800, descent 200: a 100-high box is 10 units a unit
    const std::string svg = R"SVG(<?xml version="1.0"?><!-- a test --><svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">
      <defs><path id="x" d="M0 0H100V100Z"/></defs>
      <rect x="10" y="10" width="30" height="30"/>
      <rect x="60" y="10" width="30" height="30" rx="5" fill="#000"/>
      <g transform="translate(50 70)"><circle r="20" fill="black"/><circle r="8" fill="#fff"/></g>
      <path fill-rule="evenodd" d="m5 50h20v20h-20zM10 55h10v10H10z"/>
      <path d="M70 50 C80 40 90 60 95 50 Q97 60 95 70 A5 5 0 0 1 85 70 Z"/>
      <line x1="0" y1="98" x2="100" y2="98" stroke="black" stroke-width="2"/>
      <image href="a.png"/><text>Hi</text>
    </svg>)SVG";
    const glyph::SvgImport r = glyph::importSvg(svg, s);
    CHECK(r.ok && r.width == 1000 && r.notes.size() == 2);
    // The plain square: 300 units each way, its top at 800 - 100.
    bool square = false;
    for (const auto& c : r.contours) {
        const glyph::Bounds b = boundsOne(c);
        if (std::fabs(b.xMin - 100) < 0.5 && std::fabs(b.xMax - 400) < 0.5 && std::fabs(b.yMax - 700) < 0.5 && std::fabs(b.yMin - 400) < 0.5) square = true;
    }
    CHECK(square);
    // Area: squares 90000 + rounded 90000 - corners, a disc with a white hole, an even-odd frame, the curved shape, a line.
    const double disc = 3.14159265 * (200.0 * 200 - 80.0 * 80), frame = 200.0 * 200 - 100.0 * 100;
    const double area = areaOf(r.contours);
    CHECK(area > 90000 + 85000 + disc + frame + 50000 && area < 90000 + 90000 + disc + frame + 70000);   // + the curved shape and the stroked line
    CHECK(countClockwise(r.contours) + 2 == (int)r.contours.size());   // two holes: the white circle and the frame's middle
    // Glyph's own SVG comes back as it went out.
    const glyph::Set sample0 = sample();
    const glyph::Glyph& star = sample0.glyphs[0];
    const glyph::SvgImport back = glyph::importSvg(glyph::svg(star, sample0), sample0);
    CHECK(back.ok && back.contours.size() == 1 && std::fabs(areaOf(back.contours) - areaOf(star.contours)) < 5);
    CHECK(!glyph::importSvg("<html></html>", s).ok);
    CHECK(!glyph::importSvg("<svg viewBox='0 0 10 10'></svg>", s).ok);
}

static void testPrintCheck() {
    glyph::Set s;
    auto issuesOf = [&](glyph::Glyph g, double pt) { return glyph::checkPrint(g, s, pt); };
    auto has = [](const std::vector<glyph::PrintIssue>& v, glyph::PrintIssue::Type t) { for (const auto& i : v) if (i.type == t) return true; return false; };
    glyph::Glyph solid;
    solid.contours.push_back(glyph::rect(100, 0, 600, 600));
    CHECK(issuesOf(solid, 10).empty());   // corners are meant to be sharp
    glyph::Glyph star;
    star.contours.push_back(glyph::star(500, 300, 350, 170, 5));
    CHECK(!has(issuesOf(star, 10), glyph::PrintIssue::ThinLine));
    glyph::Glyph hair;   // a line 10 units thick: 0.1 pt at 10 pt
    hair.contours.push_back(glyph::rect(100, 300, 700, 10));
    hair.contours.push_back(glyph::rect(100, 0, 300, 250));
    auto hi = issuesOf(hair, 10);
    CHECK(has(hi, glyph::PrintIssue::ThinLine));
    for (const auto& i : hi) if (i.type == glyph::PrintIssue::ThinLine) CHECK(i.yMin < 310 && i.yMax > 300 && i.text.find("0.1") != std::string::npos);
    CHECK(issuesOf(hair, 40).empty());   // 0.4 pt at 40 pt: fine
    glyph::Glyph gap;   // two blocks 8 units apart
    gap.contours.push_back(glyph::rect(100, 0, 300, 600));
    gap.contours.push_back(glyph::rect(408, 0, 300, 600));
    CHECK(has(issuesOf(gap, 10), glyph::PrintIssue::Gap));
    glyph::Glyph dot;
    dot.contours.push_back(glyph::rect(100, 0, 600, 600));
    dot.contours.push_back(glyph::ellipse(800, 700, 6, 6));
    CHECK(has(issuesOf(dot, 10), glyph::PrintIssue::TinyDot));
    glyph::Glyph tall = solid;
    tall.kind = glyph::Kind::Inline;
    tall.contours.push_back(glyph::rect(100, 0, 100, 900));
    CHECK(has(issuesOf(tall, 10), glyph::PrintIssue::Outside));
    glyph::Glyph broken = solid;
    glyph::Contour two;
    two.points = {{0, 0}, {10, 10}};
    broken.contours.push_back(two);
    CHECK(has(issuesOf(broken, 10), glyph::PrintIssue::Unclosed));
}

static void testStorage02() {
    glyph::Set s;
    s.name = "Marks";
    glyph::Glyph g = glyph::fromTemplate(glyph::Kind::Break);
    g.code = glyph::nextCode(s);
    g.contours.push_back(glyph::rect(100, 100, 300, 300));
    glyph::Line l;
    l.points = {{0, 0}, {100, 50, false}, {200, 0}};
    l.width = 25;
    l.round = false;
    g.lines.push_back(l);
    g.description = "a crossed-swords divider";
    g.tags = {"divider", "swords"};
    g.symmetry.radial = 4;
    g.guide.file = "marks-e000.png";
    g.guide.width = 750;
    s.glyphs.push_back(g);
    const auto back = glyph::fromJson(glyph::toJson(s));
    CHECK(back && back->glyphs.size() == 1 && back->glyphs[0] == g);
    // A guide naming a path outside the folder is dropped.
    std::string j = glyph::toJson(s);
    const size_t at = j.find("marks-e000.png");
    j.replace(at, 14, "../../evil.png");
    CHECK(glyph::fromJson(j)->glyphs[0].guide.file.empty());
    // A 0.1 file still opens, with its symmetry centred.
    const auto old = glyph::fromJson(R"({"format":"nrglyph","version":1,"name":"Old","glyphs":[{"name":"A","code":57344,"advance":800,"contours":[[[0,0],[0,100],[100,100]]]}]})");
    CHECK(old && old->glyphs[0].symmetry.cx == 400 && !old->glyphs[0].symmetry.active() && old->glyphs[0].kind == glyph::Kind::Any);
    CHECK(!glyph::fromJson(R"({"format":"nrglyph","version":3})"));
    // The catalogue carries descriptions (an ebook's spoken name) and tags.
    const fs::path dir = fs::temp_directory_path() / "glyph-cat-02";
    fs::remove_all(dir);
    CHECK(glyph::publish(s, dir.string()));
    const auto cat = glyph::catalogue(dir.string());
    CHECK(cat.size() == 1 && cat[0].glyphs.size() == 1 && cat[0].glyphs[0].description == "a crossed-swords divider" && cat[0].glyphs[0].tags.size() == 2);
    fs::remove_all(dir);
    // Export names.
    glyph::Set n;
    for (const char* nm : {"Star", "Star", "", "Moon & Sun"}) { glyph::Glyph x; x.name = nm; n.glyphs.push_back(x); }
    const auto names = glyph::fileNames(n, "svg");
    CHECK(names.size() == 4 && names[0] == "star.svg" && names[1] == "star-2.svg" && names[2] == "symbol.svg" && names[3] != names[0]);
}

static void testStudioLink03() {
    // A set's world, kept and published.
    glyph::Set s;
    s.name = "Isle Marks";
    s.world = "w1";
    s.worldName = "The Isles";
    glyph::Glyph g;
    g.name = "Wave";
    g.code = 0xE010;
    g.contours.push_back(glyph::rect(100, 0, 300, 300));
    s.glyphs.push_back(g);
    const auto back = glyph::fromJson(glyph::toJson(s));
    CHECK(back && back->world == "w1" && back->worldName == "The Isles");
    const fs::path dir = fs::temp_directory_path() / "glyph-link-03";
    fs::remove_all(dir);
    CHECK(glyph::publish(s, dir.string()));
    const auto cat = glyph::catalogue(dir.string());
    CHECK(cat.size() == 1 && cat[0].world == "w1" && cat[0].worldName == "The Isles");
    // The usage list: round trip, unchanged writes leave the file alone, who uses what.
    glyph::Usage u;
    u.books.push_back({"b1", "First Light", "w1", true, {{"isle-marks.ttf", 0xE010}, {"other.ttf", 0xE001}}, {"isle-marks.ttf"}});
    u.books.push_back({"b2", "Second Tide", "w1", false, {{"isle-marks.ttf", 0xE010}}, {}});
    u.worlds.push_back({"w1", "The Isles"});
    const glyph::Usage r = glyph::usageFromJson(glyph::usageJson(u));
    CHECK(r.books.size() == 2 && r.books[0].published && r.books[0].keeps("isle-marks.ttf") && !r.books[1].keeps("isle-marks.ttf") &&
          r.books[0].uses.size() == 2 && r.books[0].uses[0].code == 0xE010 && r.worlds.size() == 1 && r.worlds[0].name == "The Isles");
    CHECK(glyph::writeUsage(u, dir.string()));
    const auto t1 = fs::last_write_time(dir / "usage.json");
    fs::last_write_time(dir / "usage.json", t1 - std::chrono::seconds(10));
    const auto t2 = fs::last_write_time(dir / "usage.json");
    CHECK(glyph::writeUsage(u, dir.string()) && fs::last_write_time(dir / "usage.json") == t2);
    CHECK(glyph::readUsage(dir.string()).books.size() == 2);
    CHECK(glyph::booksUsing(r, "isle-marks.ttf", 0xE010).size() == 2 && glyph::booksUsing(r, "other.ttf", 0xE001).size() == 1 &&
          glyph::booksUsing(r, "isle-marks.ttf", 0xE011).empty());
    CHECK(glyph::usageFromJson("{}").books.empty() && glyph::readUsage((dir / "none").string()).books.empty());
    // Requests: written, read back in order, cleared.
    CHECK(glyph::sendRequests({{"b1", "isle-marks.ttf", true}}, dir.string()));
    CHECK(glyph::sendRequests({{"b2", "isle-marks.ttf", false}, {"b1", "other.ttf", true}}, dir.string()));
    auto pend = glyph::pendingRequests(dir.string());
    CHECK(pend.size() == 3 && pend[0].second.book == "b1" && pend[0].second.keep && pend[1].second.book == "b2" && !pend[1].second.keep);
    for (const auto& [file, req] : pend) glyph::doneWith(file);
    CHECK(glyph::pendingRequests(dir.string()).empty());
    { std::ofstream bad((dir / "requests" / "x.json").string()); bad << "nonsense"; }
    pend = glyph::pendingRequests(dir.string());
    CHECK(pend.size() == 1 && pend[0].second.book.empty());   // unreadable: listed so it can be cleared
    glyph::doneWith(pend[0].first);
    CHECK(glyph::pendingRequests(dir.string()).empty());
    fs::remove_all(dir);
}

// 0.4: picking with a box, and scaling what's picked by its handles.
static void testPartsAndScaling04() {
    glyph::Glyph g;
    g.contours.push_back(glyph::rect(100, 100, 200, 200));     // 0: 100..300
    g.contours.push_back(glyph::ellipse(700, 200, 100, 100));  // 1: 600..800
    glyph::Line ln;
    ln.points = {{100, 600, true}, {300, 600, true}};
    ln.width = 40;
    g.lines.push_back(ln);                                     // 0: y 600
    // Wholly inside, or touching.
    glyph::Part a = glyph::partIn(g, 50, 50, 350, 350);
    CHECK(a.contours == std::vector<int>{0} && a.lines.empty());
    a = glyph::partIn(g, 350, 350, 50, 50);                    // any two corners
    CHECK(a.contours == std::vector<int>{0});
    CHECK(glyph::partIn(g, 50, 50, 650, 350).contours == std::vector<int>{0});           // the circle is only half in
    CHECK((glyph::partIn(g, 50, 50, 650, 350, true).contours == std::vector<int>{0, 1}));
    CHECK(glyph::partIn(g, 150, 150, 250, 250, true).contours == std::vector<int>{});     // inside the square, no edge in it
    CHECK(glyph::partIn(g, 0, 550, 400, 650).lines == std::vector<int>{0});
    CHECK(glyph::partIn(g, 0, 0, 1000, 1000).contours.size() == 2);
    // Bounds of a part: curves only, a line's half-width added.
    glyph::Bounds b = glyph::boundsOf(g, {{0}, {}});
    CHECK(!b.empty && b.xMin == 100 && b.xMax == 300 && b.yMin == 100 && b.yMax == 300);
    b = glyph::boundsOf(g, {{}, {0}});
    CHECK(b.xMin == 80 && b.xMax == 320 && b.yMin == 580 && b.yMax == 620);
    CHECK(glyph::boundsOf(g, {}).empty);
    // The bottom-right handle dragged out: the top left stays put.
    b = glyph::boundsOf(g, {{0}, {}});
    glyph::Scaling sc = glyph::scalingFor(b, 4, 500, 0, false, false);
    CHECK(sc.cx == 100 && sc.cy == 300 && std::fabs(sc.sx - 2) < 1e-9 && std::fabs(sc.sy - 1.5) < 1e-9);
    // Keep its shape: the larger scale both ways. A side handle with keepShape scales the other way too.
    sc = glyph::scalingFor(b, 4, 500, 0, true, false);
    CHECK(std::fabs(sc.sx - 2) < 1e-9 && std::fabs(sc.sy - 2) < 1e-9);
    sc = glyph::scalingFor(b, 3, 400, 200, true, false);
    CHECK(std::fabs(sc.sx - 1.5) < 1e-9 && std::fabs(sc.sy - 1.5) < 1e-9);
    // From the centre: the right handle at 400 makes it twice as wide about 200.
    sc = glyph::scalingFor(b, 3, 400, 200, false, true);
    CHECK(sc.cx == 200 && std::fabs(sc.sx - 2) < 1e-9 && sc.sy == 1);
    // Past the fixed side: a flip; never thinner than a unit.
    sc = glyph::scalingFor(b, 3, 0, 200, false, false);
    CHECK(sc.sx < 0);
    sc = glyph::scalingFor(b, 3, 100, 200, false, false);
    CHECK(std::fabs(sc.sx * 200) >= 1 - 1e-9);
    // Scaling the part: only it changes; a flip keeps it filled; the line's width follows the area.
    glyph::Glyph h = g;
    glyph::scale(h, glyph::Part{{0}, {}}, 2, 1.5, 100, 300);
    glyph::Bounds hb = glyph::boundsOf(h, {{0}, {}});
    CHECK(hb.xMin == 100 && hb.xMax == 500 && hb.yMin == 0 && hb.yMax == 300);
    CHECK(h.contours[1] == g.contours[1] && h.lines[0] == g.lines[0]);
    CHECK(glyph::clockwise(h.contours[0]) == glyph::clockwise(g.contours[0]));
    h = g;
    glyph::scale(h, glyph::Part{{0}, {}}, -1, 1, 200, 200);
    CHECK(glyph::clockwise(h.contours[0]) == glyph::clockwise(g.contours[0]));
    h = g;
    glyph::scale(h, glyph::Part{{}, {0}}, 2, 2, 200, 600);
    CHECK(h.lines[0].width == 80 && h.lines[0].points[0].x == 0 && h.lines[0].points[1].x == 400);
    glyph::scale(h, glyph::Part{{}, {0}}, 0.001, 0.001, 200, 600);
    CHECK(h.lines[0].width >= 1);
}

int main() {
    testShapes();
    testStorage();
    testSvg();
    testTtf();
    testCatalogue();
    testFitting();
    testCombine();
    testLinesAndSymmetry();
    testTrace();
    testSvgImport();
    testPrintCheck();
    testStorage02();
    testStudioLink03();
    testPartsAndScaling04();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
