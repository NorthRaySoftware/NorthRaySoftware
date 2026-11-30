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

// An open line drawn with the Line tool: a stroke of a width, outlined into a solid shape when the font is made (or when
// the person chooses Outline the line). Points as in a contour; `round`: round ends and joins, else square ends, mitred.
struct Line {
    std::vector<Point> points;
    double width = 40;
    bool round = true;
    bool operator==(const Line& o) const { return points == o.points && width == o.width && round == o.round; }
};

// Symmetry (0.2): the person draws part of a symbol and Glyph completes the rest. `mirror`: 1 across (left and right
// halves), 2 upside down (top and bottom), 3 both. `radial`: copies round the centre (1 none, 2 to 24). The finished
// outlines are the drawing, its mirror images and turns, joined into one.
struct Symmetry {
    int mirror = 0;
    int radial = 1;
    double cx = 500, cy = 300;
    bool active() const { return mirror != 0 || radial > 1; }
    bool operator==(const Symmetry& o) const { return mirror == o.mirror && radial == o.radial && cx == o.cx && cy == o.cy; }
};

// A scan or picture kept faded behind the drawing (0.2): a file in the shared folder's guides\ folder, placed in font
// units (its left, top and width; the height follows the picture).
struct Guide {
    std::string file;
    double x = 0, y = 800, width = 1000;
    double opacity = 0.35;
    bool shown = true;
    bool operator==(const Guide& o) const { return file == o.file && x == o.x && y == o.y && width == o.width && opacity == o.opacity && shown == o.shown; }
};

// What a symbol is for, from the templates (0.2): it sets the frame drawn on the canvas, the previews and the size the
// print check uses.
enum class Kind { Any, Break, Inline, Icon, Ornament };
const char* kindKey(Kind k);            // "any", "break", "inline", "icon", "ornament"
Kind kindFromKey(const std::string& k);
const char* kindLabel(Kind k);          // "Symbol", "Scene-break mark", "Symbol in a line of text", ...

struct Glyph {
    std::string name;                   // "Star", "Scene break"
    std::uint32_t code = 0;             // its character: a private-use one (U+E000 on) unless chosen
    double advance = 1000;              // how wide it sets
    std::vector<Contour> contours;
    std::vector<Line> lines;            // open lines, outlined when the font is made
    std::string description;            // what it is, said aloud: an ebook's alt text ("a crossed-swords divider")
    std::vector<std::string> tags;      // for searching
    Kind kind = Kind::Any;
    Symmetry symmetry;
    Guide guide;
    bool operator==(const Glyph& o) const {
        return name == o.name && code == o.code && advance == o.advance && contours == o.contours && lines == o.lines &&
               description == o.description && tags == o.tags && kind == o.kind && symmetry == o.symmetry && guide == o.guide;
    }
};

// A template's frame: the box a symbol of that kind is drawn in, in font units, and its width (advance).
struct Frame { double x = 0, y = 0, w = 0, h = 0, advance = 1000; };
Frame frameOf(Kind k, int ascent = 800, int descent = 200);
// A new symbol from a template: its kind, width, name and symmetry centre (and mirror across for breaks and ornaments).
Glyph fromTemplate(Kind k, int ascent = 800, int descent = 200);
// The usual smallest size it prints at, in points (the print check's default): 10 for text and breaks, 8 icons, 18 ornaments.
double printSizeOf(Kind k);

// A set of symbols: one font. Metrics in font units.
struct Set {
    std::string name = "My symbols";    // shown in the apps; also the font's family name
    std::string world, worldName;       // 0.3: the Writing Studio world it belongs to ("": every world, the shared library)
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

// ---- a part of a symbol: some of its outlines and lines (0.4, picking with a box and scaling what's picked)
struct Part {
    std::vector<int> contours, lines;     // indices into the glyph's
    bool empty() const { return contours.empty() && lines.empty(); }
};
// What a box (font units, any two corners) takes in: outlines and lines lying wholly inside it, or with `touching`,
// any whose drawn curve reaches into it.
Part partIn(const Glyph& g, double x0, double y0, double x1, double y1, bool touching = false);
// The box round a part's drawn curves (control points don't stretch it); a line's half-width is added.
Bounds boundsOf(const Glyph& g, const Part& part);
// A part scaled about (cx, cy). Outlines turned over by a flip are turned back so they stay filled; a line's width
// scales with the part's area (the square root of |sx·sy|), at least 1 unit.
void scale(Glyph& g, const Part& part, double sx, double sy, double cx, double cy);
// The new scales for dragging handle `handle` of box `b` to (u, v): handles 0..7 go round from the top left (0 top
// left, 1 top, 2 top right, 3 right, 4 bottom right, 5 bottom, 6 bottom left, 7 left). The opposite side stays put,
// or the middle with `fromCentre`; `keepShape` gives a corner the same scale both ways. `cx`, `cy`: the fixed point.
// A box can't go below 1 unit; dragging past the fixed side flips it.
struct Scaling { double sx = 1, sy = 1, cx = 0, cy = 0; };
Scaling scalingFor(const Bounds& b, int handle, double u, double v, bool keepShape, bool fromCentre);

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
    std::string world, worldName;             // 0.3: "" for every world
    struct Item { std::string name; std::uint32_t code = 0; std::string description; std::vector<std::string> tags; };
    std::vector<Item> glyphs;
};
// The shared folder under a user's local application data (Windows: %LOCALAPPDATA%): <it>\NorthRay\Symbols.
std::string sharedFolder(const std::string& localAppData);
// The fonts the catalogue lists, as full paths, and a stamp that changes whenever any of them (or the catalogue) does:
// the apps compare stamps to pick up new symbols without restarting.
std::vector<std::string> fontFiles(const std::string& folder);
std::string stamp(const std::string& folder);
bool publish(const Set& s, const std::string& folder, std::string* error = nullptr);
// The drawing alone (<slug>.nrglyph), not the font: kept safe while a change waits for the books' answer (0.3).
bool saveDrawing(const Set& s, const std::string& folder, std::string* error = nullptr);
std::string fontFileOf(const Set& s);   // "<slug>.ttf": the set's key in the catalogue and in Writing Studio
bool unpublish(const std::string& name, const std::string& folder, std::string* error = nullptr);
std::vector<Published> catalogue(const std::string& folder);
std::string utf8(std::uint32_t code);   // the character as UTF-8

// ---- Writing Studio and Glyph talking (0.3), through files in the shared folder
// usage.json, written by Writing Studio: which books use which symbols (by font file and character), whether each book
// is published, which sets each keeps a copy of (rather than following Glyph), and the worlds a set can belong to.
struct Usage {
    struct Use { std::string font; std::uint32_t code = 0; };
    struct Book {
        std::string id, title, world;
        bool published = false;
        std::vector<Use> uses;
        std::vector<std::string> kept;   // font files this book keeps its own copy of
        bool keeps(const std::string& font) const;
    };
    struct World { std::string id, name; };
    std::vector<Book> books;
    std::vector<World> worlds;
};
std::string usageJson(const Usage& u);
Usage usageFromJson(const std::string& json);
bool writeUsage(const Usage& u, const std::string& folder, std::string* error = nullptr);   // only when it changed
Usage readUsage(const std::string& folder);
// The books using a symbol.
std::vector<const Usage::Book*> booksUsing(const Usage& u, const std::string& font, std::uint32_t code);

// requests\<time>-<n>.json, written by Glyph and acted on (then deleted) by Writing Studio: a book keeps its copy of a
// set as it is now, or follows Glyph again. Glyph writes them before it saves a change, so a kept book keeps the old one.
struct Request { std::string book, font; bool keep = true; };
bool sendRequests(const std::vector<Request>& r, const std::string& folder, std::string* error = nullptr);
// Requests waiting, oldest first, with the file each came in (to delete once acted on).
std::vector<std::pair<std::string, Request>> pendingRequests(const std::string& folder);
void doneWith(const std::string& requestFile);

}  // namespace glyph
