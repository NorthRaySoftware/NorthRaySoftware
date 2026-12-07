#pragma once
// A map shown as a globe (0.168): the map's pictures and layers are laid onto a 2:1 world picture (equirectangular), which
// is then wrapped round a sphere. Both steps are plain pixel work, so they're tested without a window.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "studio/worldmaps.hpp"

namespace studio::globe {

struct Image {
    int w = 0, h = 0;
    std::vector<std::uint8_t> px;   // straight RGBA
    bool empty() const { return w <= 0 || h <= 0; }
};

Image decode(const std::string& bytes);                  // PNG, JPEG, GIF, BMP... (empty on failure)
bool parseColour(const std::string& hex, std::uint8_t rgb[3]);   // "#RRGGBB"

// A globe wants a 2:1 picture. True when the map's box is within `tol` of that.
bool isEquirect(const worldmaps::Rect& box, double tol = 0.05);

// The 2:1 picture of a map in a view at a zoom (layers fade by it), `width` wide and half as tall. The map's box fills it
// when it is 2:1 or the map says to stretch; otherwise it keeps its shape, centred, with the base showing round it. The
// base texture, when there is one, is laid first. `load` gives a blob's decoded picture.
Image composeTexture(const std::vector<worldmaps::Map>& maps, const worldmaps::Map& map, const std::string& view, double zoom, int width,
                     const std::function<Image(const std::string& blob)>& load);

// A plane map flattened into one picture `width` wide (its box, pictures and layers in order, transparency kept).
Image flatten(const std::vector<worldmaps::Map>& maps, const worldmaps::Map& map, const std::string& view, double zoom, int width,
              const std::function<Image(const std::string& blob)>& load);
std::string encodePng(const Image& image);   // a PNG file's bytes
// A numbered marker (a disc with a white ring and the number inside) at a pixel; for pictures that can't carry live text.
void drawMarker(Image& image, double x, double y, int number, double radius);
// Where a picture sits on the globe now, in degrees: its middle and size (a jigsaw piece's own, or what the side-by-side
// layout and the map's coverage give an unplaced one).
struct Patch { double lon = 0, lat = 0, width = 0, height = 0; };
Patch patchOf(const worldmaps::Map& map, const std::string& view, const worldmaps::Piece& piece);
// The picture (a base picture in this view) at a point of the globe, topmost first; null when none.
const worldmaps::Piece* pieceAtLonLat(const worldmaps::Map& map, const std::string& view, double lon, double lat);
// Where a label's spot is on the globe: the top picture (of the view) holding the spot carries it to its longitude and
// latitude; a spot over no picture has none (false).
bool labelLonLat(const worldmaps::Map& map, const std::string& view, const worldmaps::Label& label, double& lon, double& lat);
// The spot on the map picture for a place on the globe (the other way round); false when no picture covers it.
bool spotAtLonLat(const worldmaps::Map& map, const std::string& view, double lon, double lat, double& x, double& y);
// The point of the globe under a pixel of the globe's disc (x, y in -1..1, y up); false off the globe.
bool lonLatAt(const struct Look& look, double x, double y, double& lon, double& lat);
// Where a longitude and latitude fall on the globe's disc (x, y in -1..1, y up); false when it is on the far side.
bool project(const struct Look& look, double lon, double lat, double& x, double& y);

struct Look {
    double lon = 0, lat = 0;   // the point at the middle of the globe, degrees
    double tilt = 0;           // the axis leaned towards you, degrees (the map's axial tilt)
    double north = 0;          // north's direction, degrees clockwise from up
    std::uint8_t base[3] = {138, 143, 152};   // shows wherever the texture is clear
    bool shade = true;         // darken towards the edge, so it reads as round
};
// The sphere in a `size` square (it fills it): straight RGBA, clear outside the globe.
// `scale` magnifies the globe about its middle (1 = the globe fills the square).
Image render(const Image& texture, const Look& look, int size, double scale = 1.0);

// Where a point of the globe is in the texture (0 to 1 each way) for a pixel at (x, y) in -1..1 (y up) of the globe's
// disc, or false off the globe. Exposed for the mouse (dragging the globe) and the tests.
bool sample(const Look& look, double x, double y, double& u, double& v);

}  // namespace studio::globe
