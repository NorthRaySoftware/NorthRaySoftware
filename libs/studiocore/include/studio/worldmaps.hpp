#pragma once
// A world's maps (0.166): each is a plane (a sphere comes later) built from one or more pictures placed side by side,
// with views to switch between (terrain, political, an earlier era). Kept with the world as setting "worldmaps:<scope>"
// (the world's id, or "book:<id>" for a book with no world). A picture keeps its own transparency; nothing here
// touches the image.
#include <string>
#include <vector>

#include "studio/library.hpp"

namespace studio::worldmaps {

struct Piece {
    std::string id;
    std::string blob;        // the picture, in the library's blobs
    std::string name;
    double x = 0, y = 0;     // its top-left on the map, in map units (a picture's own pixels at first)
    double w = 1, h = 1;
    std::string view;        // "" shows in every view; otherwise only in that view
    // A layer (0.167) sits on the map at its own place and size: a picture (borders, roads, labels, a city drawn on a clear
    // background) or another map of the world (`submap`, with no blob), which can itself hold layers.
    bool layer = false;
    std::string attach;      // a layer is attached to the picture it sits on (0.168): it moves and scales with it, on the plane and the globe
    std::string submap;      // the map placed here ("" for a picture)
    // Where a picture sits on a globe (0.168), jigsaw fashion: its width in degrees of longitude (0 = not placed, it takes
    // the side-by-side layout and the map's own coverage), and where its middle is. Its height follows its shape.
    double globeWidth = 0, globeLon = 0, globeLat = 0;
    bool visible = true, locked = false;
    double opacity = 1;      // 0 to 1, on top of the picture's own transparency
    double fadeIn = 0;       // 0 = always shown; else it fades in as the view zooms in to this many times the whole map
    bool operator==(const Piece&) const = default;
};
struct View { std::string id, name; bool operator==(const View&) const = default; };

// A label (0.169): text floating beside the map with a line to a spot on it. The spot (x, y) is in the map's units, so it
// stays on the picture when the map is zoomed, and on the globe it is carried to the matching longitude and latitude; the
// text sits (dx, dy) screen pixels away from the spot, at the same size and sharp at any zoom. A label can be tied to a
// bible entry, which it opens.
struct Label {
    std::string id, text;
    double x = 0, y = 0, dx = 60, dy = -50;   // dy up the screen is negative; (0,0) is never stored
    std::string view;                       // "" shows in every view
    Id entry;                               // the place it names ("" = plain text)
    bool visible = true;
    bool operator==(const Label&) const = default;
};

struct Map {
    std::string id, name;
    std::string shape = "plane";   // "plane" or "sphere" (0.168)
    // A sphere's own surface (0.168): a texture (a 2:1 picture) and a colour that show wherever no picture covers it,
    // its size on the board (1 = it fills it), the way north points (degrees clockwise from up) and the axial tilt.
    std::string baseColour;        // "#RRGGBB" or "" (an unexplored grey)
    std::string baseTexture;       // a blob, or ""
    double globeSize = 1, north = 0, tilt = 0;
    // How much of the sphere the map covers (0.168): its width in degrees of longitude (360 = all the way round), and
    // where its middle sits. Its height follows its shape, so a map of one island sits on the globe at its true shape.
    double coverage = 360, centreLon = 0, centreLat = 0;
    std::string fit;               // a picture that isn't 2:1: "" keeps its shape, "stretch" fills the globe
    bool wrap = false;             // a plane that wraps east to west
    // Its scale (0.178), for measuring: how far it is round a globe (its circumference) or across a plane (its width), in
    // `unit` ("miles", "kilometres", "leagues", or the world's own word). 0 = not set.
    double size = 0;
    std::string unit = "miles";
    Id realm;                      // the realm or plane entry it belongs to ("" = the world's own)
    std::vector<Piece> pieces;     // drawn in this order, the last on top
    std::vector<View> views;
    std::vector<Label> labels;
};

struct Rect { double x = 0, y = 0, w = 0, h = 0; bool empty() const { return w <= 0 || h <= 0; } };

std::string scopeOf(const Id& world, const Id& book);   // the setting's key part
std::vector<Map> load(const Library& lib, const std::string& scope);
bool save(Library& lib, const std::string& scope, const std::vector<Map>& maps);   // none removes the setting
std::string newId();

// The pieces shown in a view ("" = the first view, or every piece when the map has none), in drawing order.
std::vector<const Piece*> shown(const Map& map, const std::string& view);   // the map's own pictures, not its layers
std::vector<const Piece*> layersShown(const Map& map, const std::string& view);   // its visible layers in this view, bottom first
// How much of a layer shows at a zoom (1 = the whole map fits): its opacity, faded in towards `fadeIn`.
double layerAlpha(const Piece& layer, double zoom);
// Attaches a layer to the topmost picture (of the view) its middle is over, or to none.
void attachByPosition(Map& map, const std::string& layerId, const std::string& view);
// A picture to draw: where (in the root map's units), how strongly, and which of the root's pieces it belongs to.
struct DrawItem { std::string pieceId, blob; Rect rect; double alpha = 1; };
// Everything to draw for a map in a view at a zoom: its pictures, then its layers, sub-maps drawn into their places
// (to a few levels deep, never a map inside itself).
std::vector<DrawItem> drawList(const std::vector<Map>& maps, const Map& map, const std::string& view, double zoom);
// Whether putting `child` as a layer on `parent` would make a map hold itself.
bool wouldCycle(const std::vector<Map>& maps, const std::string& parent, const std::string& child);
// The box round them.
Rect bounds(const Map& map, const std::string& view);
// Where a new picture of this size goes to sit beside the others: to the right of the shown pieces, at the top of them.
// A first picture goes at 0,0. `view` is the one it will be in ("" = every view).
void placeBeside(Map& map, Piece& piece, const std::string& view);
// Moves a piece, snapping its edges to the edges of the other shown pieces when within `snap` map units.
void moveSnapped(Map& map, const std::string& pieceId, double x, double y, double snap);
// A view's id after a view is removed: its pieces become "every view" is wrong, so they go with it.
bool removeView(Map& map, const std::string& viewId);

// Measuring (0.178). Distances are in the map's unit; 0 when its size isn't set.
double globeDistance(const Map& map, double lon1, double lat1, double lon2, double lat2);   // along the great circle
double planeDistance(const Map& map, const Rect& bounds, double x1, double y1, double x2, double y2);   // across a flat map
// "24901 miles", "300 leagues": the number and the word after it. False when there is no number above zero.
bool parseScale(const std::string& text, double& size, std::string& unit);
// How long it takes: a day's travel in miles for each way, turned into the map's unit when that is miles, kilometres or
// leagues (nothing otherwise, since a world's own unit has no known length).
struct Travel { std::string how; double days = 0; };
std::vector<Travel> travelTimes(double distance, const std::string& unit);
std::string formatDistance(double distance, const std::string& unit);   // "1,240 miles"
std::string formatDays(double days);                                    // "under a day", "3 days", "about 2 weeks"

// "On the map" (0.184): every label tied to `entry` on the world's maps, maps in their order. A label shown in one view
// only gives that view.
struct Spot { std::string map, mapName, label, view, viewName; };
std::vector<Spot> spotsOf(const std::vector<Map>& maps, const Id& entry);

}  // namespace studio::worldmaps
