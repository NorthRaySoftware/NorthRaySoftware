// NorthRay Glyph 0.2's drawing tools, portable and tested on Linux: shapes joined, cut out and overlapped, lines outlined,
// symmetry completed, curves fitted to points, SVG files and scans turned into outlines, the print check and PNG pictures.
#pragma once

#include "glyph/glyph.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace glyph {

struct XY { double x = 0, y = 0; };
using Poly = std::vector<XY>;   // a flattened outline: straight segments only

// ---- curves
// A contour as straight segments, curves split until they stray less than `tolerance` units.
Poly flatten(const Contour& c, double tolerance = 0.5);
// A line's points as a polyline (not closed).
Poly flattenOpen(const std::vector<Point>& pts, double tolerance = 0.5);
// Curves fitted to a closed polyline (a traced edge, a joined shape): corners kept where the edge turns sharply, straight
// runs as lines, the rest as quadratic curves within `tolerance` units. Implied on-curve points (half-way between two
// control points) are left out, as TrueType does, so a smooth curve has few points to drag.
Contour fitCurves(const Poly& closed, double tolerance = 1.5, double cornerDeg = 35);

// ---- combining (non-zero fill: holes are outlines turning the other way)
enum class Combine { Join, CutOut, Overlap };
// Join: everything in `a` and `b` as one; CutOut: `a` with `b` taken out; Overlap: only where `a` and `b` both are.
// Contours not touching anything are kept exactly as drawn.
std::vector<Contour> combine(const std::vector<Contour>& a, const std::vector<Contour>& b, Combine op);
// Every overlap of a set of outlines merged (outer outlines clockwise, holes the other way).
std::vector<Contour> merged(const std::vector<Contour>& cs);

// ---- lines and symmetry
std::vector<Contour> outlineLine(const Line& l);
// The symbol's finished outlines: its contours, its lines outlined and its symmetry completed. Just the contours when it
// has neither (exactly as drawn). What the font, SVG, PNG, previews and checks use.
std::vector<Contour> outlines(const Glyph& g);
// The copies symmetry adds of one contour (not the contour itself), in the order mirror, then turns.
std::vector<Contour> symmetryCopies(const Contour& c, const Symmetry& s);
// Bakes lines and symmetry into plain contours (Outline lines / Finish the symmetry).
void bake(Glyph& g);

// ---- SVG import
struct SvgImport {
    std::vector<Contour> contours;   // placed in the em square of `set` (the SVG's box as the em, as Glyph exports it)
    std::vector<std::string> notes;  // what was left out ("2 pictures (not shapes) were left out")
    double width = 0;                // the advance the file suggests
    bool ok = false;
    std::string error;
};
SvgImport importSvg(const std::string& svgText, const Set& set);

// ---- tracing a scan
struct Gray { int w = 0, h = 0; std::vector<std::uint8_t> px; };   // 0 black .. 255 white, row by row from the top
// A picture file (PNG, JPEG, BMP, GIF, TGA) as grey, shrunk so its longer side is at most `maxSide` pixels.
bool loadGray(const std::string& path, Gray& out, int maxSide = 1200, std::string* error = nullptr);
bool loadGrayFromMemory(const std::string& bytes, Gray& out, int maxSide = 1200, std::string* error = nullptr);
// The darkness that best splits ink from paper (Otsu's method).
int autoThreshold(const Gray& g);
struct TraceOptions {
    int threshold = 128;      // darker than this is ink
    bool invert = false;      // light ink on a dark ground
    double smooth = 3;        // curve tolerance in font units (higher: smoother, fewer points)
    double speck = 4;         // marks smaller than this many pixels across are dirt, left out
    // Where the picture goes, in font units: its left, top and width (the height follows).
    double x = 0, y = 800, width = 1000;
};
std::vector<Contour> trace(const Gray& g, const TraceOptions& o);

// ---- rendering and the print check
struct Coverage { int w = 0, h = 0; std::vector<std::uint8_t> a; };   // 0 empty .. 255 covered, from the top
// The outlines drawn into a w x h box: font units (x0, y0top) at the top left, `unitsPerPx` units a pixel. Anti-aliased.
Coverage render(const std::vector<Contour>& cs, int w, int h, double x0, double y0top, double unitsPerPx);
// A PNG of the symbol `px` pixels tall (the em: ascent + descent), its width following, in `rgb` on a clear ground.
std::string png(const Glyph& g, const Set& s, int px, std::uint32_t rgb = 0x000000);

struct PrintIssue {
    enum Type { ThinLine, Gap, TinyDot, Unclosed, Outside };
    Type type = ThinLine;
    std::string text;            // "Lines about 0.15 pt thick: they may not print"
    double xMin = 0, yMin = 0, xMax = 0, yMax = 0;   // where, in font units
};
// Checks the symbol at `sizePt` (its em that many points): lines thinner than `minLinePt`, gaps and holes narrower than
// it (ink spreads and fills them), dots too small to print, outlines too small to be shapes, and for symbols set in text
// parts beyond the line's height.
std::vector<PrintIssue> checkPrint(const Glyph& g, const Set& s, double sizePt, double minLinePt = 0.25);

// ---- export of a whole set
// File names for each symbol of a set ("star.svg"), unique within the set.
std::vector<std::string> fileNames(const Set& s, const std::string& extension);

}  // namespace glyph
