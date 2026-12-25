// NorthRay Capture: finding the person in a camera picture (0.33), for background blur or removal without a
// green screen, and for auto-framing.
//
// The network is Google's MediaPipe Selfie Segmenter (landscape, 256×144, Apache 2.0), turned into Capture's own
// small file (resources/models/person.nrseg) by tools/capture/export-segmenter.py. Capture runs it itself on the
// processor: about a dozen kinds of operation, so no machine-learning runtime is needed, it behaves the same on
// every PC, and it can be tested here. Portable and unit-tested; the camera source (video/sources.cpp) runs it on
// a thread of its own and the graphics card does the blur and the cut-out.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ncap::segment {

// ------------------------------------------------------------------ the network

class Network {
public:
    // From the .nrseg file's bytes. False (with a reason) if it isn't one or uses something unknown.
    bool load(const std::uint8_t* data, std::size_t size, std::string& error);
    bool loaded() const { return !ops_.empty(); }
    int inputWidth() const { return inW_; }
    int inputHeight() const { return inH_; }
    // `rgb`: inputHeight × inputWidth × 3, rows top first, 0..1. `mask`: inputHeight × inputWidth, how likely each
    // pixel is the person (0..1).
    void run(const float* rgb, float* mask);

private:
    struct Op {
        int type = 0;
        int in[2] = {-1, -1};
        int out = 0;
        int h = 0, w = 0, c = 0;   // the output's size
        int stride = 1, pad = 0, act = 0, alignCorners = 0, halfPixel = 0;
        int kO = 0, kH = 0, kW = 0, kI = 0;   // the weights' shape as stored
        std::vector<float> weights, bias;
    };
    struct Tensor { int h = 0, w = 0, c = 0; std::vector<float> v; };
    std::vector<Op> ops_;
    std::vector<Tensor> t_;
    int inW_ = 0, inH_ = 0, inC_ = 0, output_ = 0;
};

// The model Capture ships with (compiled in from resources/models/person.nrseg).
const std::uint8_t* bundledModel(std::size_t& size);

// The network's input from a BGRA picture (the camera's), each input pixel the average of the pixels it covers.
// `out` gets inH × inW × 3.
void inputFromBgra(const std::uint8_t* bgra, int w, int h, int stride, int inW, int inH, std::vector<float>& out);

// One byte per pixel (0..255), for the graphics card, with the previous mask blended in to keep the edge from
// flickering: `keep` (0..1) of the old one stays. `prev` may be empty (the first frame).
void toBytes(const std::vector<float>& mask, std::vector<std::uint8_t>& prev, float keep);

// ------------------------------------------------------------------ what the camera does with it

enum class Background { Keep, Blur, Remove };
const char* backgroundKey(Background b);   // "keep", "blur", "remove"
Background backgroundFromKey(const std::string& k);

struct Effect {
    Background background = Background::Keep;
    int blur = 2;               // 1 light, 2 medium, 3 strong
    int edge = 2;               // 1 sharp, 2 soft, 3 softer: how gradually the person fades into the background
    bool framing = false;       // auto-framing: follow the person, zoomed in
    int zoom = 2;               // 1 a little, 2 medium, 3 close
    bool operator==(const Effect&) const = default;
    bool active() const { return background != Background::Keep || framing; }
};
std::string toJson(const Effect& e);
Effect fromJson(const std::string& json);   // missing or bad values take the defaults, others clamped

// The blur's radius in pixels of a quarter-size copy, and the cut-out's edge (smoothstep from lo to hi).
float blurRadius(int level);
void edgeRange(int level, float& lo, float& hi);

// ------------------------------------------------------------------ auto-framing

struct Box { float x = 0, y = 0, w = 1, h = 1; };   // a part of the picture, 0..1 of its width and height

// Where the person's head and shoulders are: the upper part of the mask's pixels above half (from the top of them,
// about half their height, as wide as that part is), or false when there's hardly anyone.
bool personBox(const std::vector<float>& mask, int w, int h, Box& out);

// The part of the picture to show for head and shoulders in `person`: the picture's own shape, `zoom` (1..3)
// deciding how much room is left round them, a little room over the head, inside the picture.
Box frameFor(const Box& person, int zoom, float pictureAspect);

// Eases the shown box towards the wanted one, so the camera glides instead of jumping, and ignores small moves.
class Framer {
public:
    // `dt` seconds since the last call; `found` false when nobody was found (the view drifts back out).
    Box step(const Box& wanted, bool found, float dt);
    Box current() const { return cur_; }
    void reset() { cur_ = {}; target_ = {}; lost_ = 0; }

private:
    Box cur_, target_;
    float lost_ = 0;
};

}  // namespace ncap::segment
