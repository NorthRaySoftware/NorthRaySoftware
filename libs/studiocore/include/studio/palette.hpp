// Colour palettes on bible pages (Writing Studio 0.149): named swatches, their text line, the palette files artists use
// (GIMP/Krita .gpl and Adobe .ase), and colours taken from a picture.
#pragma once
#include "studio/library.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio::palette {

using Swatch = Entry::Swatch;

// "#RRGGBB" in capitals from "#rgb", "rgb", "#rrggbb" or "rrggbb" (spaces round it allowed); "" when it isn't one.
std::string normHex(const std::string& s);
// One swatch's text: "Hair | #6B3A2A" (a swatch with no name is written "#6B3A2A").
std::string lineOf(const Swatch& s);
// The value of a "Palette colour:" line read back: "Hair | #6B3A2A", "Hair #6B3A2A", "Hair: #6B3A2A", "#6B3A2A Hair"
// or "#6B3A2A". False when it holds no colour.
bool parseLine(const std::string& value, Swatch& out);
// A palette written as a list on one line ("Hair #6B3A2A; Eyes #2E5E8C"), as the text import's "Palette:" takes.
std::vector<Swatch> parseList(const std::string& value);

// The colour's red, green and blue (0..255); false for a bad hex.
bool rgbOf(const std::string& hex, int& r, int& g, int& b);
// "R 107  G 58  B 42" and a rough "C 0  M 46  Y 61  K 58" (uncalibrated, for reference only), for the artist sheet.
std::string rgbWords(const std::string& hex);
std::string cmykWords(const std::string& hex);

// GIMP / Krita palette file. `title` is its Name: line.
std::string toGpl(const std::string& title, const std::vector<Swatch>& sw);
std::vector<Swatch> fromGpl(const std::string& text);
// Adobe Swatch Exchange (version 1.0), the swatches in a group named `title`, RGB global colours.
std::string toAse(const std::string& title, const std::vector<Swatch>& sw);
std::vector<Swatch> fromAse(const std::string& bytes);
// A palette file of either kind, by its contents ("ASEF" or "GIMP Palette").
std::vector<Swatch> fromFile(const std::string& bytes);

// Pixels (RGB, 3 bytes each, rows top down).
struct Pixels {
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgb;
};
Pixels loadPicture(const std::string& path);              // empty when it can't be read
std::string colourAt(const Pixels& px, double fx, double fy, int radius = 1);   // the average round (fx, fy), each 0..1
// Up to `n` main colours of a picture, most-used first, shades closer than about 10% merged; near-white and near-black
// backgrounds count like any other colour.
std::vector<std::string> mainColours(const Pixels& px, int n = 6);

// Swatches from `add` that `have` lacks by name (case ignored), for merging two pages.
void mergeInto(std::vector<Swatch>& have, const std::vector<Swatch>& add);

}  // namespace studio::palette
