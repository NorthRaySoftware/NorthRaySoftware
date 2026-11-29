// Ebooks: a book's manuscript as reflowable HTML, the way e-readers show it.
// The preview (Milestone 6) shows it on simulated devices; the EPUB export
// (Milestone 7) packages the same chapters.
#pragma once

#include "studio/typeset.hpp"

#include <functional>
#include <string>
#include <vector>

namespace studio::ebook {

struct Chapter {
    std::string title;
    bool part = false;          // a part title page
    std::string html;           // the chapter's body: <section> ... </section>
    std::int64_t words = 0;
};

struct Content {
    std::string title, subtitle, author, language;
    std::vector<Chapter> chapters;
    std::vector<std::string> symbolFonts;   // NorthRay Glyph's font files its symbols need (0.111), full paths
};

// How the ebook looks, from the book's Typesetting design (`styleFrom`). The default is the plain
// reading look (titles only, indented paragraphs, no lead-in).
struct Style {
    std::string chapterStyle = "title";   // "title", "number" ("Chapter One" over the title), "numeral" (a large figure)
    bool leadIn = false;                  // a chapter's first words in small capitals
    bool dropCap = false;                 // a chapter's first letter large
    bool justify = true, hyphenate = true;
    double indentEm = 1.2;
    bool spaced = false;                  // paragraphs with space between and no indent
    std::string sceneBreak = "* * *";
    std::string sceneBreakBlob;         // a small picture in its place (0.91)
    std::string fontFamily;               // the CSS family when the typeface is embedded ("" = the reader's own)
    bool povBreaks = false;               // viewpoint scene-break marks (0.109), as the typeset book
    bool chapterDates = false;            // each chapter's date under its heading (0.85), as the typeset book
    std::string dateForm = "words", dateEra = "abbr";
    // The viewpoint's icon with each chapter's heading, and the key of viewpoints (0.103), as the typeset book.
    bool povIcon = false;
    std::string povShow = "symbol", povPlace = "above", povColour = "full", povKey = "none";
};
Style styleFrom(const typeset::Design& d);

// Where a picture is found, as a URL for the HTML (the preview's image host, or
// a file inside the EPUB).
using PictureUrl = std::function<std::string(const std::string& blob)>;

// The same, for a picture cropped ahead of time (the EPUB): the URL is of the
// picture as it should be shown, so the HTML carries no crop.
using CroppedPictureUrl = std::function<std::string(const std::string& blob, const Placement& crop)>;

// Each chapter as semantic HTML: h1 for its title, p with paragraph-style
// classes, em/strong/span.sc marks, hr.scene for scene breaks, figure for
// pictures (crop kept as data for the reader's stylesheet).
Content build(const typeset::Source& src, const PictureUrl& pictureUrl, const Style& style = {});
Content buildCropped(const typeset::Source& src, const CroppedPictureUrl& pictureUrl, const Style& style = {});
// The same, with a header picture that has its title over it written as its own darkened (tone 1) or faded (2)
// file (0.89), since not every reader applies CSS filters.
using TonedPictureUrl = std::function<std::string(const std::string& blob, int tone)>;
Content buildCropped(const typeset::Source& src, const CroppedPictureUrl& pictureUrl, const Style& style, const TonedPictureUrl& toned);
// A chapter's or part's header (0.89) with its heading: an ornament or a figure above or below it, or the heading
// over the picture. `src` is the picture's address.
std::string headerHtml(const headers::Header& h, const std::string& src, const std::string& heading, bool baked = false);

// One document's body (document JSON) as HTML, without the chapter title.
std::string documentHtml(const std::string& docJson, const PictureUrl& pictureUrl);

// The world typefaces set on words in a book (font marks: runes, handwriting; 0.41), each id once, in order of use.
std::vector<std::string> fontsUsed(const typeset::Source& src);
// The CSS for one of them: an @font-face per style file (`url` gives each file's URL from its path) and the class the
// words carry (span.ff-<id>). "" when the family isn't found.
std::string worldFontCss(const std::string& fontsFolders, const std::string& id, const std::function<std::string(const std::string& path)>& url);

// The reading stylesheet shared by the preview and the EPUB.
std::string stylesheet(const Style& style = {});

// A chapter's opening heading (<h1>) for a style; `number` is the chapter's number, 0 for none.
std::string chapterHeading(const std::string& title, int number, const std::string& numberWord, const std::string& rest, const Style& style);
// The first paragraph of a chapter with its lead-in and drop cap marked (spans), as the style asks.
std::string markOpening(const std::string& bodyHtml, const Style& style);

std::string escape(const std::string& text);   // &, <, >, " as entities
// NorthRay Glyph's symbols in finished HTML (0.111): each wrapped in <span class="sym" role="img" aria-label="...">, its
// description (else its name) as what a screen reader says; tags and attributes left alone. The fonts drawing them are
// added to `fonts` (once each).
std::string withSymbolNames(const std::string& html, const std::map<std::uint32_t, typeset::SharedSymbol>& chars, std::vector<std::string>* fonts);
// The CSS for those fonts: an @font-face for each (src from `url`) and the span.sym rule.
std::string symbolFontCss(const std::vector<std::string>& fonts, const std::function<std::string(const std::string& path)>& url);

}  // namespace studio::ebook
