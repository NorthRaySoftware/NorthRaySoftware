// A world kept as a folder of plain text files (0.183), beside the library, so it can be read and changed with any text
// editor or tool, and every change made on either side reaches the other.
//
//   README.md                      what the folder holds, in a few lines
//   <Book title>/001 Title.md      one file per chapter or scene, in reading order: a small header (title, status,
//                                  summary, id) and the text as Markdown
//   <Book title>/Plan.md           the plan (outline, threads, set-ups), as the Studio's plan Markdown
//   <Book title>/Comments.md       comments, as the Studio's comment text
//   Bible/<Kind>.md                the bible's pages, one file per kind, as the Studio's exact Markdown (pictures in
//                                  Bible/pictures)
//   Languages/<Name>.md            each language as Markdown
//   Maps.md                        the maps' names, scales and labels (written only)
//
// Each file is a "unit" with a key. The library keeps, for each unit, the path it was written to, a hash of what the
// Studio rendered at the last sync and a hash of what the file held. At each sync, per unit:
//   only the Studio changed -> the file is written; only the file changed -> it is read into the library (the file is left
//   exactly as it was written); both changed -> the Studio's version is kept and the file's saved beside it as
//   "<name> (changed outside).md". A file deleted outside is written again; a unit gone from the Studio has its file
//   removed (only if it hasn't been changed). A new file in a book's folder becomes a new chapter.
//
// Chapter text keeps its look through a round trip by paragraph: a paragraph the file didn't change is the very same
// node as before (its style, fonts and the rest), a changed one takes its old style, and a new one is a body paragraph.
#pragma once

#include "studio/library.hpp"

#include <map>
#include <string>
#include <vector>

namespace studio::textfolder {

// ------------------------------------------------------------------ text <-> document
// A chapter's text as Markdown (headings #, scene breaks "* * *", > quotes, lists, ![alt](blob:HASH "caption") pictures,
// **strong**, *emphasis*, ~~strike~~, `code`, [links](url) and <u>, <sc>, <sup>, <sub>, <font id="">, <in s=""> tags).
std::string docToMarkdown(const std::string& docJson);
// Markdown as a document. `previous` (a document, or "") supplies the nodes of paragraphs that are unchanged, and the
// style of those that were edited.
std::string markdownToDoc(const std::string& markdown, const std::string& previous = {});

// A chapter file's header and text.
struct FileHead {
    std::string title, kind, status, part, summary, id, in;
    bool hasId = false;
};
std::string chapterFile(const Library& lib, const ManuscriptNode& n, const std::string& partTitle, const std::string& parentTitle);
// False when the text has no header (the whole text is the body).
bool splitChapterFile(const std::string& text, FileHead& head, std::string& body);

// ------------------------------------------------------------------ the folder
struct Unit {
    std::string key;            // "node:<id>", "plan:<book>", "comments:<book>", "bible:<kind>", "lang:<id>", "maps", "readme"
    std::string path;           // from the folder, with "/" ("Book/001 Title.md")
    std::string text;
    bool writeOnly = false;     // the Studio never reads it back
    std::vector<std::pair<std::string, std::string>> pictures;   // blob -> path, copied beside it when missing
};
std::vector<Unit> render(const Library& lib, const Id& world);

struct Result {
    int written = 0, read = 0, removed = 0, created = 0;
    std::vector<std::string> conflicts;   // files changed on both sides (the Studio's was kept)
    std::vector<std::string> notes;       // things that couldn't be read back
    std::vector<Id> nodesRead;            // chapters and scenes whose text or header was read from a file
    std::string error;                    // the folder couldn't be used
    bool any() const { return written || read || removed || created || !conflicts.empty(); }
};
// One sync of `world` with `folder` (created if need be). Nothing is deleted from the library.
Result sync(Library& lib, const Id& world, const std::string& folder);
// The files a sync last wrote or read, from the library, to tell cheaply whether something outside has changed.
std::vector<std::string> knownPaths(const Library& lib, const Id& world);

std::string readmeText(const Library& lib, const Id& world);

}  // namespace studio::textfolder
