// NorthRay Capture: colour correction for a camera or any picture source (0.29). Brightness, contrast, saturation,
// warmth, tint and gamma, then an optional look. Kept in the source's own settings ("grade"), so a camera looks the
// same in every scene. Portable and unit-tested; the GPU's frame shader (video/gpu.cpp) does the same sums per pixel
// from `params`.
#pragma once

#include <string>
#include <vector>

namespace ncap::grade {

enum class Look { None, Warm, Cool, Vivid, Soft, Film, Mono, Sepia, Night };
constexpr int kLooks = 9;
const char* lookKey(Look l);     // "none", "warm"...
const char* lookLabel(Look l);   // "Warm"
Look lookFromKey(const std::string& key);

struct Grade {
    bool on = false;
    float brightness = 0;   // -100..100
    float contrast = 0;     // -100..100
    float saturation = 0;   // -100 (grey) .. 100
    float warmth = 0;       // -100 (cooler, bluer) .. 100 (warmer, more orange)
    float tint = 0;         // -100 (greener) .. 100 (more magenta)
    float gamma = 0;        // -100 (darker mid-tones) .. 100 (lighter mid-tones)
    Look look = Look::None;
    float lookAmount = 100; // 0..100
    bool operator==(const Grade&) const = default;
    bool neutral() const;   // changes nothing
};

std::string toJson(const Grade& g);          // a JSON object
Grade fromJson(const std::string& json);     // missing or bad values take the defaults, others clamped

// What the shader is given: c = pow(c, gammaExp), then out = M * c + offset (per row), clamped to 0..1.
struct Params {
    float m[3][4];      // rows: r, g, b; the fourth column is the offset
    float gammaExp;
};
Params params(const Grade& g);

// One pixel (0..1 each), as the shader does it.
void apply(const Params& p, float& r, float& g, float& b);

// Starting points offered in the panel: name and the grade they set (looks included).
struct Preset { const char* label; Grade grade; };
const std::vector<Preset>& presets();

}  // namespace ncap::grade
