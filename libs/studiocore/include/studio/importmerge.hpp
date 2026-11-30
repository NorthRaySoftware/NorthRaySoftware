// What every import shares (0.132): the date a file was exported, written into it and read back, so an import can say
// which pages in the project were edited since; and how alike two texts are, for noticing a likely rename.
#pragma once

#include "studio/library.hpp"

#include <string>

namespace studio::merge {

// "2026-11-30 17:42 UTC" for a time.
std::string stamp(Time t);
// The line exports start with or carry: "Exported: 2026-11-30 17:42 UTC".
std::string exportedLine(Time t);
// The export date written in a file ("Exported: …", or "exported …" inside a header), in its first 40 lines; 0 if none.
Time exportedAt(const std::string& text);
// How alike two texts are, 0 to 1: the share of their words (three letters or more, any case) they have in common.
double similarity(const std::string& a, const std::string& b);
// Words of three letters or more in a text.
int wordCount(const std::string& text);
// A name as compared for "the same thing": lower case, curly apostrophes straight, spaces squeezed.
std::string nameKey(const std::string& name);

}  // namespace studio::merge
