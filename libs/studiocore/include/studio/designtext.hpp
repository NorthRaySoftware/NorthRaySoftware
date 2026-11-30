// Writing Studio 0.123: a book's Typesetting design as a readable text file, to bring the same look to another book
// (a whole series, say). Trim, typeface, sizes, margins, chapter openings, scene breaks, viewpoint icons and the chapter
// date format, a line each ("Typeface: Crimson Text"). Portable and unit-tested.
#pragma once

#include "studio/chapter_dates.hpp"
#include "studio/typeset.hpp"

#include <string>
#include <vector>

namespace studio::typeset {

// `fonts`: the families there are, to write a typeface by its name rather than its folder.
std::string designText(const Design& d, const dates::Format& f, const std::string& bookTitle, const std::vector<FontFamilyInfo>& fonts);

struct DesignRead {
    Design design;                       // the base with the file's lines applied
    dates::Format dates;
    std::vector<std::string> changes;    // "Typeface: Crimson Text → Lora", for the question before importing
    std::vector<std::string> unread;     // lines not understood, or values not allowed (left as they were)
    bool recognised = false;             // at least one line of a design
};
// Lines the file doesn't have leave the base as it is. A typeface not among `fonts` is listed in `unread`.
DesignRead readDesignText(const std::string& text, const Design& base, const dates::Format& baseDates, const std::vector<FontFamilyInfo>& fonts);

}  // namespace studio::typeset
