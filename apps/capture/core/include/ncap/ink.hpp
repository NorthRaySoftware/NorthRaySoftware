// NorthRay Capture: drawing on the stream (0.30). Portable and unit-tested.
//
// Draw mode lets the streamer mark up what viewers see: a pen, a highlighter, an arrow or a box,
// drawn with the mouse (or a pen) over the preview, in canvas pixels. The strokes are one layer
// above everything in the program, so they're in the stream and the recording. They can stay until
// cleared, or fade a few seconds after each is drawn.
//
// The strokes are drawn into a canvas-sized picture here, on the CPU, with smooth edges: only when
// they change (or while one fades), which is cheap next to composing a frame.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ncap::ink {

enum class Tool { Pen, Highlighter, Arrow, Box };
inline constexpr int kTools = 4;
const char* toolKey(Tool t);     // "pen", "highlighter", "arrow", "box"
const char* toolLabel(Tool t);   // "Pen", "Highlighter", "Arrow", "Box"

struct Rgba {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
};
// The colours offered: red, yellow, green, blue, white, black.
struct NamedColour {
    const char* name;
    Rgba c;
};
const std::vector<NamedColour>& palette();
inline constexpr float kSizes[] = {4, 8, 14, 24};   // canvas pixels at 1080p; scaled with the canvas

struct Pt {
    float x = 0, y = 0;
};

struct Stroke {
    Tool tool = Tool::Pen;
    Rgba colour;
    float width = 8;          // canvas pixels
    std::vector<Pt> points;   // the pen's path; an arrow or a box uses the first and the last
    double finished = -1;     // when it was finished (seconds on the caller's clock); -1 while drawing
};

class Board {
public:
    // Seconds a finished stroke stays before fading (over one second); 0 keeps them until cleared.
    int fadeSeconds = 0;

    void begin(Tool tool, Rgba colour, float width, Pt at);
    void extend(Pt at);   // adds a point to the stroke being drawn (close points are skipped)
    void end(double now);
    bool drawing() const { return drawing_; }
    bool undo();          // the newest stroke; false if there's none
    void clear();
    // Removes strokes that have faded out; true if any went.
    bool prune(double now);

    const std::vector<Stroke>& strokes() const { return strokes_; }
    bool empty() const { return strokes_.empty(); }
    // How visible a stroke is now: 1, then down to 0 over the second after `fadeSeconds`.
    float strength(const Stroke& s, double now) const;
    // True while any stroke is part-way through fading (the picture changes every frame then).
    bool fading(double now) const;
    // Changes whenever the strokes change (for redrawing only when needed).
    std::uint64_t serial() const { return serial_; }

private:
    std::vector<Stroke> strokes_;
    bool drawing_ = false;
    std::uint64_t serial_ = 0;
};

// The segments a stroke is drawn with: the pen's path, an arrow's shaft and head, a box's sides.
std::vector<std::pair<Pt, Pt>> segments(const Stroke& s);

// Draws the board into a w×h BGRA picture (straight alpha; cleared to transparent first). A
// highlighter is see-through and doesn't darken where it crosses itself.
void render(const Board& b, double now, int w, int h, std::vector<std::uint8_t>& bgra);

// Saving the choices: "pen", "#E0566A"...
Tool toolFromKey(const std::string& key);

}  // namespace ncap::ink
