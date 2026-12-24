// NorthRay Capture: scenes from OBS Studio (0.29). Reads an OBS scene collection (the JSON file OBS keeps in
// %APPDATA%\obs-studio\basic\scenes\) and adds its scenes and sources to a Capture collection. Portable and
// unit-tested; the window picks the file and answers the questions only Windows can (which monitor a saved id
// means, how big a picture is).
//
// What comes across:
//   scenes (in OBS's order), nested scenes, groups (as Capture groups), each item's place, size, crop, rotation,
//   visibility and lock; displays, windows, game captures (as window or display captures: Capture never hooks
//   games), cameras and capture cards, pictures, slideshows, video and sound files, VLC playlists, text, colours,
//   web pages (kept for when web page sources are built), microphones, desktop audio and one program's sound;
//   volume, mute and which tracks a sound goes to; and these filters: chroma and colour key, colour correction,
//   crop, gain, noise gate, noise suppression, compressor, limiter and expander.
// What doesn't (listed in `notes`, in plain words): OBS plug-ins' own sources and filters, transitions, hotkeys,
// stream settings and keys (they're in OBS's profile, not its scenes, and Capture never reads keys from files).
#pragma once

#include "ncap/scenes.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ncap::obs {

// One OBS item's placement, as OBS keeps it. Turned into a Capture transform once the source's size is known.
struct Placement {
    float posX = 0, posY = 0;          // the alignment point, in OBS canvas pixels
    float scaleX = 1, scaleY = 1;
    float rotation = 0;                // degrees, clockwise, about the alignment point
    int align = 5;                     // OBS_ALIGN_* bits: 1 left, 2 right, 4 top, 8 bottom (none: centre)
    int boundsType = 0;                // 0 none, 1 stretch, 2 scale inner, 3 scale outer, 4 to width, 5 to height, 6 max only
    int boundsAlign = 0;
    float boundsX = 0, boundsY = 0;
    float cropLeft = 0, cropTop = 0, cropRight = 0, cropBottom = 0;
    float canvasScaleX = 1, canvasScaleY = 1;   // OBS canvas -> Capture canvas
};

// Whether the placement needs the source's own size (it doesn't when it's stretched into a box).
bool needsSourceSize(const Placement& p);
// The Capture transform for a source of this size (canvas pixels, top-left, rotation about the centre).
Transform place(const Placement& p, float sourceW, float sourceH);

// OBS's "Title:Class:program.exe" window strings, with ':' written as "#3A".
struct WindowRef { std::string title, windowClass, exe; };
WindowRef parseWindow(const std::string& obsWindow);

// OBS colours are 0xAABBGGRR. "#RRGGBB" (or "#RRGGBBAA" when not opaque).
std::string colourFromObs(std::uint32_t abgr);

// Answers only the running app can give. Each may be left empty.
struct Resolver {
    // OBS's monitor (its index, or its device id on newer versions) -> Capture's "monitor" setting ("\\.\DISPLAY1"),
    // or "" for the main one. `size` gets its resolution when known.
    std::function<std::string(int index, const std::string& obsId, float& w, float& h)> monitor;
    // A camera's name and device path from OBS -> Capture's "device" setting (its link), or "" if it isn't here.
    std::function<std::string(const std::string& name, const std::string& path)> camera;
    // A picture file's size; false if it can't be read.
    std::function<bool(const std::string& file, float& w, float& h)> pictureSize;
};

struct Options {
    int obsCanvasW = 0, obsCanvasH = 0;   // OBS's base canvas (from its profile); 0 = the same as Capture's
    bool soundSources = true;             // add OBS's sound sources (Capture's sound sources are heard in every scene)
};

// An item whose size isn't known until its source runs (a window, a camera, text): the window places it then.
struct Pending {
    Id scene, item;
    Placement placement;
};

struct Result {
    std::vector<Id> scenes;          // the scenes added, in OBS's order
    int sources = 0;                 // sources added
    std::string collectionName;      // OBS's name for it
    std::string currentScene;        // the scene OBS had live (Capture's id), if it came across
    std::vector<Pending> pending;
    std::vector<std::string> notes;  // what didn't come across, or came across differently, in plain words
};

// Adds the OBS collection in `json` to `into`. Scene names that clash get a number ("Gaming 2"). False with
// `error` (and `into` unchanged) if it isn't an OBS scene collection.
bool importCollection(const std::string& json, SceneCollection& into, const Resolver& resolver, const Options& options,
                      Result& result, std::string& error);

// OBS's base canvas from a profile's basic.ini text ("[Video]" BaseCX / BaseCY); false if it isn't there.
bool canvasFromProfile(const std::string& basicIni, int& w, int& h);

}  // namespace ncap::obs
