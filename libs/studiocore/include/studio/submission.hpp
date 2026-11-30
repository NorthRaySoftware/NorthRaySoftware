// Writing Studio 0.119: sending a book to agents. Standard manuscript format (Word and PDF), the writer's contact
// details, and a query letter and a synopsis kept with each book. Portable and unit-tested.
#pragma once

#include "studio/library.hpp"
#include "studio/typeset.hpp"

#include <string>
#include <vector>

namespace studio::submission {

// A book's submission documents (the query letter and the synopsis) are ordinary chapters whose parent is this
// marker rather than a part or the book. So they're edited in Writing like any chapter, but they're never in
// Library::manuscriptOf: never printed, exported, counted in the book's words, searched or charted with the book.
inline constexpr const char* kParent = "submission";

// The writer's contact details for a manuscript's cover page. Kept on this computer, never in the library.
struct Contact {
    std::string name;       // the writer's legal name (the book may carry a pen name)
    std::string address;    // lines separated by new lines or commas
    std::string email, phone;
    std::string agent;      // an agent and agency, if represented
    bool empty() const { return name.empty() && address.empty() && email.empty() && phone.empty() && agent.empty(); }
};
Contact parseContact(const std::string& json);
std::string contactJson(const Contact& c);
// The cover page's lines: name (or `author` when no name is given), address lines, phone, email, then the agent.
std::vector<std::string> contactLines(const Contact& c, const std::string& author);

// "about 85,000 words": rounded to the nearest hundred under 10,000 words, else to the nearest thousand.
std::string aboutWords(std::int64_t words);
// The last word of a name ("Ann Marie Smith" -> "Smith"), for the running head.
std::string surnameOf(const std::string& name);

struct Format {
    std::string paper = "a4";      // "a4" or "letter"
    std::string face = "serif";    // "serif" (Times New Roman; Liberation Serif in the PDF) or "courier" (Courier Prime)
    bool doubleSpaced = true;
};
Format parseFormat(const std::string& json);
std::string formatJson(const Format& f);
// The page design: 12 pt, double-spaced, 1-inch margins, ragged right, half-inch indents, "#" between scenes.
// `cover`: the full manuscript's cover page and THE END (false for a synopsis or letter on its own).
typeset::Design manuscriptDesign(const Format& f, bool cover = true);
// The font name a Word document asks for: "Times New Roman" or "Courier New".
std::string wordFontName(const Format& f);

// The book as a manuscript: its chapters with contact lines, surname and word count filled in. Front and back matter
// is left out except a prologue, epilogue or interlude (no dedication, contents or acknowledgements).
typeset::Source manuscriptSource(const Library& lib, const Id& bookId, const Contact& contact);
// One submission document on its own, for saving as Word or PDF: titled with the book's title and the document's.
typeset::Source documentSource(const Library& lib, const Id& docId, const Contact& contact);

// The book's submission documents, in order.
std::vector<const ManuscriptNode*> documentsOf(const Library& lib, const Id& bookId);
bool isSubmissionDocument(const ManuscriptNode& n);
// The query letter or the synopsis ("query" or "synopsis"): the existing one, else a new one from its template.
// Returns "" if the book doesn't exist.
Id ensureDocument(Library& lib, const Id& bookId, const std::string& which, const Contact& contact);

// The templates (document JSON). Advice is written as draft notes, which are never printed or saved into files.
std::string queryLetterTemplate(const Library& lib, const Id& bookId, const Contact& contact);
// Headings and prompts, then each chapter's Planning summary in order as a first draft.
std::string synopsisTemplate(const Library& lib, const Id& bookId);

// ---- In and out as files (0.122).
// A document as Markdown: headings as #, emphasis as *…* and **…**, scene breaks as * * *, quotations as >, lists as -.
// Draft notes are left out.
std::string documentMarkdown(const std::string& docJson);
// A submission document as a Markdown file: its title as the heading, then its text.
std::string documentAsMarkdown(const Library& lib, const Id& docId);
struct DocumentImport {
    bool ok = false;
    std::string error;
    Id docId;              // the query letter or synopsis it went into
    std::string before;    // its text before (document JSON), for Undo
    std::int64_t words = 0;
};
// A query letter or synopsis ("query" or "synopsis") from a Word (.docx), Markdown (.md) or text (.txt) file, replacing
// the book's (made first if it has none). The text before is kept as a version, and in `before`.
DocumentImport importDocument(Library& lib, const Id& bookId, const std::string& which, const std::string& bytes,
                              const std::string& fileName, const Contact& contact);

}  // namespace studio::submission
