// NorthRay Capture (0.25): the free music collection for streams. A catalogue (music.json beside the tracks, kMusicBase) lists
// each track with its licence (CC0, public domain or CC BY 4.0), where it came from and the credit it needs. Capture
// downloads the tracks into the NorthRay media library (Music/NorthRay free music/<mood>), checks each against its
// size and SHA-256, and writes a credits file beside them. Portable and unit-tested; the window downloads.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ncap::music {

// Where the catalogue and tracks live (0.28.1): the repository's own `music` branch, read as plain files, so the music
// isn't part of the website (GitHub Pages sites are kept under 1 GB). Before 0.28.1: the website's music/ folder.
constexpr const char* kMusicBase = "https://raw.githubusercontent.com/NorthRaySoftware/NorthRaySoftware/music/";
constexpr const char* kCatalogueFile = "music.json";
constexpr std::uint64_t kMaxTrackBytes = 32ull * 1024 * 1024;

struct Track {
    std::string file;          // "Holizna - First Snow.mp3": safe as a file name, .mp3
    std::string title, artist; // as shown on stream (the artist tag carries a CC BY credit)
    std::string mood;          // "Lo-fi and chill", "Funk and jazz", "Upbeat", "Game and retro", "Classical"
    std::string licence;       // "CC0", "Public domain", "CC BY 4.0"
    std::string licenceUrl;
    std::string author;        // who made it (composer and performer for recordings of old music)
    std::string source, sourceUrl;   // where it came from
    std::string credit;        // the words a CC BY track must be shown with
    std::uint64_t size = 0;
    std::string sha256;        // lower-case hex
    int seconds = 0;
    bool needsCredit() const;  // CC BY
};

struct Collection {
    std::string name;
    int version = 0;
    std::string base;   // where its tracks are, when it says (an https address ending in /); else kMusicBase
    std::vector<Track> tracks;
};

// The catalogue: false with a reason when it isn't one, or a track isn't safe (a bad file name, size or hash).
bool parse(const std::string& json, Collection& out, std::string& error);
std::string toJson(const Collection& c);
// The track's place in the media library.
std::string libraryFolder(const Track& t);
// The address of a track on the site (its name with spaces and the like escaped).
std::string fileUrl(const Track& t, const std::string& base = kMusicBase);
// Where a collection's tracks come from: its own base, or kMusicBase.
std::string tracksBase(const Collection& c);
// Every track's credit, for a stream's description or a video's: CC BY tracks first, as their licence asks.
std::string creditsText(const Collection& c);
std::uint64_t totalBytes(const Collection& c);

}  // namespace ncap::music
