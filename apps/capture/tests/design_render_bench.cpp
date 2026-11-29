// Not a test by itself: times the Writing card's drawing frame by frame while its cast row scrolls (0.25.1).
//   capture_design_render_bench.exe [picture] [frames]
// Prints, for each theme's card: drawing it whole every frame (as before 0.25.1, and still without the graphics
// card's shader), with where that time goes, and drawing it once as the card and its cast row apart (0.25.1).
#include "video/design_render.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

using namespace ncap;

int wmain(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::string pic;
    if (argc > 1) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, nullptr, 0, nullptr, nullptr);
        pic.resize((size_t)n);
        WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, pic.data(), n, nullptr, nullptr);
        pic.resize(pic.size() - 1);
    }
    const int frames = argc > 2 ? _wtoi(argv[2]) : 90;
    video::Placeholders v = {{"book", "The Lighthouse Keeper"},  {"chapter", "Chapter 12: The Long Night"}, {"chapterline", "3,214 words"},
                             {"today", "1,240 of 2,000 words today"}, {"status", "Draft"},          {"viewpoint", "Alex Rivera"},
                             {"place", "The harbour"},          {"storyday", "Day 4, at dawn"},      {"streamline", "640 words this stream"},
                             {"cover", pic},                    {"viewpointpic", pic},               {"placepic", pic}};
    const char* cast[] = {"Alex Rivera", "Sam", "Jordan", "Morgan", "Casey", "Riley", "Taylor", "Jamie", "Quinn", "Avery"};
    for (int i = 0; i < 10; ++i) {
        v.push_back({"cast" + std::to_string(i + 1), cast[i]});
        v.push_back({"cast" + std::to_string(i + 1) + "pic", pic});
    }
    design::Clock clock = video::clockNow(0);
    for (auto& th : design::builtInThemes()) {
        const design::Document doc = design::writingCardDesign(th.id);
        double total = 0, worst = 0;
        video::DesignPicture out;
        std::wstring err;
        video::RenderTimes sum{};
        for (int f = 0; f < frames; ++f) {
            clock.elapsedMs = 3000 + f * 33;
            const auto t0 = std::chrono::steady_clock::now();
            video::RenderTimes rt{};
            if (!video::renderDesign(doc, 1e9f, 1, v, out, err, false, clock, &rt)) {
                std::fwprintf(stderr, L"%hs: %ls\n", th.id.c_str(), err.c_str());
                return 1;
            }
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (f >= 3) total += ms, worst = std::max(worst, ms), sum.effects += rt.effects, sum.draw += rt.draw, sum.copy += rt.copy;   // after warming up
        }
        const int n = frames - 3;
        video::DesignLayers layers;
        const auto l0 = std::chrono::steady_clock::now();
        const bool apart = video::renderDesignLayers(doc, 1e9f, v, layers, err, clock);
        const double layeredMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - l0).count();
        std::printf("%-12s apart: %s, %6.2f ms once (strip %dx%d)\n", th.id.c_str(), apart ? "yes" : "no", layeredMs, layers.strip.w, layers.strip.h);
        std::printf("%-12s %4dx%-4d  %6.2f ms a frame (slowest %6.2f)  effects %5.2f  draw %5.2f  copy %5.2f\n", th.id.c_str(), out.w, out.h, total / n, worst,
                    sum.effects / n, sum.draw / n, sum.copy / n);
    }
    return 0;
}
