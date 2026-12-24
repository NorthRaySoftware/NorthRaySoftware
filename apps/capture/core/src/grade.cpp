#include "ncap/grade.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ncap::grade {

namespace {

struct LookInfo { Look look; const char* key; const char* label; };
const LookInfo kLookInfo[kLooks] = {
    {Look::None, "none", "None"},   {Look::Warm, "warm", "Warm"},  {Look::Cool, "cool", "Cool"},
    {Look::Vivid, "vivid", "Vivid"}, {Look::Soft, "soft", "Soft"},  {Look::Film, "film", "Film"},
    {Look::Mono, "mono", "Black and white"}, {Look::Sepia, "sepia", "Sepia"}, {Look::Night, "night", "Night"},
};

// A 3x4 affine colour transform.
struct M {
    float a[3][4];
};

M identity() {
    M m{};
    for (int i = 0; i < 3; ++i) m.a[i][i] = 1;
    return m;
}

// `second` after `first`.
M then(const M& first, const M& second) {
    M r{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) r.a[i][j] += second.a[i][k] * first.a[k][j];
        r.a[i][3] = second.a[i][3];
        for (int k = 0; k < 3; ++k) r.a[i][3] += second.a[i][k] * first.a[k][3];
    }
    return r;
}

M lerp(const M& x, const M& y, float t) {
    M r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) r.a[i][j] = x.a[i][j] + (y.a[i][j] - x.a[i][j]) * t;
    return r;
}

constexpr float kLr = 0.2126f, kLg = 0.7152f, kLb = 0.0722f;   // BT.709 luma

M saturationM(float s) {   // s = 1 unchanged, 0 grey
    M m{};
    const float l[3] = {kLr, kLg, kLb};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) m.a[i][j] = (1 - s) * l[j] + (i == j ? s : 0);
    return m;
}

M contrastM(float k) {   // about mid-grey
    M m = identity();
    for (int i = 0; i < 3; ++i) {
        m.a[i][i] = k;
        m.a[i][3] = 0.5f * (1 - k);
    }
    return m;
}

M gainM(float r, float g, float b, float add = 0) {
    M m{};
    m.a[0][0] = r, m.a[1][1] = g, m.a[2][2] = b;
    for (int i = 0; i < 3; ++i) m.a[i][3] = add;
    return m;
}

M lookM(Look l) {
    switch (l) {
        case Look::Warm: return gainM(1.08f, 1.0f, 0.88f, 0.01f);
        case Look::Cool: return gainM(0.92f, 0.99f, 1.08f);
        case Look::Vivid: return then(saturationM(1.35f), contrastM(1.08f));
        case Look::Soft: return then(contrastM(0.85f), then(saturationM(0.9f), gainM(1, 1, 1, 0.03f)));
        case Look::Film: {
            // Faded blacks, gently lowered saturation, warm highlights.
            M m = then(saturationM(0.85f), contrastM(0.92f));
            return then(m, gainM(1.04f, 1.0f, 0.95f, 0.025f));
        }
        case Look::Mono: return saturationM(0);
        case Look::Sepia: {
            M m{};
            const float rows[3][3] = {{0.393f, 0.769f, 0.189f}, {0.349f, 0.686f, 0.168f}, {0.272f, 0.534f, 0.131f}};
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) m.a[i][j] = rows[i][j] * 0.85f;
            return m;
        }
        case Look::Night: return then(saturationM(0.6f), gainM(0.75f, 0.85f, 1.05f, -0.02f));
        case Look::None: break;
    }
    return identity();
}

float clampv(float v, float lo, float hi) { return std::isfinite(v) ? std::clamp(v, lo, hi) : 0.0f; }

}  // namespace

const char* lookKey(Look l) { return kLookInfo[(int)l].key; }
const char* lookLabel(Look l) { return kLookInfo[(int)l].label; }
Look lookFromKey(const std::string& key) {
    for (const auto& i : kLookInfo)
        if (key == i.key) return i.look;
    return Look::None;
}

bool Grade::neutral() const {
    return !on || (brightness == 0 && contrast == 0 && saturation == 0 && warmth == 0 && tint == 0 && gamma == 0 &&
                   (look == Look::None || lookAmount <= 0));
}

std::string toJson(const Grade& g) {
    return nlohmann::json{{"on", g.on},         {"brightness", g.brightness}, {"contrast", g.contrast}, {"saturation", g.saturation},
                          {"warmth", g.warmth}, {"tint", g.tint},             {"gamma", g.gamma},       {"look", lookKey(g.look)},
                          {"lookAmount", g.lookAmount}}
        .dump();
}

Grade fromJson(const std::string& text) {
    Grade g;
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return g;
    auto f = [&](const char* k, float def, float lo, float hi) {
        return j.contains(k) && j[k].is_number() ? clampv(j[k].get<float>(), lo, hi) : def;
    };
    g.on = j.contains("on") && j["on"].is_boolean() && j["on"].get<bool>();
    g.brightness = f("brightness", 0, -100, 100);
    g.contrast = f("contrast", 0, -100, 100);
    g.saturation = f("saturation", 0, -100, 100);
    g.warmth = f("warmth", 0, -100, 100);
    g.tint = f("tint", 0, -100, 100);
    g.gamma = f("gamma", 0, -100, 100);
    g.look = j.contains("look") && j["look"].is_string() ? lookFromKey(j["look"].get<std::string>()) : Look::None;
    g.lookAmount = f("lookAmount", 100, 0, 100);
    return g;
}

Params params(const Grade& g) {
    Params p{};
    M m = identity();
    float gammaExp = 1;
    if (!g.neutral()) {
        // Gamma first (an exponent: 0.5 .. 2), then warmth and tint, brightness, contrast, saturation, the look.
        gammaExp = std::pow(2.0f, -g.gamma / 100.0f);
        const float w = g.warmth / 100.0f, t = g.tint / 100.0f;
        m = then(m, gainM(1 + 0.12f * w, 1 - 0.10f * t, 1 - 0.12f * w));
        m = then(m, gainM(1 + 0.06f * t * 0.5f, 1, 1 + 0.06f * t * 0.5f));
        m = then(m, gainM(1, 1, 1, g.brightness / 100.0f * 0.4f));
        m = then(m, contrastM(g.contrast >= 0 ? 1 + g.contrast / 100.0f : 1 + g.contrast / 100.0f * 0.8f));
        m = then(m, saturationM(1 + g.saturation / 100.0f));
        if (g.look != Look::None && g.lookAmount > 0) m = then(m, lerp(identity(), lookM(g.look), g.lookAmount / 100.0f));
    }
    std::memcpy(p.m, m.a, sizeof p.m);
    p.gammaExp = gammaExp;
    return p;
}

void apply(const Params& p, float& r, float& g, float& b) {
    const float c[3] = {std::pow(std::max(r, 0.0f), p.gammaExp), std::pow(std::max(g, 0.0f), p.gammaExp), std::pow(std::max(b, 0.0f), p.gammaExp)};
    float o[3];
    for (int i = 0; i < 3; ++i) o[i] = std::clamp(p.m[i][0] * c[0] + p.m[i][1] * c[1] + p.m[i][2] * c[2] + p.m[i][3], 0.0f, 1.0f);
    r = o[0], g = o[1], b = o[2];
}

const std::vector<Preset>& presets() {
    static const std::vector<Preset> p = [] {
        std::vector<Preset> v;
        auto add = [&](const char* label, float br, float co, float sa, float wa, float ti, float ga, Look l = Look::None) {
            Grade g;
            g.on = true;
            g.brightness = br, g.contrast = co, g.saturation = sa, g.warmth = wa, g.tint = ti, g.gamma = ga, g.look = l;
            v.push_back({label, g});
        };
        add("A dim room", 12, 8, 6, 4, 0, 20);
        add("Too bright", -10, 6, 0, 0, 0, -15);
        add("Too blue (cold light)", 0, 0, 0, 30, 0, 0);
        add("Too orange (warm bulbs)", 0, 0, 0, -30, 0, 0);
        add("Washed out", 0, 18, 22, 0, 0, -5);
        add("Natural, a little richer", 0, 6, 12, 4, 0, 0);
        add("Warm and cosy", 4, 4, 4, 10, 0, 5, Look::Warm);
        add("Film", 0, 0, 0, 0, 0, 0, Look::Film);
        add("Black and white", 0, 10, 0, 0, 0, 0, Look::Mono);
        return v;
    }();
    return p;
}

}  // namespace ncap::grade
