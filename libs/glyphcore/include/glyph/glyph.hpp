// NorthRay Glyph's portable core (suite 0.186): symbol sets drawn as outlines, saved as JSON, exported as SVG and packed
// into a TrueType symbol font, and the shared catalogue the other NorthRay apps read to pick them up automatically.
// No Windows code: tested on Linux, used by the Glyph app, Writing Studio and Capture.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace glyph {

// A point of an outline in font units (y up, the baseline at 0). `on`: on the curve; two on-curve points make a straight
// line, an off-curve point between them the control point of a quadratic curve (as TrueType has them).
struct Point {
    double x = 0, y = 0;
    bool on = true;
    bool operator==(const Point& o) const { return x == o.x && y == o.y && on == o.on; }
};
// A closed outline. Filled by the non-zero rule: a contour turning the other way inside another cuts a hole.
struct Contour {
    std::vector<Point> points;
    bool operator==(const Contour& o) const { return points == o.points; }
};

struct Glyph {
    std::string name;                   // "Star", "Scene break"
    std::uint32_t code = 0;             // its character: a private-use one (U+E000 on) unless chosen
    double advance = 1000;              // how wide it sets
    std::vector<Contour> contours;
    bool operator==(const Glyph& o) const { return name == o.name && code == o.code && advance == o.advance && contours == o.contours; }
};

// A set of symbols: one font. Metrics in font units.
struct Set {
    std::string name = "My symbols";    // shown in the apps; also the font's family name
    int unitsPerEm = 1000, ascent = 800, descent = 200;
    std::vector<Glyph> glyphs;
};

// The first private-use character no glyph of the set uses (U+E000 to U+F8FF), or 0 when they're all taken.
std::uint32_t nextCode(const Set& s);
// Codes the font can't hold or that two glyphs share, as messages ("" none).
std::vector<std::string> problems(const Set& s);

// ---- storage (.nrglyph: JSON)
std::string toJson(const Set& s);
std::optional<Set> fromJson(const std::string& json, std::string* error = nullptr);

// ---- shapes, as contours in font units (clockwise: filled; reverse() for a hole)
Contour rect(double x, double y, double w, double h);
Contour ellipse(double cx, double cy, double rx, double ry);         // eight quadratic arcs
Contour polygon(double cx, double cy, double r, int sides, double rotateDeg = 0);
Contour star(double cx, double cy, double outer, double inner, int points, double rotateDeg = 0);
Contour reverse(const Contour& c);
bool clockwise(const Contour& c);       // in y-up space
// The glyph moved, scaled about a point, or flipped (for the editor's tools).
void translate(Glyph& g, double dx, double dy);
void scale(Glyph& g, double sx, double sy, double cx, double cy);

struct Bounds { double xMin = 0, yMin = 0, xMax = 0, yMax = 0; bool empty = true; };
Bounds bounds(const Glyph& g);

// ---- export
std::string svgPathData(const Glyph& g, const Set& s);              // "M.. Q.. Z", y down, the em's top at 0
std::string svg(const Glyph& g, const Set& s);                      // a whole SVG file, the em square as its box
// A TrueType font (.ttf) of the set: .notdef, the space and every glyph under its code. "" and `error` on failure.
std::string ttf(const Set& s, std::string* error = nullptr);
std::string familyName(const Set& s);                               // the font's family: "<name>" cleaned up
std::string slug(const std::string& name);                          // a file name: "my-symbols"

// ---- the shared catalogue (sync to the other apps)
// Glyph publishes every set it saves into one folder (on Windows %LOCALAPPDATA%\NorthRay\Symbols): <slug>.ttf,
// <slug>.nrglyph and catalogue.json. Writing Studio and Capture read the catalogue when it changes, so new symbols appear
// in their choosers, typeset books and text without any import step.
struct Published {
    std::string name, family, font, source;   // font and source: file names in the folder
    struct Item { std::string name; std::uint32_t code = 0; };
    std::vector<Item> glyphs;
};
// The shared folder under a user's local application data (Windows: %LOCALAPPDATA%): <it>\NorthRay\Symbols.
std::string sharedFolder(const std::string& localAppData);
// The fonts the catalogue lists, as full paths, and a stamp that changes whenever any of them (or the catalogue) does:
// the apps compare stamps to pick up new symbols without restarting.
std::vector<std::string> fontFiles(const std::string& folder);
std::string stamp(const std::string& folder);
bool publish(const Set& s, const std::string& folder, std::string* error = nullptr);
bool unpublish(const std::string& name, const std::string& folder, std::string* error = nullptr);
std::vector<Published> catalogue(const std::string& folder);
std::string utf8(std::uint32_t code);   // the character as UTF-8

}  // namespace glyph
