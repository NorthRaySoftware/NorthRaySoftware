// Page targets and the spine's width (Writing Studio 0.185).
//
// A book and each of its chapters can have a target in typeset pages beside the target in words. The pages are counted
// from the book set with its own Typesetting design (typeset::typesetBook), so the typeface, size, trim, margins,
// leading and chapter openings all count. The spine estimate comes from the same page count, the paper's thickness and
// the binding. Portable and unit-tested; the app sets the book on a worker thread and shows the results.
#pragma once

#include "studio/library.hpp"
#include "studio/typeset.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace studio::pagetargets {

// ------------------------------------------------------------------ counting pages

struct Counts {
    bool ok = false;
    int total = 0;                          // every page of the printed book, front matter and blanks included
    std::map<std::string, int> byNode;      // pages per part or chapter (its scenes' pages count as the chapter's)
};
Counts count(const typeset::Book& book);
// A chapter's pages, from the counts: its own, plus (for a part) the chapters inside it.
int pagesOf(const Library& lib, const Counts& counts, const Id& node);

// ------------------------------------------------------------------ targets

// The book's target in pages (0 = none), kept in the plan beside the target in words ("plan:<book>" targetPages).
std::int64_t bookTargetPages(const Library& lib, const Id& book);
void setBookTargetPages(Library& lib, const Id& book, std::int64_t pages);

// How far along a target is: 0..1 and beyond (1.3 when it's past by 30%). 0 when there's no target.
double share(std::int64_t now, std::int64_t target);
int percent(std::int64_t now, std::int64_t target);   // rounded down, so 99.6% still reads 99%

// ------------------------------------------------------------------ the spine

enum class Binding { Paperback, Hardback };
// Paper as printers describe it: how many pages make an inch of thickness (PPI). Built in: white (444), cream (400) and
// thick (333), typical of print-on-demand white, cream and heavier stock; "own" uses the PPI given.
struct PaperKind { const char* id; const char* name; double ppi; };
const std::vector<PaperKind>& papers();
// A hardback's boards and the cloth wrapped round them add to the page block: this much, in inches (an estimate).
inline constexpr double kHardbackBoards = 0.25;

struct SpineSettings {
    std::string paper = "white";   // a PaperKind id, or "own"
    double ownPpi = 0;             // pages per inch, for "own"
    Binding binding = Binding::Paperback;
};
// Kept per book in the setting "spine:<book>"; with nothing saved the paper follows the book's paperback edition.
SpineSettings spineSettings(const Library& lib, const Id& book);
void setSpineSettings(Library& lib, const Id& book, const SpineSettings& s);
double ppiOf(const SpineSettings& s);

struct Spine {
    int pages = 0;
    double inches = 0, mm = 0;
    bool roomForWords = false;     // 0.25 in or more: wide enough for the title and author on the spine
};
Spine spine(int pages, const SpineSettings& s);
// "18.3 mm (0.72 in)"
std::string spineText(const Spine& s);

}  // namespace studio::pagetargets
