#pragma once
// A world's maps for the bible website and the printed bible (0.169). On the website a plane map is its pictures stacked in
// place (view tabs, layer tick boxes, labels as live text) and a globe is six shots (front, back, left, right, north pole,
// south pole) with their labels over them, plus a globe to turn where the browser lets a page read its own pictures. In the
// printed bible a map is a picture with numbered markers and a list of what they are.
#include <functional>
#include <string>
#include <vector>

#include "studio/library.hpp"

namespace studio::mapsite {

struct Callbacks {
    // The page's relative path for a blob (copied into the site's images); "" when it can't be.
    std::function<std::string(const std::string& blob)> picture;
    // Writes a file under the site's folder (a relative path); false when it can't.
    std::function<bool(const std::string& rel, const std::string& bytes)> write;
    // Whether an entry is shown (a reader's guide hides places not yet met), and the page for an entry.
    std::function<bool(const Id& entry)> shows;
    std::function<std::string(const Id& entry)> pageOf;
};

struct Page { std::string html; int maps = 0; };
// The body of maps.html for the world (or book's) maps; empty `html` when there are none to show.
Page buildPage(const Library& lib, const Id& world, const Id& book, const Callbacks& cb);

struct Figure {
    std::string title, png;                // the picture's PNG bytes, markers burned in
    std::vector<std::string> legend;       // "1  Port Ember", in marker order
};
// The printed bible's pictures: a plane per view, a globe per view as six shots.
std::vector<Figure> figures(const Library& lib, const Id& world, const Id& book, const std::function<bool(const Id& entry)>& shows);

}  // namespace studio::mapsite
