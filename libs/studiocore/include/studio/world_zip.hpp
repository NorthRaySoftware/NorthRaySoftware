// A whole world in one ZIP file (0.157): its books and their chapters, the bible, series, plans, calendars, languages,
// pictures and fonts, in the same files the sync keeps in a repository (Library::worldFiles), plus a small manifest.
// The ZIP can be opened on another computer, kept as a copy or sent on, and brought back with importWorldZip.
// What isn't in it: saved versions of chapters, the Trash's history and other worlds' settings.
#pragma once

#include "studio/library.hpp"

#include <string>

namespace studio::worldzip {

struct Info {
    bool ok = false;
    std::string error;
    Id worldId;
    std::string name;
    std::string exportedBy;     // the app version that wrote it
    int books = 0, chapters = 0, entries = 0, pictures = 0, fonts = 0;
    bool existsHere = false;    // a world with this id is already in the library (set by inspect(lib, ...))
};

// Writes the world to `path` (made whole or not at all). `words` is the number of words in its chapters, for the report.
bool exportWorld(const Library& lib, const Id& world, const std::string& path, std::string& error, const std::string& appVersion = {});

// Looks inside without changing anything.
Info inspect(const std::string& path, const Library* lib = nullptr);

// Brings it in. `asCopy`: every id is made new, so it sits beside a world with the same id (its name ends in " (copy)"
// if one is here); otherwise the world with its id is updated from the file, and a chapter whose text differs keeps
// its old text as a saved version. Returns the world's id, or "" with `error`.
Id importWorld(Library& lib, const std::string& path, bool asCopy, std::string& error);

}  // namespace studio::worldzip
