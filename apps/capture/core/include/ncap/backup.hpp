// NorthRay Capture: everything the person has set up, in one backup file (0.29). Portable, so it's tested on
// every platform; the window only chooses the file and says what happened.
//
// A backup is a zip ("NorthRay Capture backup 2026-12-24.zip") holding:
//   manifest.json          what it is, when and by which version it was made, what's in it, and the NorthRay folder
//                          it came from (so file paths in scenes can be moved to this PC's on restore)
//   Capture/...            Capture's own folder: settings.json, scenes\ (collections, with their designs), profiles\,
//                          notes.txt, Reports\ and any other settings file Capture keeps there
//   Shared/brand.json      the brand kit, and its fonts and logo (Shared/Brand/...)
//   Shared/profile.json    the details templates fill in (socials and the like), shared by the NorthRay apps
//   Library/...            the NorthRay media library, only if the person chose to include it (it can be large)
// Never in it: stream keys (they stay in Windows Credential Manager on this PC), logs, audio plug-ins (programs: they
// are approved one by one on each PC), recordings, and anything left from an earlier restore.
//
// Restoring is in two steps, as in NorthRay Browser, so nothing is replaced while Capture has it open: `unpack` checks
// a backup and puts it in Capture's Restore folder; the next start-up's `applyPending` moves what it replaces into a
// "Before restore ..." folder (so it can be got back) and moves the backup's files into place.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ncap::backup {

// Where things are on this PC.
struct Places {
    std::filesystem::path capture;    // %LOCALAPPDATA%\NorthRay\Capture
    std::filesystem::path northray;   // %LOCALAPPDATA%\NorthRay (brand.json, Brand\, profile.json, Library\)
};

struct Options {
    bool library = false;      // include the media library
    std::string appVersion;    // "0.29.0"
    std::string made;          // "2026-12-24 14:05"
};

struct Manifest {
    int version = 0;
    std::string app, kind, appVersion, made;
    std::string fromFolder;    // the NorthRay folder it was made from ("C:\Users\Sam\AppData\Local\NorthRay")
    bool library = false;
    int files = 0;
    std::uint64_t bytes = 0;   // before compression
};

// One file a backup would hold: its name inside the zip and where it is now.
struct Entry {
    std::string name;
    std::filesystem::path file;
    std::uint64_t bytes = 0;
};

// What a backup made now would hold (for the size shown before saving, and for `make`).
std::vector<Entry> collect(const Places& places, bool library);
// The media library's size in bytes (0 when there's none).
std::uint64_t librarySize(const Places& places);

// Writes a backup to `out` (through `<out>.part`, renamed when complete).
bool make(const Places& places, const std::filesystem::path& out, const Options& options, std::string& error,
          Manifest* made = nullptr);

// Reads and checks a backup and unpacks it into Capture's Restore folder, ready for the next start-up. File paths in
// its scenes and settings that pointed into the NorthRay folder it was made from are moved to this PC's.
bool unpack(const std::filesystem::path& zip, const Places& places, Manifest& manifest, std::string& error);

// At start-up, before settings or scenes are read: finishes a restore that's waiting. Returns false with `error` set if
// one was waiting and couldn't be finished (nothing is half-replaced: what was moved is put back). `keptIn` gets the
// folder the replaced files went to.
bool applyPending(const Places& places, std::string& error, std::filesystem::path* keptIn = nullptr, const std::string& stamp = "");
bool pending(const Places& places);
void cancelPending(const Places& places);

// Whether a name inside a backup is one a backup may hold (never a path that climbs out, never a program).
bool allowedEntry(const std::string& name);

// Replaces every mention of the folder `from` with `to` inside JSON text, where paths are written with doubled
// backslashes. Windows paths are matched without regard to case. Returns how many were replaced.
int relocatePaths(std::string& jsonText, const std::string& from, const std::string& to);

}  // namespace ncap::backup
