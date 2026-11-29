// NorthRay Glyph's core: shapes, storage, SVG, the TrueType font (read back with FreeType) and the shared catalogue.
#include "glyph/glyph.hpp"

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

int main() {
    testShapes();
    testStorage();
    testSvg();
    testTtf();
    testCatalogue();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
