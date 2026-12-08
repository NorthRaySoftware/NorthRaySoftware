// NorthRay Drawing's portable core (suite 0.193, Drawing 0.1). No Windows code; tested on Linux.
//
// A drawing is a stack of layers over a paper colour. Raster layers keep their pixels in 64-pixel tiles shared between
// the document and its undo history (copy-on-write), so unlimited undo costs only the tiles each step changed. Vector
// layers keep shapes (lines, rectangles, ellipses, strokes, curved labels, compass roses, scale bars) and draw them
// when shown. Each layer has a blend mode, an opacity and an optional mask; a selection limits painting.
//
// Everything is drawn here in software (premultiplied RGBA, 8 bits): brushes with pressure, map brushes (coast, river,
// mountains, hills, forest), filled and stroked outlines with anti-aliasing, text from a font file (FreeType) along a
// path, flood fill, and the composite. The app only shows the pixels. Files: .nrdraw (a zip of JSON and PNG layers,
// with the timelapse), PNG export and an animated GIF of the timelapse.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace draw {

// ---------------------------------------------------------------- basics

struct Rgba {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;   // straight (not premultiplied)
    bool operator==(const Rgba& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
};
Rgba hex(const std::string& s);           // "#RRGGBB" or "#RRGGBBAA"; black if unreadable
std::string hex(const Rgba& c);           // "#RRGGBB", or "#RRGGBBAA" when not opaque

struct Pt {
    float x = 0, y = 0;
    float pressure = 1;                   // 0..1; 1 for a mouse or a finger
};

struct IRect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // [x0, x1) × [y0, y1)
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    int w() const { return x1 - x0; }
    int h() const { return y1 - y0; }
    IRect unite(const IRect& o) const;
    IRect intersect(const IRect& o) const;
    IRect grow(int by) const { return {x0 - by, y0 - by, x1 + by, y1 + by}; }
};

// ---------------------------------------------------------------- tiled pixels (copy-on-write)

constexpr int kTile = 64;

// C channels per pixel (4: premultiplied RGBA; 1: a mask). A missing tile reads as `blank` in every channel.
template <int C>
struct Tiled {
    using Tile = std::array<std::uint8_t, kTile * kTile * C>;
    int w = 0, h = 0, tw = 0, th = 0;
    std::uint8_t blank = 0;
    std::vector<std::shared_ptr<const Tile>> tiles;

    void resize(int width, int height, std::uint8_t blankValue = 0);
    bool sized() const { return w > 0 && h > 0; }
    // The tile holding (x, y), or null when it's blank.
    const Tile* tileAt(int tx, int ty) const { return tiles[(std::size_t)ty * tw + tx].get(); }
    // A pixel (C bytes): null when blank.
    const std::uint8_t* at(int x, int y) const;
    // A tile to change: copied first if the history shares it, made (blank) if missing.
    Tile& edit(int tx, int ty);
    std::uint8_t* editPixel(int x, int y);
    void clear() { for (auto& t : tiles) t.reset(); }
    // Drops tiles that are entirely blank (after erasing), so they cost nothing.
    void compact();
    // Reads a rectangle into a packed buffer (w*h*C), blank where there are no tiles.
    void read(const IRect& r, std::vector<std::uint8_t>& out) const;
    void write(const IRect& r, const std::uint8_t* in);   // a packed buffer back
    bool sameTiles(const Tiled& o) const { return tiles == o.tiles; }
};
using Pixels = Tiled<4>;
using Mask = Tiled<1>;

// ---------------------------------------------------------------- coverage (anti-aliased shapes)

// How much of each pixel a shape covers (0..255), over its bounding box.
struct Coverage {
    IRect box;
    std::vector<std::uint8_t> a;   // box.w() * box.h()
    std::uint8_t at(int x, int y) const;
    bool empty() const { return box.empty(); }
};
using Polygon = std::vector<Pt>;   // pressure unused

// Fills polygons (non-zero winding: holes need the opposite direction), anti-aliased, clipped to `clip`.
Coverage fill(const std::vector<Polygon>& polys, const IRect& clip);
// The outline of a line through `pts` as polygons all wound the same way (round joins and ends); width per point =
// width * pts[i].pressure when `usePressure`.
std::vector<Polygon> strokeOutline(const std::vector<Pt>& pts, float width, bool usePressure = false);
Polygon ellipsePolygon(float cx, float cy, float rx, float ry, int segments = 0);
Polygon rectPolygon(float x0, float y0, float x1, float y1);
Polygon reversed(Polygon p);
float signedArea(const Polygon& p);
// Grows coverage outwards by `radius` pixels (a soft halo behind map labels).
Coverage dilate(const Coverage& c, int radius, const IRect& clip);
void combine(Coverage& into, const Coverage& add);   // the larger of the two, over both boxes

// ---------------------------------------------------------------- layers and the document

enum class Blend { Normal, Multiply, Screen, Overlay, Darken, Lighten, Add, Difference, SoftLight };
const std::vector<std::pair<Blend, const char*>>& blendModes();   // with their names ("Multiply")
const char* blendKey(Blend b);                                     // "multiply"
Blend blendFromKey(const std::string& k);

struct Shape {
    enum class Kind { Line, Rect, Ellipse, Stroke, Polygon, Label, Compass, ScaleBar };
    Kind kind = Kind::Line;
    std::vector<Pt> pts;     // Line: 2; Rect, Ellipse: 2 corners; Stroke, Polygon: the points; Label: its path (2 or more);
                             // Compass: centre, then a point on its rim; ScaleBar: its two ends
    Rgba stroke{24, 24, 24, 255};
    Rgba fill{0, 0, 0, 0};   // a = 0: none
    float width = 4;
    // Labels and scale bars
    std::string text;        // a label's words; a scale bar's length and units ("100 leagues")
    std::string font;        // the font file
    float size = 32;         // text height in pixels
    bool halo = true;        // a paper-coloured halo behind a label, so it reads over the map
    int divisions = 4;       // a scale bar's divisions
    IRect bounds() const;    // roughly, for redraws and picking
};
const char* shapeKey(Shape::Kind k);
Shape::Kind shapeFromKey(const std::string& k);

struct Layer {
    std::uint32_t id = 0;
    std::string name;
    enum class Kind { Raster, Vector } kind = Kind::Raster;
    Blend blend = Blend::Normal;
    float opacity = 1;
    bool visible = true, locked = false, alphaLock = false;
    Pixels pixels;                  // raster layers
    std::vector<Shape> shapes;      // vector layers
    bool hasMask = false, maskOn = true;
    Mask mask;                      // white shows the layer, black hides it (blank tiles are white)
};

struct Document {
    int w = 0, h = 0;
    Rgba paper{255, 255, 255, 255};   // a = 0: transparent
    std::vector<Layer> layers;        // bottom first
    std::uint32_t nextId = 1;
    bool hasSelection = false;
    Mask selection;                   // 255 selected; blank tiles are unselected
    bool map = false;                 // made in map mode
    std::string title;
    // Where it belongs in a Writing Studio library (set by the app): an Artwork id, or a place's entry id for its map.
    std::string artworkId, mapEntryId;
    std::string pieceKey;   // 0.1.2: a picture on one of Writing Studio's world maps being edited: "scope,map,piece"
    // Bible pages this drawing is linked to (0.2, Writing Studio 0.151): their palettes open in the colour panel.
    std::vector<std::string> pageIds;
};

Document newDocument(int w, int h, Rgba paper = {255, 255, 255, 255}, bool map = false);
Layer& addLayer(Document& d, Layer::Kind kind, const std::string& name, int at = -1);   // at: index; -1 on top
int layerIndex(const Document& d, std::uint32_t id);
Layer* layerById(Document& d, std::uint32_t id);
// A copy of the layer above it, or merged into the one below (vector layers are drawn into pixels first).
Layer& duplicateLayer(Document& d, int index);
bool mergeDown(Document& d, int index);
void flattenVector(Layer& l, int w, int h);   // a vector layer becomes a raster one
void resizeCanvas(Document& d, int w, int h, int offsetX, int offsetY);   // pixels move by the offset; what's outside is cut

// ---------------------------------------------------------------- drawing into pixels

enum class PaintMode { Normal, Erase, Behind };
// Paints `cov` in `colour` (straight) at `opacity` into pixels: limited by the selection when there is one, and keeping
// the pixels' alpha when `alphaLock`. Returns the changed area.
IRect paint(Pixels& px, const Coverage& cov, Rgba colour, float opacity, PaintMode mode, const Mask* selection = nullptr,
            bool alphaLock = false);
// The same into a mask: `value` 255 reveals, 0 hides.
IRect paintMask(Mask& m, const Coverage& cov, std::uint8_t value, float opacity, const Mask* selection = nullptr);

// A vector layer's shapes drawn into pixels.
void renderShapes(const std::vector<Shape>& shapes, Pixels& out, Rgba paper, const IRect& area);
// Picking: the topmost shape under (x, y) within `tolerance` pixels, or -1.
int shapeAt(const std::vector<Shape>& shapes, float x, float y, float tolerance);

// ---------------------------------------------------------------- brushes

struct Brush {
    enum class Kind { Pen, Pencil, Soft, Airbrush, Marker,
                      // map mode
                      Coast, River, Mountains, Hills, Forest, Road };
    Kind kind = Kind::Pen;
    float size = 12;                // diameter in pixels
    float opacity = 1;
    float hardness = 0.9f;          // 0 soft edge .. 1 hard
    float spacing = 0.12f;          // between dabs, as a part of the size
    float smoothing = 0.3f;         // 0 none .. 1 very smooth (the line lags behind)
    bool pressureSize = true, pressureOpacity = false;
    bool erase = false;
    // Map brushes
    int ripples = 0;                // coast: water lines on the left (-1), right (1) or none (0) of the way you drew
    std::uint32_t seed = 1;
};
const char* brushKey(Brush::Kind k);
Brush::Kind brushFromKey(const std::string& k);
const char* brushName(Brush::Kind k);
bool isMapBrush(Brush::Kind k);
Brush presetFor(Brush::Kind k);     // sensible starting settings

// One brush stroke on a layer's pixels (or its mask). The stroke is drawn from the pixels as they were when it began, so
// dabs within one stroke never build up beyond its opacity (except the airbrush, which does).
class Stroke {
public:
    Stroke(const Brush& b, Rgba colour, const Pixels& before, const Mask* selection, bool alphaLock);
    Stroke(const Brush& b, std::uint8_t maskValue, const Mask& maskBefore, const Mask* selection);   // painting a mask
    // Adds input; returns the area to redraw. Map brushes only grow a guide until finish().
    IRect add(Pt p, Pixels* px, Mask* mask);
    IRect finish(Pixels* px, Mask* mask);
    const std::vector<Pt>& path() const { return smoothed_; }   // for map brushes' guide line
    bool isMap() const { return isMapBrush(brush_.kind); }
    Rgba paper{255, 255, 255, 255};   // what a mountain's face is filled with (the document's paper)

private:
    Brush brush_;
    Rgba colour_;
    std::uint8_t maskValue_ = 255;
    bool onMask_ = false;
    Pixels before_;
    Mask maskBefore_;
    const Mask* selection_ = nullptr;
    bool alphaLock_ = false;
    Mask strength_;                   // per pixel, the most any dab has given it
    std::vector<Pt> raw_, smoothed_;
    float carry_ = 0;                 // distance left over to the next dab
    bool started_ = false;
    IRect dab(float x, float y, float pressure);
    IRect apply(const IRect& r, Pixels* px, Mask* mask);
};

// The shapes a map brush makes along a path (coast, river, mountains, hills, forest, road): filled outlines in the
// colour given, and paper-coloured fills (a mountain's face hides what's behind it).
struct MapPart { std::vector<Polygon> polys; bool paperFill = false; float opacity = 1; };
std::vector<MapPart> mapBrushParts(const Brush& b, const std::vector<Pt>& path);

// ---------------------------------------------------------------- selections and fills

enum class SelectOp { Replace, Add, Subtract };
void select(Document& d, const Coverage& cov, SelectOp op);
void selectAll(Document& d);
void selectNone(Document& d);
void invertSelection(Document& d);
IRect selectionBounds(const Document& d);
// Flood fill: the area of similar colour around (x, y), from the layer's pixels or from everything shown.
Coverage floodArea(const Document& d, int layer, int x, int y, int tolerance, bool sampleAll);
// Moves a layer's pixels (inside the selection, if any) by whole pixels; the selection moves too.
IRect moveSelection(Document& d, int layer, int dx, int dy);
IRect clearSelection(Document& d, int layer);
IRect fillSelection(Document& d, int layer, Rgba colour);

// ---------------------------------------------------------------- the composite

// A vector layer's pixels, drawn when its shapes change (kept per layer id by the caller).
struct VectorCache {
    std::uint32_t layer = 0;
    std::size_t version = 0;
    Pixels pixels;
};
std::size_t shapesVersion(const std::vector<Shape>& shapes);   // changes when the shapes do
// Brings the caches up to date with the document's vector layers (drawing only those whose shapes changed).
void updateCaches(const Document& d, std::vector<VectorCache>& caches);
// Every visible layer over the paper, as straight RGBA for the area (w*h*4). Transparent paper stays transparent (the
// app draws a checkerboard behind). Vector layers come from `caches` when given and current, else are drawn for the area.
void composite(const Document& d, const IRect& r, std::vector<std::uint8_t>& rgba, const std::vector<VectorCache>* caches = nullptr);
Rgba sample(const Document& d, int x, int y, const std::vector<VectorCache>* caches = nullptr);

// ---------------------------------------------------------------- undo

// Unlimited undo: each step keeps the document as it was (tiles are shared, so a step costs only what it changed).
class History {
public:
    void push(const Document& before, const std::string& what);   // call before changing the document
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    std::string undoName() const { return undo_.empty() ? std::string() : undo_.back().what; }
    std::string redoName() const { return redo_.empty() ? std::string() : redo_.back().what; }
    bool undo(Document& d);
    bool redo(Document& d);
    std::size_t steps() const { return undo_.size(); }
    void clear() { undo_.clear(); redo_.clear(); }
    // Bytes held only by the history (tiles not in the document): shown in the app as what undo costs.
    std::size_t bytes(const Document& d) const;

private:
    struct Step { Document doc; std::string what; };
    std::vector<Step> undo_, redo_;
};

// ---------------------------------------------------------------- timelapse

// Small pictures of the drawing as it grows, one per step (at most 1 a second unless forced), saved with the file.
struct Timelapse {
    std::vector<std::string> frames;   // PNG
    std::int64_t lastMs = -1000000;
    int maxSide = 720;
    bool on = true;
    void capture(const Document& d, std::int64_t nowMs, bool force = false);
};
// The timelapse as an animated GIF (each frame `delayMs`, the last held longer).
std::string timelapseGif(const Timelapse& t, int delayMs = 80);

// ---------------------------------------------------------------- pictures and files

// PNG from straight RGBA; the drawing flattened as PNG (its own size, or scaled to fit `maxSide`).
std::string encodePng(int w, int h, const std::uint8_t* rgba);
std::string flattenPng(const Document& d, int maxSide = 0);
// PNG, JPEG, BMP, GIF (first frame) or TGA to straight RGBA.
bool decodeImage(const std::string& bytes, int& w, int& h, std::vector<std::uint8_t>& rgba);
// A picture as a new raster layer (centred; scaled down to fit when larger than the canvas and `fit`).
Layer& addPictureLayer(Document& d, const std::string& name, int w, int h, const std::vector<std::uint8_t>& rgba, bool fit);
// A new document from a picture (Edit in NorthRay Drawing on a picture with no drawing of its own).
Document documentFromPicture(int w, int h, const std::vector<std::uint8_t>& rgba, const std::string& title);

constexpr int kMaxSide = 12000;          // pixels a side
constexpr std::size_t kMaxFileBytes = 1024u * 1024u * 1024u;

// .nrdraw: a zip with drawing.json, a PNG per raster layer and mask, preview.png and timelapse/*.png.
std::string saveFile(const Document& d, const Timelapse* t);
bool loadFile(const std::string& bytes, Document& d, Timelapse* t, std::string& error);

// ---------------------------------------------------------------- text (labels)

// A text's outline in a font file at `size` pixels: polygons in text space (baseline at y = 0, starting at x = 0),
// with each character's advance. Empty when the font can't be read.
struct TextShape { std::vector<std::vector<Polygon>> glyphs; std::vector<float> advances; float width = 0; };
TextShape textShape(const std::string& fontFile, const std::string& text, float size);
// Text laid along a path (centred on it), each character turned to follow it.
std::vector<Polygon> textOnPath(const TextShape& t, const std::vector<Pt>& path);
// The fonts tried when a label's own can't be read (set by the app: its folder of system fonts).
void setFallbackFonts(const std::vector<std::string>& files);

}  // namespace draw
