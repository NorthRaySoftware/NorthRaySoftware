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
    bool operator==(const Piece&) const = default;
};
struct View { std::string id, name; bool operator==(const View&) const = default; };

struct Map {
    std::string id, name;
    std::string shape = "plane";   // "plane" (later "sphere")
    bool wrap = false;             // a plane that wraps east to west
    Id realm;                      // the realm or plane entry it belongs to ("" = the world's own)
    std::vector<Piece> pieces;     // drawn in this order, the last on top
    std::vector<View> views;
};

struct Rect { double x = 0, y = 0, w = 0, h = 0; bool empty() const { return w <= 0 || h <= 0; } };

std::string scopeOf(const Id& world, const Id& book);   // the setting's key part
std::vector<Map> load(const Library& lib, const std::string& scope);
bool save(Library& lib, const std::string& scope, const std::vector<Map>& maps);   // none removes the setting
std::string newId();

// The pieces shown in a view ("" = the first view, or every piece when the map has none), in drawing order.
std::vector<const Piece*> shown(const Map& map, const std::string& view);
// The box round them.
Rect bounds(const Map& map, const std::string& view);
// Where a new picture of this size goes to sit beside the others: to the right of the shown pieces, at the top of them.
// A first picture goes at 0,0. `view` is the one it will be in ("" = every view).
void placeBeside(Map& map, Piece& piece, const std::string& view);
// Moves a piece, snapping its edges to the edges of the other shown pieces when within `snap` map units.
void moveSnapped(Map& map, const std::string& pieceId, double x, double y, double snap);
// A view's id after a view is removed: its pieces become "every view" is wrong, so they go with it.
bool removeView(Map& map, const std::string& viewId);

}  // namespace studio::worldmaps
