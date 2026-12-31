# NorthRay Writing Studio: Development and Reference Manual

| | |
|---|---|
| Application | NorthRay Writing Studio (`WritingStudio.exe`) |
| Version at the time of writing | 0.190.0 (the 0.184 to 0.190 parts checked on 17 and 24 to 31 December 2026; the rest last checked against 0.172.0 on 7 December 2026). The latest entry in `shared/metadata/releases/writing-studio.json`; the installer carries the suite version, 0.286.0 |
| Status | **Preview**, released. The suite's most developed app |
| Source | `apps/studio/` (the Windows app), `apps/studio/editor/` (the ProseMirror editor, bundled to `apps/studio/web/editor.js`), `libs/studiocore/` (the portable core) |
| Architecture notes | `docs/studio/ARCHITECTURE.md`: decisions, then a section per release, newest near the top |
| Library format | `docs/studio/FORMAT.md` |
| World bible roadmap | `docs/studio/BIBLE-ROADMAP.md` |
| User guide | A separate user manual is kept as a Claude Doc. Its PDF is in `02_Application_Manuals` of the project archive (see the note there) |
| Manual last checked against code | 1 December 2026 |

Status labels used in this manual:
- **Implemented**: in the code and released.
- **Partial**: some of it is built; the rest is noted.
- **Planned**: agreed with the project director, not built.
- **Proposed**: suggested, not yet agreed.

**Testing note.** The editor runs in WebView2, which isn't available in Wine. Editor features are therefore tested in Chromium with `tools/editor-harness.cjs` (a stand-in WebView2 host). The native app is tested in Wine. **The editor inside the real app needs checking on Windows.**

---

## 1. Overview

**Purpose.** A desktop app for writing and publishing books:
- Organise work as worlds, series and books.
- Write chapters and scenes.
- Keep a world bible.
- Plan.
- Review.
- Typeset.
- Preview as an ebook.
- Export a print-ready PDF/X-1a and an EPUB 3, and save a Word document (.docx) laid out as the typeset book (0.104).

**Audience.** Authors of novels and series (including comics and scripts), especially those with large invented worlds.

**Philosophy.**
- **Print quality, offline reliability and long-manuscript performance on Windows** are the defensible core. Real-time cloud collaboration isn't.
- Everything stays on the PC. An optional GitHub repository of your own allows writing on more than one computer.
- No NorthRay account, no subscription.
- **No AI at all.** All checks are rule-based (the director's decision).
- Organisation is metadata, never file location.
- Permissive licences only. No GPL or AGPL code is linked or bundled.

**Where it sits.** The suite's flagship. It writes `summary.json`, which the Launcher (Today, Jump back in) and Capture (writing overlays) read.

## 2. Features (implemented unless marked)

### Library
- Worlds, series (reading and chronological order) and books (in a world, in series, or independent).
- Long lists open as a searchable picker: a card with a search box, the matches under it (the current one marked), Up/Down and Enter to choose, Esc or a click outside to close, and for lists you add to a last row that adds what you typed. The book design panel's typeface list, Link to another entry, the Share page's typefaces, the Publish panel's trim size, design and add-an-edition, and Review's chapter and comparison lists use it. Short lists are shown as they are: on Share, who it's for, book versions and chosen quotes are lists with the current one marked, and quotes a book and the design are rows of chips; on Publish an edition's kind is a row of chips.
- Book types: novel, novella, novelette, short story, flash fiction, collection, serial, and your own. Sub-books set between or during books, numbered automatically (2.5, 1.1). A book with a type chosen wears a ribbon bookmark in the top-right corner of its cover, in a colour fixed for each built-in type (your own types get a colour when added, changeable in Settings under Your own book types); point at it for the type's name. A book with no type chosen whose length fits one shows a faint dotted bookmark: click it to accept. Sub-books are drawn at three quarters size and shorter types smaller again, bottoms lined up on the shelf. Above a shelf or list with two or more types is a key of those types: click one to show only those books, click it again for all. The shared bible website's Plans page shows the bookmark beside each book's type.
- Supplementary works (0.185): besides main books, a series holds works shown under a main book (immediately before x.1, during x.2, immediately after x.3, alternate perspective x.4) and works between two main books (x.5). Each is numbered by its main book with a letter for its order (3.1 A, 3.1 B, 3.5 A); past Z a work is left unnumbered until a scheme is agreed. They are books of their own, never chapters of the main book. Chosen on the book's page beside its place in the series; the Plan and bible exports name them ("set immediately before …", "alternate perspective on …") and the plan import reads that back.
- Major arcs (0.185, optional): a series can be split into named arcs holding several books (World › Series › Arc › Book). New arc on the series page; each arc has a heading with Change (rename, move earlier or later, delete, which keeps the books). Drag a book onto another arc's books, or choose Major arc beside its place in the series. Supplementary works read in their main book's arc; books in no arc come last.
- Tabs: Your worlds, All books, Independent books, Artwork, Trash.
- A book's page with tabs: Overview, Book settings, Editions, Import & export, History.
- Bookshelf and list views with status tags, word counts and progress rings.
- Trash with undo instead of questions.

### Writing
- ProseMirror editor in WebView2, one chapter or scene at a time.
- Semantic paragraph styles. Comic-script styles: page, panel, dialogue, caption, SFX.
- Pasting: whatever is pasted, a whole chapter or a few words inside a paragraph, gets curly quotes and apostrophes, an em dash for "--" and an ellipsis for "...", as typing does (not in code). Ctrl+Shift+V, or the text's right-click menu › Paste as plain text, leaves the source's bold, italics and layout behind.
- Draft notes: the Draft note style for a paragraph, or Ctrl+Shift+D / right-click › Draft note (not printed) for words. Never printed, exported, sent in review copies or quoted; still counted in word counts.
- Saves as you type; versions of every chapter; undo that survives reopening.
- A ribbon-style writing bar; the outline (narrow, hideable); a details card. The outline lists each chapter's scenes under it (0.108), with a scene's name (0.109) and its date when it differs from the chapter's; click one to go to it, right-click to name it; Hide scenes at the top of the outline puts them away.
- Scene names (0.109): for you, never printed. Right-click a scene break › Name this scene…, click the name under the break, type it in the scene's details card, right-click its row in the outline (scene 1 too), or click its card on the chapter's Planning page (Scenes in the text). Scene 1's name is kept with the book; the others' on their breaks.
- Viewpoint scene breaks (0.109, 0.111): Typesetting › Scene breaks › Each viewpoint's own mark. A break before a scene seen through a character's eyes takes their symbol, or the mark chosen on their page (⋯ › Scene break mark: their symbol, its own mark, a symbol from NorthRay Glyph, or a picture). Anyone without one keeps the book's own mark; so does anyone whose symbol is one of the app's drawn icons, which are screen-only. A scene's viewpoint is the chapter's unless you right-click its break › Set this scene's viewpoint…. Printed in the book, the ebook and the Word document. Writing shows the same marks on its breaks as soon as the design changes (whose eyes, and why a break keeps the book's mark, as its tooltip); Aa › Show viewpoint marks on scene breaks shows or hides them for writing only, following Typesetting until it's ticked or cleared (Follow Typesetting again). A mark the book's fonts can't print falls back to the book's, named in the warnings.
- Symbols from NorthRay Glyph (0.109): every set saved in Glyph is offered as "A symbol from NorthRay Glyph…" for a character's symbol, a viewpoint's mark and the book's scene-break mark; the symbols show in the text and the interface and print in books, picked up a moment after each save in Glyph. Ebooks (0.112) carry the fonts of the Glyph symbols a book uses, so they show in the reader's text colour, and name each one for screen readers by the description given it in Glyph (else its name).
- Working with NorthRay Glyph (0.113):
  - **Each book's own copy.** A book keeps a copy of every Glyph set it uses, stored in the library with it. A copy follows Glyph unless the book keeps it as it is. Glyph asks, the first time a symbol books use changes, which books keep the old version (published books come ticked), and Typesetting › Symbols from NorthRay Glyph switches each set between Keep this version and Follow NorthRay Glyph. A set deleted or renamed in Glyph is said once, and the book still shows and prints from its copy.
  - **Choosing a symbol.** The chooser lists the book's world's sets first, then every world's, with other worlds' under one heading. Each set has Edit in NorthRay Glyph (a symbol, or a new one), which opens Glyph on it; Glyph's Done comes back.
  - **Inserting one.** Insert a symbol from NorthRay Glyph is on the text's right-click menu and in Chapter tools. Typing a colon and a letter lists matching symbols (Enter or Tab puts one in, Esc closes the list), and a symbol's whole code, such as `:crossed-swords:`, turns into it at the closing colon. A colon after a word or in a time (10:30) is left alone.
  - Writing Studio writes which books use which symbols into Glyph's folder (`usage.json`) every half minute, for Glyph's Where it's used. A scene page's details card says which it is ("Scene 2 of The Harbour"). On a narrow window or at a large interface size the outline becomes an Outline button on the chapter's bar that opens it beside the page (F3 too), and closes again when a chapter is picked.
- Typing aids (0.181): Ctrl+Backspace and Ctrl+Delete delete a word in every text box, as in Word. Typing ?! or !? gives ‽; +- ±; != ≠; <= ≤; >= ≥; -> → and <- ←; => ⇒; (c) (r) (tm) (deg) (sec) (par) (bullet) (ast); 1/2 1/3 2/3 1/4 3/4 followed by a space become ½ ⅓ ⅔ ¼ ¾; digits with " x " between give ×. Backspace straight after undoes the change. A world's page has Typing shortcuts of your own ("from = to; …"). A book's page and panel have Font for the whole book (bold, italic and passage fonts such as runes are kept).
- Focus and typewriter modes; fonts, size, width (narrow, normal, wide, fit, and Auto: wider on a wide window) and spacing; warm night paper.
- Chapter dates (0.105): a line over the text as the book prints it (not a chip, not part of the text; click for When it happens); Aa › Show the chapter's date, apart from Show header pictures and the viewpoint. The book's date format in Typesetting › Chapter dates (seven styles including your own pattern with {D} {DD} {M} {MM} {Month} {Mon} {Year} {Weekday} {Era} {EraName}; era none, short or full, before or after, with a separator; time of day hidden, appended or on its own line; a live example); a chapter's own in Chapter tools › Date format. The same line in Writing, the typeset book, the ebook and Word. Its look (0.106): the date, era and time each italic, roman, bold or bold italic and as written, small capitals or capitals; aligned left, centred or right; under the title, with the header picture or above the text; and a scene's own date after its scene break when it differs from its chapter's. Typed date lines at the start of chapters (0.107) can become chapter dates: Plan tools › Typed date lines into chapter dates (the whole book), Chapter tools › Turn a typed date line into its date, or Typesetting's link; a preview lists what each becomes and what's left alone (lines that don't read as a date in the calendar); the date goes on the timeline, the line comes out of the text; Undo. Typed date lines straight after a scene break (0.108) are found the same way and become that scene's date.
- Scene dates (0.108): a scene can have its own date. Right-click a scene break › Set this scene's date…, and the details card shows "Scene 2 of" the chapter with the same Date and Time of day boxes as a chapter's (blank: the chapter's date; No date of its own clears it). The date shows under the break, written as the book prints it; click it to change it. The date is kept on the break itself, so it moves, copies and undoes with it. The first time a scene's date differs from its chapter's, Writing Studio asks once whether to print scene dates at their breaks (Typesetting › Chapter dates › A scene's own date at its scene break keeps the choice); the book, ebook and Word document then print a scene's date under its break when it differs from the chapter's.
- The page's own zoom (0.97), 50–200%: Ctrl and + / − / 0 while writing, Ctrl+wheel over the page, Aa › Page zoom. Separate from the interface size; the writing bar follows the interface.

**Checks while writing**
- Spell checker (nspell) with per-world dictionaries. The dictionaries (0.126) are built by `tools/build-dictionaries.py` from the English Speller Database at size 70 (British -ise and -ize, about 154,000 word forms; American about 151,000) plus NorthRay's lists in `tools/dict-extra/` (Scots and British informal for British only; archaic, four genre lists, names and places, modern words for both). An American spelling in a British book (and the reverse) is a mistake with the other spelling suggested first (`en-GB.alt.json`, `en-US.alt.json`); everyday words (`en-common.txt`, size 50) are suggested before rare ones.
- Constructed-language words are known to the checker, including words added in NorthRay Conlang while the book is open (they arrive within a couple of seconds).
- Thesaurus (WordNet 3.1).
- Style hints with fixes (Off, Quiet, Full), plus your own rules (`.nrstyle.json`).

**Navigation and goals**
- Names linked to bible entries, with hover cards.
- Ctrl+K quick jump, which also finds the page's tools by name (0.100); Ctrl+/ shortcut sheet.
- Writing sprints; daily goal bar; streaks.
- A goal with a deadline per book (0.116): its length and a day to finish by, in Review › Goals' details card; Goals shows the words a day needed, words left, the last 14 days' pace, on track or not, and the day you'd finish at that pace.
- The writing heatmap (0.116): a year of days in Review › Goals, shaded by quarters of the days written (every book), with days written, the best day and the longest run; each day's words on pointing.

**Chapter openings (0.92)**
- Each chapter's header picture, date and viewpoint shown above its text.
- Display only, never part of the text.

- Bible names in colour (0.127): each name in Writing shows in its entry's colour (`icon.colour` from the app, else its kind's `--k`), adjusted in hue-preserving steps to 4.5:1 on the page (`editor/src/colour.js`); Aa › Colour bible names and a switch per kind (`nameColour`, `nameKindsOff` in the view settings); a shared name is grey with a dotted line; a shared surname alone is plain; other names aren't split. Writing only.
- Typing sounds (0.128; recorded from 0.131): Soft, Mechanical and Typewriter from open-licensed recordings (`web/sounds/`, built by `tools/build-sounds.py`; `licenses/typing-sounds.txt`), the typewriter's bell and return made in code (`editor/src/sounds.js`, Web Audio), each optional; per-key recordings picked at random with slight pitch and level changes, decoded when a set is chosen; Aa › Quiet in Focus mode; Aa › Typing sounds and Volume, and Settings › Writing (`sound`, `soundVolume` in the writing view, on this PC). Since 0.181 they sound in every text box (chapter text, notes, bible pages, Planning cards, one-line boxes) and for Ctrl+Backspace/Delete, undo/redo, cut/copy/paste and bold/italic/underline; none for repeats, arrows, passwords or while the window isn't in front. Off by default on a PC; each world has Keyboard sounds in text boxes (On by default) to silence them for that world.

- The side panel (0.130 on bible entries, 0.131 everywhere; Settings › Show tools as › Menus turns it off). Pages register their tools as they draw (a `menuButton` whose label ends in "tools", `workspaceHeader`'s tools) and `toolsCard` draws them, with the page's own card as a second tab; corkboard selections add their own tiles. The rows of tools (0.100) are gone.
- The one import (0.132, bible pages): `paste::reviewPages` matches each page to an entry by its name, else any other name on either side (`merge::nameKey`: capitals and apostrophe style ignored; the page's kind first, one match only), marks entries edited after the file's date (`merge::exportedAt` reads "Exported: …" from the file's first lines; no date marks every replace) and spots renames (a new page whose text shares at least half its words with an entry of its kind that no page replaces, `merge::similarity`). `cjui::reviewBox` lists the pages with ticks; `paste::applyReview` sets `Batch::into` (and `keepName` for plain replaces) so the import goes onto the chosen entry. Pages asking to remove or merge are unticked unless chosen. Advanced… keeps the old Update / Replace all their text flow. Bible Markdown exports write the date into their header line.
- The one import for languages and calendars (0.133): `conlang::replaceParts` (parts the file has replace those parts; words by spelling, ignoring case; nothing removed), `conlang::wordLikeness` for renames, `conlang::exportedAt`; `Language::modified`, set by `saveConlangs` when a language changes. `cal::parts` / `cal::applyParts` (named things matched by name and by which of that name, so two Winters are two seasons; month references follow month names; whole parts only from a file with its own months; `defaults` hides what the reader fills in for a file without months), `cal::toTextDated`; the calendar's last change is the setting `<calendar key>.modified`, written by `saveScopeCalendar`.
- The one import for plans (0.134): `plan::reviewPlan` (the import's own matching, run dry; renames by synopsis likeness), `plan::PlanMerge` passed to `importPlanning`/`importOutline` (`on`: fields given replace, blank ones stay; no reorder, trash, thread removal or structure removal; new nodes after the plan's previous one of their kind, in its parent; `keep` and `into` by outline item), `plan::splitPlan` (the split `importPlanning` and the review share). Plan exports start with an `Exported:` line.
- Less text (0.135): `helpText(id, full, rect)` draws a help paragraph's first sentence and a "?" disc (tooltip with the rest; click or Enter opens it in place, kept in `helpOpen_`); `pageTabs` gives every tab an icon (`tabIcon` by name, else `iconFor`); `emptyState` with no button for empty lists; `chipFlow` for lists of words as chips. New help paragraphs should go through `helpText`.
- Book versions (0.136): `Entry::versions` (part "summary" / "details" / "section:<title>", book, only, replaces, text; in the entry page JSON as `versions`), `studio/asof.hpp` (`partIn`, `entryIn` with later spoilers and book notes dropped, `timeline`, `partsWithVersions`), `bible::Options::asOf` (the View owns resolved copies), `MarkdownOptions::asOf`, `####` version headings in the export and `importExact`. App: `wb_.asOf` (Show as of, `asOfChoice`), the entry page read only as of a book, `versionsUnder` (FVersion, key `ver:<i>`), `wb_.timelineOf` (Through the books), name cards as of the writing book (`sendView`).
- The bible as PowerPoint (0.137): `publish::biblePptx(lib, view, subtitle)` in `publish.cpp` (its own minimal PresentationML: one master, one blank layout, a theme, slides of text boxes, bands, pictures and initials discs; the publish `Zip`), called by `exportBiblePptx` with `bible::Options::asOf = wb_.asOf`.
- The colour wheel (0.138): `cjui::colourBox(owner, title, ColourChoice&, swatches, automaticLabel)` (the cjui dialog's colour mode: a 220 px HSV wheel drawn with `drawPixels`, a brightness slider, swatches, a typed #RRGGBB), used by `chooseEntryColour`. World on the rail (`openTab`, milestone 8) resets `wb_` (keeping the world, book and Show as of) so it lands on the bible's main page.
- Inner text (0.139): `studio/innertext.hpp`. The editor's `inner` mark (attrs `style`, first in the schema so it wraps the other marks) is sanitised in `document.cpp`; a book's styles and looks live in setting `innertext:<book>` (`bookSettings`/`setBookSettings`). `editorCss` makes `.it-<id>` rules that `sendView` sends as `{type:"inner", styles, css}`, put in a constructed stylesheet (the editor page's CSP allows no inline `<style>`); Alt+Shift+letter is the `innerKeys` plugin and right-click › Mark as is a WebView2 submenu (`WebPane` context items named `"Mark as\x1F<style>"`). `typeset::snapshot` applies `forPrint`, so every output gets the look. The converter (`findIn`, `apply`, `thoughtTags`, `removeTags`, `notesIn`) is used by Review › Inner text (section 11, `rv_.it*`). Markdown export writes `*words*{.id}`, which `markdownRuns` reads back.
- Glyph fonts in the web pages (0.140): `editor.html` and `ebook.html` list `https://symbols.nrstudio.localhost` in their CSP `font-src`. Without it the `FontFace` loads in `setSymbolFonts` were blocked, and Glyph symbols showed as boxes or empty discs. A bible icon's `.mark.sym` puts `var(--symbol-first)` (Glyph's families with a trailing comma, set by `setSymbolFonts`) before the emoji fonts. The name card's icon has `--s: 100%`, so its badge's sizes are set in px/em there (0.141), not as fractions of `--s`. Checked by `tools/editor-symbol-card-check.cjs` with `editor/test/fixtures/lantern-marks.ttf`, made by glyphcore.
- Book versions in the shared bible (0.142): `asof::labelledVersions` gives a part's versions in reading order with their labels (book-only runs of the same words joined). `bible::Options::versions` (with no `asOf`) prints them under each part: in the website as `.ver` blocks (and `tr.ver` rows in the details box), in the PDF as indented quotes with an italic label. `ShareState::versions`/`versionsBook` ("all", "asof", "general") replace following `wb_.asOf`. `publish::biblePptx` lists the summary's and details' versions on each slide the same way (0.143).
- Motion (0.144, cjui suite 0.233): animation frames are paced by presenting (the HWND render target waits for the refresh), so `paint` invalidates again at once while `animating_`, falling back to a 10 ms timer when frames come faster than 240 a second or the window is hidden. `pageChanged()` restarts the page fade; `drawFrame` calls it when `placeNow()` (plus the Library's view) changes. The outline (`#sideW`) and the right card (`#cardIn`) are animated widths; the outline is drawn at full width, slid from under the rail (the zoom area clips it). `drawPressFeedback` shades the pressed hit (in the zoom area's space or the window's, `Hit::inArea`), skipping any id whose drawing asked `pressed(id)` (`ownPress_`). `cjui::showFadingIn` fades menus and dialogs with `WS_EX_LAYERED` alpha over 110 ms, then drops the layered style.
- Book versions on import (0.145): `paste::versionBooks(lib, pages, order)` lists the books the exact pages' versions name (key: the title, or "#N" without one), with `found` (by title) and `atNumber` (a suggestion only). `importExact` takes a `versionBooks` map of the writer's choices (a book, or empty to leave out); an unfound title with no choice is left out and listed in `unread`. `importPagesText` shows the versions in the review's summary and asks per unfound title (a book…, Make the book, Leave them out). Share the bible's MAKE has a third choice, a PowerPoint deck (`ShareState::deck`).
- Inner text on paste (0.146): `editor/src/innerpaste.js` (`findMarked`, `convertSlice`) runs in `transformPasted` after `tidySlice` when the `inner` message carries `paste` (from `innertext::Book::pasteConvert`, `pasteMarking`, `pasteStyle`); one Transform on the slice, so the paste is one undo step. Sure cases only: word edges, no doubled marks, nothing in speech (curly or paired straight doubles; singles when the book's dialogue uses them), italics of three words or more. Tested in `test/innerpaste.test.mjs` and `tools/editor-inner-check.cjs`.
- Books by series (0.147): `asof::Shelf` (reading order, each book's series group, series name and number there; books in no series share one group) from `asof::shelfOf`. `partIn` carries a "from" version only within its group; `labelledVersions` names the series ("In <series> <n>: <title>"); a plain `std::vector<Id>` converts to a Shelf with one group (the old world numbering, kept for callers and tests that pass a list). The Markdown writes `#### Only in <series> book <n>: <title>` / `#### From …` / `#### Only in: <title>`; `readPage` reads those and the old `#### [Only in ]book N: …`; `bookBySeries` finds a book by series name and number. The app caches the world's shelf in `worldShelf()` and names books with `bookPlaceLabel()`.
- Eras from 0 (0.148): `cal::Era::fromZero` (JSON `fromZero`; text `, counting from 0` / `, counting down to 0`, also read as `counts from 0`, `from 0`, ` to 0`). `eraYear` and `plainYear` use base 0 or 1; the era chooser in `studio_calendar.cpp` has four counts.
- Palettes (0.149): `Entry::palette` (`Entry::Swatch` name and hex; page JSON `palette` as `[name, hex]` pairs; kept by `mergeEntries`). `studio/palette.hpp`: `normHex`, `lineOf`/`parseLine`/`parseList`, `.gpl` and `.ase` both ways, `loadPicture`/`colourAt`/`mainColours`, `mergeInto`. The Markdown writes `Palette colour: Name | #HEX`; `paste::parse` reads it and `Palette:`. `cover::artistSheet` draws the sheet (150 dpi pages in one PDF). App: `studio_palette.cpp` (`drawPaletteSection` on every page, `wb_.palettePicking`, the swatch menu, the panel's Palette menu).
- Relationship reads (0.150): `reverseRelation` and `guessReverseRelation` return "" when the other side isn't known (they used to return the label); `looksSymmetric`; `CustomRelation::same`; `Library::readLinks` (an entry's links as they read from it, each once, `ReadLink::arrow` for an unknown other side) and `linkCovered`. Export, pages and imports all read through them; new labels are asked for in `askRelationWords` (`cjui::askTextChoice`).
- Drawing hand-off for palettes (0.151): the Palette section's Draw with it… runs `openInDrawing("--page", id)`. The palette is `Entry::palette` in the shared library, so Drawing's colour panel reads and writes the same list (see `apps/drawing/docs/ARCHITECTURE.md`).
- Name clashes (0.152): `review::nameClashes(lib, book)` compares the first words of names and aliases within kinds (characters and creatures; places and realms; groups): the same word, one letter apart, two apart at four letters or more, same first and last letter, or the same first letter and ending. Review › Names lists the pairs under the manuscript's checks; "They're fine" is the book setting `clash-ok:<book>` (pairs of entry ids).
- World ZIP (0.157): `studio/world_zip.hpp` (`worldzip::exportWorld`, `inspect`, `importWorld(asCopy)`); the ZIP is `Library::worldFiles` (the sync's files) plus `northray-world.json`; import applies pictures and fonts in batches, then the rows through `applyWorldFiles`; a copy swaps every owner id (world, series, books, chapters, entries, editions, snapshots, comments) in names and text; an update keeps a changed chapter's old text as a saved version. UI: `StudioApp::exportWorldZip`/`importWorldZip` (library tools and the side panel).
- Format guidance (0.156): `StudioApp::formatHelp(format, isVersion)` is the note under the Format choice on the book page and the side panel.
- Script formats (0.155): the `format:<book>` setting also takes "tv", "stage" and "audio" (`StudioApp::scriptKind`, `presetOfFormat`); the editor's `screen` message carries the kind and `SCRIPT_SETS` gives each its styles for Alt+1 to Alt+7; styles `act`, `setting`, `stage`, `sound`, `music`, `narrator` join the screenplay ones; presets "tv-script", "stage-play" and "audio-drama" share `screenplayBlocks` (an act has `breakBefore`).
- Script versions (0.154): `Book::adaptationOf` (column `adaptation_of`) marks a book as a version of another. It has nodes of its own and shares the world; `liveBooks`, `standaloneBooksIn` and series lists leave it out, `bookVisible` follows its base, `Library::adaptationsOf`/`createAdaptation(book, format, fromText, title)` (copies the chapters, summaries and, when asked, the text; plan settings are not copied). The format is the `format:<book>` setting: "", "comic" or "screenplay" (`StudioApp::formatOf`, `isScreen`, `chooseFormat`, `newScript`); the editor gets `screen` in the view message (styles `slug`, `action`, `character`, `paren`, `speech`, `transition`; `screenEnter`; the INT./EXT. input rule); typesetting has `Design::screenplay` and the "screenplay" preset (`screenplayBlocks`). `plan::resetPlan` (Plan tools › Start the plan again…, with `planState` for Undo). Template export is in the bible entry's template editor.
- Planning in dates (0.153): `cal::storySpan` is on when the timeline setting says so, or, when it has neither a `calendar` nor a `unit` key, whenever the book's world has a calendar; its start is then `cal::defaultStoryStart` (the latest era's start, or 2026 in the Gregorian) until `setStoryTime` writes `start` with the first date placed.
- `drawInspector` (`studio_inspector.cpp`): `drawInspector` draws a ToolItem list as a card of chips (choices, kind 3, and menus) that open their options in place, and icon tiles (actions) in a grid under headings, choices before tiles within a group. Bible entry pages use it for `entryTools` (no ⋯ or Add a section buttons); it sits under the page when the window is narrow.

### Comments and review
- Comments as text (0.122; Review tools): blocks of `Comment: who | text` (further lines carry on the text), `Chapter:`, `Words:` (none: the whole chapter), `Resolved: yes`; `## Comment:` in Markdown. Set-ups and pay-offs aren't included (they go with the plan). Chapters matched as the Word round trip matches them, words found in the chapter and its scene pages in any case; unplaced ones are listed and not added; one already there (same body and words) isn't added again. A dry run first, then Undo.
- Word round trip (0.120; Review tools › Import an editor's Word file…): chapters matched by title (Heading 1 and the manuscript's chapter lines; "Chapter One" matches "Chapter 1", and a title alone matches "Chapter 3: The Road"); headings matching nothing are listed and what's under them is left; a paragraph-level outline level 9 (Word's "Contents") isn't a heading. Comments with their author's name go on the words they were made on (within the paragraph they start in), else on the chapter. Tracked changes (insertions, deletions, moves) are kept as a list per book (setting `wordchanges:<book>`) for Review › Editor's changes; the text isn't changed on import. Tested with Word-style XML written in the tests and with the Studio's own Word files (which come back with no changes); not yet with a file from Word itself.
- Comments pinned to words. Review: Changes (word-level comparison with versions and snapshots), Snapshots, Names (likely misspellings, names missing from the bible), Quotes (straight quotes and apostrophes, "--" and "..." left in the text, with Fix these per chapter and Fix all, and Undo; code left alone), Comments, Goals, Set-ups (0.117: set-ups and pay-offs made from Writing's right-click menu as labelled comments; each set-up with its pay-offs, never paid off first, paid off early flagged, pay-offs whose set-up was removed last), Editor's changes (0.120: tracked changes from an editor's Word file, each shown in context with the removed words struck through and the added ones shaded, the author, Accept, Reject and Show it; Accept all in this chapter, Accept them all, Reject them all; a change is found again by the words either side within its paragraph, so it survives other edits nearby, and says so when it can't be found; accepting keeps the text before as a version; whole paragraphs added or deleted too), Find and replace (0.118: words found in this book or every book of its series, Match case and Whole words, listed per chapter with a line around each and a tick box per chapter, replaced in the ticked chapters with one Undo; each changed chapter keeps its text before as a version; a word split by formatting isn't found), Charts (0.118: words and chapters per viewpoint, a sentence-length chart with the average and longest, and the 15 bible names used most, counting other names), Revision (0.116: your own checklist, suggested to start, ticked per chapter with progress per chapter and for the book; the list is reworded, added to or removed from in the details card, per book).
- Review copies for beta readers: a single HTML file. Readers' comments come back as `.nrcomments` files.

### World bible (Worldbuilding)
**Entries**
- Kinds: character, creature, place, realm, race, group, thing, lore, magic, event.
- Templated sections, including choice sections.
- Facets: gender, sexuality, race, realm, type.
- Symbols, galleries, image boards, notes per book.
- Character icons (0.101): each page's picture, symbol (an ornament, emoji, drawn symbol, typed character or small picture of its own) and colour (its own, or automatic: a character's or creature's as on the timeline, else its kind's). Without a picture, or set to show its symbol alone, the icon is the symbol or initials on a solid disc of its colour in ink chosen to read on it; with a picture and a symbol, the symbol is a badge on the picture's corner. ⋯ › Symbol…, Colour…, Its icon shows. Settings › Appearance › Character icons: Small, Medium, Large (cards, rows, relationships, search). The same icon over the text in Writing (the viewpoint, larger, its name optional with Aa › Viewpoint's name beside its icon), on name cards, on the corkboard, the timeline's lanes and Planning's pages (0.102); a chosen colour is also its lane's and its cards' colour.
- Viewpoint icons in print and the ebook (0.103): Typesetting › Viewpoint icons (off by default): shows picture / symbol / initials; above / before / beside the title; full colour / one colour / as the text; a key of viewpoints at the front or back. Vector discs and glyphs, round pictures at full resolution; the symbol's default ornament gives way to it; a symbol no font has is left out and named by Publishing; ebook icons are described “Chapter told by …”. Typesetting suggests it once when viewpoints have symbols, and offers to take a typed symbol off chapter titles.
- Spoilers per fact, by the book that reveals them.

**Relationships**
- Built-in pairs plus the world's own.
- Family trees (twins, half, step, adoptive, foster, former partners), drawn and saved as pictures.
- Partner kinds (0.184): Partner of, Dating, Lover of, Engaged to, Promised to, Married to, In a civil partnership with, Mate of, Surviving spouse of / Late spouse of (a pair), and four former kinds: Former partner of, Separated from, Divorced from, Formerly engaged to. One table, `partnerKinds()` in `entries.cpp`, drives the + Partner and + Former partner menus, the page's kin words (`partnerWord`: wife, civil partner, widower, ex-husband…), the tree's lines (`marriageLike`: married, civil and late/widowed get the double line) and the bible export. `relationFor` in paste reads ex-wife, separated, late husband, widow of, civil partner, dating, lover, mate and so on. Not run on Windows.
- Family tree arranging and unnamed cards (0.184, the director's choice "tree plus free arranging"): the tidy tree stays the default; a card dragged on the board keeps its place (setting `famplaces:<scope>:<root>:family|own`, in card steps, per view), and Tidy clears them (with Undo). + Unnamed… on a picked person adds a FamilyNode (setting `familynodes:<scope>`): generations above or below (a count or words) or an unnamed parent or child; a node joins to others with + Someone above / below (a character, a new character, or more unnamed generations). Nodes are drawn as dashed italic cards in the app and in `family_tree.cpp`'s picture, aren't entries, and give the family code pseudo Parent of links (`nodeLinksOf`). Checked in Wine (drag, Tidy, nodes, panel); not run on Windows.
- A relationship web.

**Places**
- Place nesting.
- Maps with pins, zoom and maps inside maps.
- A world map.
- World maps (0.166, first part): World map › Maps… holds a world's maps, each built from pictures placed side by side (drag to place, edges snap), with views to switch between (a picture is in every view or one), pan and zoom, optional east-to-west wrap, and transparency kept. Layers (0.167): + Layer picture puts a picture over the map and + Place a map here puts another map on it at its position and size (a city on a kingdom on a world, never a map inside itself); a Layers list shows, hides and locks them; each can be faded, fade in only as you zoom in, resized, and reordered. A map can belong to a realm or plane, and a realm may have none. The globe was removed in 0.180: a map saved as a globe opens as a flat map with its pictures and settings kept. The Maps page (0.173): the map fills the page and the controls float over it. A card at the top has the way back, the map chooser, a Map menu (new, rename, wrap, realm, delete) and Find (fly to a label); a strip of icons down the left holds Select, Hand, Label (keys V, H, L), Add and Measure; the views are chips along the bottom; a card above them shows only what the selection can do (arrange, lock, opacity, appears on zoom, which view, remove). Full screen (the button at the right, or F) hides the rail and top bar; Esc or F leaves it. The camera eases: Find, the compass and R fly with a gentle start and stop; double-click flies in; the wheel, + and - zoom smoothly; Space stops it. Selecting works like PowerPoint: click, Shift-click, drag a box, drag to move, eight handles to resize (corners keep the shape; Shift stretches), Delete, arrows, Ctrl+A, Esc; Space or the Hand tool moves about. An On this map panel (which stays open or shut as you left it) lists pictures, layers and labels with tick boxes; a compass, zoom slider and Fit sit on the right. Pictures stay sharp at any zoom (read again at up to 8192 px, only the visible part drawn). Labels: text floating beside the map with a line to a spot (Label tool, click the map), the same size at any zoom, linkable to a place. Carrying: the bible Markdown has a `# Maps` part (`paste::mapsText`, `importMaps`), the world ZIP carries maps and pictures, the website has a Maps page (stacked pictures with view tabs, layer tick boxes and live labels) and the printed bible has a Maps part with numbered markers. Measuring (0.178): the ruler in the strip (key M) measures between two clicks, a straight line on the map, and a card gives the distance and the time it takes on foot, by horse and so on; Scale… sets how far it is across in miles, kilometres, leagues or any word you like, saved with the map and carried in the Markdown `Scale:` line; Esc clears the ruler. A map picture has Edit in Drawing, which saves back to the map when Drawing closes. On the map (0.184): a place or realm with a map label linked to it has On the map › beside its Map heading (`worldmaps::spotsOf`); one spot opens that map and view and flies to the label, several give a picker. Checked in Wine.

**Words and time**
- Glossary with pronunciation.
- The bookshelf (0.179): books flow along the shelf; a book set during or between others sits close beside the book before it, joined by a thin line (set the line, a compact shelf and grouping by type in Settings › Appearance). Drag a cover to reorder books where the order is yours to change.
- Pictures in Artwork and places' maps open in NorthRay Drawing (Edit in NorthRay Drawing; Draw one in NorthRay Drawing for a place with no map). What Drawing saves to the library shows here within a couple of seconds: Writing Studio notices another app's changes to the library (SQLite's data_version) and reads it again.
- Name ideas (0.125; bible tools): `studio/namegen.hpp`. From a language: `phono::generate` with 1–2, 2–3 or 3–4 syllables (one more for places; made words shorter than the length allows are skipped), interleaved with compounds of its nouns and adjectives (or any words when there are few) and its endings (`-is`), with the meanings joined by +, a letter shared where they meet written once; places get more compounds. From the bible (characters, places, groups, realms; at least three names): an order-2 letter chain with start and end, 3–6, 5–8 or 7–11 letters (+2 for places), never containing a whole name of four letters or more. Never a name or other name the bible has, never twice. Starts/ends with filter any case. Ideas are cached by their options and `changesMade()`. A name makes a character or place (pronunciation from the guide, the meaning in the summary), is copied, or kept (`names:kept:<world or book:id>`, a line each).
- Read aloud (0.160): the chapter's tool menu has Read aloud and Stop reading. The standard Windows voice (SAPI) reads from the chapter's start; a word of one of the book's or its world's languages plays from its recording on the Languages page; with none it's said from its pronunciation (IPA), or from its letters read through the language's sounds, in the voice's US English phoneme codes (`readaloud::wordIpa`, `sapiPhonemes`, tested); a word with neither is left out and named when reading starts. Settings has Read-aloud voice, and each language's panel has Voice when read aloud, listing only the voices installed in Windows; picking one says a line in it. Voices that aren't US English may say Conlang words less well. Not run on Windows.
- Read aloud by character (0.184): the chapter is split into blocks (`readaloud::blocks`, paragraphs and headings in the editor's order) and stretches (`readaloud::stretches`: sentences, with quotes split out). A quoted stretch goes to the paragraph's own `speaker` attribute (set from the right-click Who says this line menu; "-" is the narrator), else the name or pronoun in a dialogue tag near the quote, else the one character named in the paragraph's narration, else turn-taking between the last two speakers. Each character's voice is the setting `readvoice:entry:<id>` (Voice when read aloud on their page); narration uses `readvoice`. The sentence being read is sent to the editor (`readHighlight`, block and UTF-16 range) and lit up and scrolled into view; skipped Conlang words are sent as `readSkipped` and underlined, and the toolbar gets Left out (N), a list that opens each word on the Languages page. The core is unit-tested; the highlight, underlines and speaker attribute are checked in Chromium (`tools/editor-readaloud-check.cjs`); the voices themselves, the right-click menu and the real WebView2 need a Windows PC.
- Constructed languages, imported and exported (CSV, SFM, lists, `.nrlang`, Markdown since 0.124). Since 0.124 `.nrlang` (version 2 when used) also carries `parentName` and `recordingData` (each recording's extension and base64 bytes, stored as blobs on import; recordings naming a missing file are dropped), and a language with sounds but no words imports. The Markdown (`# Language: Name`, a `## ` section per part, `- word | meaning | part | pronunciation | notes` with indented `- Form …:`, `- From:`, `- History:`, `- Made:` lines; `\|`, `\;`, `\\` and `\n` escape) round-trips exactly in the tests; recordings stay in `.nrlang`. Parents link by name after import (an unknown parent id is cleared). Import over the selected language offers Replace, listing `conlang::differences` first, with Undo (the languages setting restored). They live in the library, which NorthRay Conlang opens too: a language's panel has **Open in NorthRay Conlang** for its sounds, pronunciation guides, word generator, grammar tables and sound changes. Each app sees the other's changes as they're made.
- A calendar maker: months, month 0, weeks, leap rules, eras (counting up or down), moons with anchors, pauses and eclipses, seasons, holidays, times of day. It feeds dates in the bible, ages per book and Planning's timeline.

**Checks**
- Name spellings, facts that disagree, unused entries.
- Ages against the calendar.
- Time between chapters.
- Names written with the wrong capitals.

**Import and sharing**
- Pasting a whole page puts each part where it belongs. Import many pages at once from text, Markdown, Word or ODT, with templates for every kind, a preview of what changes, and undo.
  - A file read as a bible export starts with the export's header line. A file laid out like one without it (kind headings, entry headings, Summary and Relationships parts) is recognised, and the import asks whether to read it as an export (recommended) or as ordinary pages.
  - A kind's heading ("Characters", "Realms and planes") is never made into an entry: it's left out and named in the question.
  - "Replace all their text" clears only what an entry itself says, including the links it makes. Links other entries make to it stay.
  - The preview also lists links on other entries that would go ("Alex: loses the link Enemy of Morgan").
  - One Undo (Ctrl+Z) puts back everything the import changed, including every link in the bible.
- Long import confirmations scroll, so OK and Cancel stay on screen (0.93).
- For entries already in the bible, a box of its own asks Update (the default) or Replace all their text; the preview lists every section, detail and link each would lose.
- Bible tools › Export as Markdown: the whole bible, chosen kinds or one entry, with its pictures beside it; Import many pages reads it back exactly (a backup, a record to compare, bulk editing). Appears in, ages and excerpts can be added for reading. Excerpts quote the story's words only: never date lines, headings typed as paragraphs, a repeat of the chapter's title or scene-break marks typed as text ("* * *", "#", "⁂").
- Your own quotes: select words in a chapter, right-click and choose "Use as a quote for…", and tick the characters and creatures it is for (those the words name come first). An entry's Quotes part lists them by book, with Move up, Move down, Edit the trim and Remove; a passage is found again if the chapter changes and marked if its words are gone. Each entry decides what the bible shows: chosen quotes if there are any (otherwise the automatic pick), chosen then automatic, automatic only, or chosen only. Share the bible sets how many quotes a book (1 to 20) and the default. Automatic quotes go by the first name alone. In Planning, a scene's Quote for a character… lets you pick one of its sentences and then who it is for. The bible's Markdown export carries chosen quotes, and importing it puts them back by book and chapter title.
- Share the bible: a themed static website, a printable PDF, or a reader's guide (cut at a chosen book). It can include excerpts, each book's plan and ages.
- Keep a copy as text files (0.183, on a world's page: Keep a copy as text files › Choose a folder…): the world is written to a folder you pick as plain text and kept in step both ways, a few seconds after anything stops changing. Each book has a folder with one file per chapter or scene (a small header with title, kind, status, summary and an `id`, then the text as Markdown), `Plan.md` and `Comments.md`; `Bible/` has a file for each kind in the bible's exact Markdown (pictures in `Bible/pictures`); `Languages/` has a file for each language; `Maps.md` lists the maps (written only); and a short `README.md` explains the layout. A file changed outside is read in (a chapter's earlier text is kept as a version); a chapter changed in both places keeps the Studio's text and the file's is saved beside it as "(changed outside)"; a new file in a book's folder becomes a chapter; a file deleted outside is written again, and deleting a chapter in the Studio removes its file. Paragraphs you didn't touch keep their styles and fonts through a round trip; a new paragraph is a Body paragraph. The folder's choice stays on this PC (it isn't in sync or ZIPs). Not tested on Windows; checked by tests and a Wine run that wrote the files.
- Sync a world with a private GitHub repository of your own. The token is kept in Windows Credential Manager.

### Planning
- Views: Corkboard, Timeline, Structure and Threads.
- Page targets (0.185): the book (book panel, "Target pages for the book") and each chapter (chapter panel and page) can have a target in pages beside the target in words, each with its own ring and percentage. Pages come from typesetting the book with its Typesetting design, counted in the background a few seconds after typing stops or the design changes (a part counts its chapters). Shown on the Planning header, the chapter panel and page, corkboard cards and Typesetting's Design tab. Plan text: `Target pages: 20` per chapter, `Page goal: 600 pages` in the header.
  - Corkboard: rows or columns, card sizes, colours by viewpoint, thread or status.
  - Timeline: lanes by viewpoint, thread or place; story days or real calendar dates with times of day; story events.
  - Structure: eleven built-in templates plus your own, with beats.
  - Threads.
- Who's there, viewpoint, place and dates on each card.
- A chapter's own page (0.90): its opening, facts, notes, scene cards, the text folded, ‹ › stepping.
- Scenes made by scene breaks in a plan: exported as "Scene: …" with "Position: 2" (and the scene's viewpoint and date), and imported onto the scenes in the chapter's text by Position:, else by name, else a "Scene 3" title, else in order. They take the plan's name, viewpoint and date. The import's question lists them, any the text has no room for (not added), and chapters with writing that would get new scene pages.
- Plans also carry (0.121) the goal (`Goal: 90,000 words`, also 90k), the deadline (`Finish by:` any date Review's goal card reads; `none` clears it), the revision checklist (`Revision checklist:` items split at semicolons, else commas; added to the book's, never taken away) and each chapter's ticks (`Revision done:`; with a checklist line, a listed chapter without one has its ticks cleared; names not on the checklist are listed, not added), and set-up blocks after the chapters (`Set-up:`, `Chapter:`, `Words:`, `Pay-off: chapter | words`; `## Set-up:` in Markdown; their `Chapter:` lines aren't outline chapters). Set-ups are pinned to their words with the comments' own matching in the chapter and its scene pages; one of the same name already in the book stays where it is and gains new pay-offs; set-ups the file doesn't mention are kept and named; anything not found is listed and not added. The import question shows these changes from a dry run first. Since 0.122 one Undo after any plan import puts the whole plan back: `Library::planState` before (the book, its nodes with their text, its series places, every setting naming the book or one of its nodes, and the structures setting), then `undoExtras` and `restorePlanState`.
- Plans imported and exported as plain text that round-trips. Titles match whatever their apostrophes, quotation marks, dashes or spacing; the import question names every new chapter and part. Front or back matter in a plan is always a chapter. The plan also exports as Markdown, with headings for parts, chapters and scenes.
- Header pictures per chapter.

### Typesetting, preview, publishing
**Typesetting**
- Spine width (0.185): an estimate on the Design tab, in mm and inches, from the typeset page count, the paper (white 444, cream 400, thick 333 pages per inch, or your own) and the binding (paperback, or hardback adding about 0.25 in of boards). Updates as pages or settings change; warns when the spine is too thin for words. Clearly labelled an estimate: the printer's template is final.
- Own engine: HarfBuzz plus FreeType shaping; Liang hyphenation (en-GB and en-US); Knuth–Plass line breaking; pages with running heads, folios, drop caps, chapter openings and contents.
- Front and back matter: never numbered; a part holding only the matter chapter of its name isn't printed or listed.
- Chapter openings (lead-in, drop cap) on the first paragraph of prose, after any date line, epigraph, heading or picture, in print and the ebook alike; not on front or back matter.
- A heading at the top of a chapter's text that repeats its title prints once. Draft notes never print.
- PDF text has real spaces, for copying, search and screen readers.
- Chapter dates.
- Chapter header pictures and ornaments (by chapter, part default or viewpoint; tones).
- Scene-break marks or pictures.
- Symbol fallback fonts; 17 bundled typefaces plus a world's own fonts.

**Preview**
- Spreads with guides.
- An ebook on a phone, an e-reader and a tablet.

- Designs as files (0.123; Typeset tools › Export this design… / Import a design…): `studio/designtext.hpp`, a `Label: value` line per Design field and the book's chapter date format (`dates:<book>`), headed `Typesetting design: <title>`. The typeface is written by name and read by name or folder id among the book's fonts. Import starts from the book's design, applies the lines it understands, lists every change (`Label: old → new`) and lines it can't use, then saves as a custom design with Undo (both settings put back). A picture scene break isn't carried (a note line says so); a written one in the file replaces it.

**Publishing**
- Editions (paperback, hardback, large print, ebook) with their own ISBNs.
- PDF/X-1a:2001 with bleed (validated with qpdf structurally only; **no external PDF/X validator is run**).
- EPUB 3 with NCX, embedded fonts and accessibility metadata.
- Word (.docx, 0.104; Typeset tools or Book tools › Save as Word): the typeset book's trim, mirrored margins, typeface, size, leading and indent; title, copyright and Word contents (a TOC field Word fills on opening) as the design has them; page numbers; chapters on new pages as Heading 1 with their heading style, date, header picture or ornament and viewpoint icon (rendered by the typesetter at 300 dpi, described for screen readers) and the key; paragraph styles as named Word styles, emphasis, lists, quotations, links, scene breaks, cropped pictures with descriptions. Draft notes left out. Read back by the Studio's own Word import in the tests and opened in LibreOffice; not yet opened in Word.
- Submission (0.119; Publishing › Submission, or Book tools › Submission for agents): the manuscript in standard format as Word or PDF. 12 pt, double-spaced, 1-inch margins, ragged right, half-inch indents. A cover page with the writer's contact details at the top left, "about N words" at the top right (nearest hundred under 10,000, else nearest thousand), and the title and "by Author" halfway down. "Surname / Title / page" at the top right of every other page (the cover counts as page 1). Chapters as "Chapter One" and their title a third of the way down a new page, "#" between scenes, THE END after the last chapter. Front and back matter is left out except a prologue, epilogue or interlude. A4 or US Letter, and Times New Roman or Courier, remembered per book. The Word file asks for Times New Roman or Courier New; the PDF embeds Liberation Serif (included, SIL OFL; the same letter widths as Times New Roman) or Courier Prime. Contact details (name, address, email, phone, agent) are asked for the first time and kept in the app's settings on this PC, never in the library. Checked in the tests, by rendering the PDF and by opening the Word file in LibreOffice; not yet opened in Word.
- Query letter and synopsis in and out (0.122): Import a file… on the Submission page reads Word, Markdown or text into the letter or synopsis (made if missing), replacing its text (asked first when it has writing; the old text kept as a version; Undo). A heading at the top that only names it is dropped; several sections become headings. Save as Markdown… writes `# Synopsis: Title` and the text with emphasis, scene breaks, quotations and lists, draft notes left out.
- Query letter and synopsis (0.119): one of each per book, made from templates. The letter has the book's title, genre and rounded word count; the synopsis has each chapter's Planning summary in order. Both are chapters kept outside the book (stored as matter 3 with no parent; in memory their parent is "submission"), so they're never printed, exported, counted, searched or charted with it. They're edited in Writing, under Submission at the bottom of the outline. The templates' advice is written as draft notes, left out of what's saved. From the Submission page: Save as Word or PDF (single-spaced, with the running head, no cover), or Copy the text for an email. Older versions of the Studio show them as back matter chapters.
- A cover designer (ebook and print wrap).
- Pre-flight checks, including header picture resolution, colour in black-and-white editions, missing descriptions, and notes left in [square brackets].
- Spine width.

### Import
- EPUB (DRM refused), Word (.docx), OpenDocument (.odt), HTML, Markdown and text.
- PDF is **experimental** (PDFium, loaded at run time).
- Runs in a helper process (`--import-worker`) so a crash can't close the app.

### Interface
- A side rail of workspaces. Search in the top bar.
- A page's tabs (0.173) stay on one row; when there isn't room they get smaller, then become icons with the current tab named, and point at one for its name.
- Pages with tabs and, under them, a toolbar (0.100): one row of the workspace's tools grouped as Create, Import & export, Organise, Check and Settings (the Library, a book's page, Planning, the bible, and in Writing a slim row under the chapter's bar). Short of room, tools become icons (unpinned first), then the last go under More; rare and destructive tools (Move to Trash, Reset the bible) are always under More. Right-click a tool: Pin, Move left / right, Move to group, Hide from the bar, Show a hidden tool, Reset this toolbar, Hide the toolbar. Hidden, a bar's "… tools ▾" menu comes back with Show the toolbar at its foot; Settings › Appearance › Show tools as: Menus does that for every bar. Kept per workspace on this PC.
- Editing in place, on warm paper with cards.
- Settings › Buttons and menus show: icons only, words only, or both.
- Interface size (0.96, the content only since 0.98): 50–200% for what's between the top bar and the rail (pages, cards, panels, fields, the writing page), from Settings › Appearance or Ctrl with + / − / 0 and Ctrl with the wheel (over the corkboard, timeline, a family tree or a map, the wheel keeps its own zoom). The bars, menus and boxes keep their size, unless "Also scale the top bar, rail, menus and messages" (0.108, off by default) is on: then the whole window, its menus and its messages follow the size. Kept on this PC.
- Layouts that follow the window: when a details or choices card would leave the page under 560 points wide, it goes under the page instead; on a wide window the Library's shelves use up to 1,640 points across (the bible already did).

### Partial or not verified
- The editor's behaviour inside the real app (WebView2) on Windows: the right-click menu items (including Draft note), pasting pictures, keys reaching the app, the draft-note look.
- Interface size (0.96, 0.98), page zoom (0.97), the layouts that follow the window (0.99), the toolbars (0.100) and the character icons (0.101–0.103): built and cross-compiled, not yet run on Windows. The printed icons were checked in the typesetter's own page renders on Linux.
- Pasting tidied mid-paragraph and Paste as plain text (0.110) were run in the editor in Chromium (and unit-tested); the right-click item needs Windows. Review › Quotes, the bible import's question for header-less exports and the plan import's scene lists are built and cross-compiled, not yet run on Windows; their core is tested.
- Viewpoint marks, scene names and Glyph's symbols (0.109): the menus, the Typesetting switch, Planning's scene cards and the symbols in the interface are built and cross-compiled, not yet run on Windows. The marks and names on the breaks were run in the editor in Chromium; printing (the book, ebook and Word, and a Glyph symbol embedded in a typeset book) is checked in the tests. The editor's Glyph fonts (the symbols host) need Windows. Glyph symbols in ebooks (0.112) are checked in the tests (the font inside the EPUB and each symbol's spoken name); a real ebook reader hasn't opened one yet. Books' copies of Glyph's sets, keeping and missing sets (0.113) are tested in the core; the short codes and their list were run in the editor in Chromium; the chooser's Edit in NorthRay Glyph, Insert symbol and the Typesetting section are cross-compiled, not yet run on Windows.
- Scene dates (0.108): the right-click item Set this scene's date…, the scene's details card, the outline's scene rows and the ask-once box are built and cross-compiled, not yet run on Windows. The date under the break, clicking it, the break ids and going to a scene were run in the editor in Chromium; the printing in the book, ebook and Word was checked in the tests. "Also scale the top bar, rail, menus and messages" (0.108) is cross-compiled, not yet run on Windows.
- The named-button boxes of Import many pages (0.94) and Export as Markdown (0.95) and PDF copy and read-aloud in Acrobat, Edge and Narrator.
- Find and replace (0.118), Submission (0.119), the Word round trip (0.120), the plan file's extras and its Undo (0.121, 0.122), design, calendar and language files (0.123, 0.124) and Name ideas (0.125): the core of each is unit-tested and the pages are cross-compiled; they haven't been run on a Windows PC yet.
- PDF import: experimental.
- PDF/X conformance is by construction plus a qpdf check. It has not been run through a preflight validator such as Acrobat's or callas pdfToolbox.
- Ornament and emoji glyphs in Wine's UI font show as boxes. On Windows the symbol fonts cover them in typeset output; the UI depends on Windows' fonts.

### Planned (the director's answers; not in the release notes yet)

From 30 Nov 2026 (the director's outstanding list, in his chosen order; built since: eras from 0, colour palettes and their sharing with Drawing, relationship wording, the relationship web, review copies and the season and moon view):
- Signs in NorthRay Conlang (a 2D signer first; Writing Studio's Signed inner-text style is built).
- Palette check, character sheet template and palette history in NorthRay Drawing (suggestions 19–21).
- Features across the suite, Writing Studio's: timeline clash check, travel calculator, chapter balance chart, publishing checklist, a dyslexia-friendly option; with idioms and proverbs and naming rules per people (Conlang), a heraldry builder and map symbol sets, race body templates and storyboard mode, and an era converter.

From 15 and 18 Nov 2026:
- Ambience sounds while writing (typing sounds are built, 0.128).
- USB export and import for a laptop.
- Import sketches from an iPad.
- A split view.
- A scratchpad per book.

### Decided against
- AI features of any kind.
- Dictation.
- Dramatis personae.

### Known limitations
- Windows only. Screen readers (UI Automation, 0.186) read the drawn controls by name; pressing buttons and choosing from the screen reader, and how Narrator and NVDA actually speak it, have not been tried on a Windows PC yet. The editor's HTML is accessible to screen readers.
- The library folder should be kept out of OneDrive and Dropbox (the app warns). Use Settings › Backups' second folder instead.

## 3. Interface and user experience

**Layout**
- Night-sky top bar: the app mark, where you are, the search pill, the caption buttons.
- A 76 DIP rail on the left: Library, Write, Plan, World, Review, Typeset, Preview, Publish, Settings.
- Pages: a gold kicker, a serif title, tabs, a one-row toolbar (or a tools ▾ menu), then cards on warm paper (light #F4F1EA, dark #12141B).
- Writing keeps a narrow, hideable outline (F3) and an optional details card (F4). When the window (or the interface size) leaves too little room, the outline is a drawer behind an Outline button and cards sit under the page.

**Principles** (the director's answers, 23 Nov)
- Fewer things taking attention.
- One button style, with icons and words.
- One accent.
- Undo instead of questions.
- Quiet notes.
- One-line empty states.
- Comfortable density.
- Light and dark treated equally.
- No menu bars, no scroll bars, no status bar.

**Workflows**
1. Create a world, then a series and books.
2. Write.
3. Build the bible: paste or import pages.
4. Plan on the corkboard or timeline.
5. Review.
6. Typeset.
7. Preview.
8. Publish the editions.

**Accessibility**
- Screen readers (Milestone 10, 0.186): every drawn control is a UI Automation element with a name, a kind (button, link, tab, radio choice, tick box, slider, list item, text box) and, for choices, whether it's chosen. The shared controls name themselves from their words; the Studio names its rail, tabs, side list, book cards (title, number and place in the series, status), choosers, menus and arc headings, and (0.187) Planning's cards (chapter and scene, title, status, synopsis), timeline cards and events, plot threads, parts, structures and beats, the bible's cards, lists, links and mentions, family-tree people and unnamed generations, map pins, the Maps page's layers and buttons, image boards and the world's own relationships. A tooltip becomes the help read after the name. Focus moves are reported, and flash messages are spoken. Right-click menus (0.187) say how many choices they have and read each as it's reached ("Rename, 2 of 8", with its tick, shortcut or submenu); message boxes read their title, words and buttons. Checked in Wine with a UI Automation client (0.186) and with the diagnostic list the Studio writes when `NORTHRAY_ACCESSIBILITY_DUMP` is set (0.187); not yet heard through Narrator or NVDA.
- Keyboard paths throughout, with a shortcut sheet.
- Focus rings.
- WCAG AA contrast for faint text and gold kickers.
- Colour is never the only signal (kinds have icons; statuses have rings and words).
- Tooltips.
- Reduced motion respected in the editor.

## 4. Technical documentation

| Item | Detail |
|---|---|
| Languages | C++20 (app and core); JavaScript (editor, bundled with esbuild) |
| UI | `libs/cjui` (Win32, Direct2D, DirectWrite); WebView2 for the editor, the ebook preview and review copies |
| Storage | SQLite 3.54.1 (WAL), schema version 8 (`Library::kSchemaVersion`); columns added since through an "adds" list without a schema bump |
| Typesetting | HarfBuzz 10.1.0 (with the subsetter); FreeType 2.13.3; stb_image and stb_image_write; miniz; Liang hyphenation patterns from hyph-utf8 |
| Editor | ProseMirror, nspell, re2js, ESDB (SCOWL) dictionaries, WordNet 3.1 thesaurus (`tools/build-thesaurus.mjs`) |
| Import | miniz (EPUB, DOCX, ODT); PDFium (bblanchon/pdfium-binaries) for PDF |
| Fonts | `apps/studio/fonts` (OFL; one Apache 2.0), `fonts/symbols` (Noto) |

Licences: `CREDITS.md` and `apps/studio/licenses/`.

**Structure**

`libs/studiocore/` is portable, with no Windows code:

| Area | Files |
|---|---|
| Library and store | `library.cpp` |
| Manuscript and documents | `manuscript.cpp`, `document.cpp` |
| Import | `import.cpp`, `markup.cpp`, `docx.cpp`, `text.cpp`, `pdf.cpp` |
| Artwork and editions | `artwork.cpp`, `editions.cpp` |
| Bible | `entries.cpp`, `entry_paste.cpp`, `family*.cpp`, `conlang.cpp`, `calendar.cpp`, `ages.cpp`, `continuity.cpp`, `bible_export.cpp`, `words.cpp` |
| Planning and review | `planning.cpp`, `review.cpp`, `reviewcopy.cpp`, `comments.cpp` |
| Typesetting and output | `typeset*.cpp`, `ebook.cpp`, `publish.cpp`, `cover.cpp`, `fonts.cpp`, `headers.cpp` |
| Sync | `sync.cpp` |

`apps/studio/src/`:

| File | Contents |
|---|---|
| `studio_app.cpp/.hpp` | The window, workspaces, fields, settings, summary |
| `studio_writing.cpp` | Writing |
| `studio_world.cpp` | The bible |
| `studio_plan.cpp`, `studio_plot.cpp` | Planning, timeline and structure |
| `studio_planpage.cpp` | A chapter's own page |
| `studio_headers.cpp` | Chapter headers |
| `studio_typeset.cpp`, `studio_preview.cpp`, `studio_publish.cpp`, `studio_cover.cpp` | Output |
| `studio_review.cpp`, `studio_comments.cpp` | Review |
| `studio_paste.cpp` | Paste and import of pages |
| `studio_calendar.cpp` | Calendars |
| `studio_sync.cpp` | GitHub sync |
| `studio_share.cpp` | Sharing the bible |
| `studio_fonts.cpp`, `studio_languages.cpp`, `studio_boards.cpp`, `studio_relations.cpp` | Bible tools |
| `studio_search.cpp` | Search |
| `studio_visual.cpp` | Portraits, kind marks, date chips, rings, the year wheel and strip |
| `studio_pages.cpp` | Shared page pieces |
| `studio_booktypes.cpp` | Book types |
| `web_pane.cpp` | WebView2 host |

`apps/studio/editor/src/`: `editor.js`, `hints.js`, `spell.js`, `style_ui.js`, `namecard.js`, `paste.js`.

`apps/studio/web/`: the built editor, the ebook preview, the review-copy template, dictionaries.

**Data storage**
- **Library folder** (user's choice; default `%USERPROFILE%\Writing Studio Library`):
  - `library.db`.
  - `objects/` (content-addressed by SHA-256).
  - `backups/`: on opening (newest 10), every 30 minutes when changed (newest 20), and on closing.
  - `fonts/world-<id>/`.
  - `cache/appearances-<book>.json` (not synced).
- **App state** (`%LOCALAPPDATA%\NorthRay\Writing Studio\`):
  - `settings.json`.
  - `summary.json`, read by the Launcher and Capture.
  - `crash.log`.
- **Secrets:** the GitHub token in Windows Credential Manager. It is never in files or messages.

**Environment variables** (development only)

| Variable | Use |
|---|---|
| `NORTHRAY_TIMING` | Timing log file |
| `NORTHRAY_FRAME_LOG` | Frame times (cjui) |
| `NORTHRAY_GITHUB_API` | A stand-in GitHub API; only `http://127.0.0.1:` addresses are accepted |
| `STUDIO_DEBUG_IMPORT` | Prints converted HTML |

**Command line**
- `--open-book <id> [--chapter <id>] [--library <folder>]`, passed on to a running copy with WM_COPYDATA.
- `--import-worker`, used internally.

**External integrations**
- GitHub's REST git data API (optional sync).
- WebView2.
- Files read by the Launcher and Capture.

## 5. Development

**Status:** preview, 0.1 to 0.172 (202 entries in the release notes).

**Milestones**

| Milestone | Release |
|---|---|
| 1. Library | 0.1 to 0.4 |
| 2. Editor | 0.5 |
| 3. Import | 0.6 |
| 4. Artwork | 0.8 |
| 5. Typesetting | 0.9 |
| 6. Preview | 0.11 |
| 7. Publishing | 0.12 and 0.13 |
| 8. Worldbuilding and planning | 0.14 and 0.15 |
| 9. Review | 0.16 and 0.18 |

Milestone 10, release (accessibility, performance and recovery testing), is **under way** (0.186): performance timed on a large library, crash recovery tested, screen-reader support added; it closes once it has been heard on a Windows PC.

Since then:
- 0.20 to 0.35: writing tools, the bible, polish.
- 0.36 to 0.62: bible depth, imports, family, sync.
- 0.64 to 0.72: two UI/UX passes and speed.
- 0.73 to 0.86: book types, calendars, plans in the bible, ages and checks.
- 0.87 and 0.88: visuals and drawing speed.
- 0.89 to 0.92: chapter headers, the chapter page, scene breaks, openings in Writing.
- 0.93: scrolling confirmations.
- 0.94 to 0.99: Import many pages, Markdown export, interface size, page zoom, layouts that follow the window.
- 0.100 to 0.107: visible toolbars, character icons, viewpoints over the text and in print, Save as Word, chapter date lines.
- 0.108 to 0.113: scene dates, viewpoint scene breaks, paste fixes, NorthRay Glyph symbols in books and ebooks.
- 0.114 to 0.117: NorthRay Conlang and Drawing, goals with deadlines, set-ups and pay-offs.
- 0.118 to 0.125: series-wide find and replace, manuscript submission, the Word round trip, import-friendly files (plans, comments, designs, calendars, languages) and name ideas.
- 0.126 to 0.135: the size-70 British-first dictionary, bible names in colour, typing sounds (recorded from 0.131), reopening exactly where you left off, the side panel on bible pages and then every page, one import that adds or replaces with a preview (bible pages, languages, calendars and plans), and less text on the page.
- 0.136 to 0.164: book versions of bible pages (in every export from 0.142 and 0.143, imported by title from 0.145, numbered by series from 0.147), the bible as PowerPoint, a colour wheel, inner-text styles with Convert marked text, Glyph symbols on name cards, animations at the display's rate, inner text converted as it's pasted, calendar eras that count from 0, colour palettes on bible pages, two-way relationship wording, palettes shared with NorthRay Drawing, a name clash finder, Planning in calendar dates, script versions of a book, screenplays, starting a plan again, template export, TV, stage and audio script formats, in-app guidance for changing prose into script, a whole world as a ZIP, your own recording of a word, read aloud, importing several language files at once, and choosing your own bible quotes.

**Outstanding**
- Verify the editor features on Windows.
- Milestone 10.
- The planned list above.
- UI Automation.
- PDF/X validation with a real preflight tool.

**Technical debt**
- `studio_app.cpp` and `studio_world.cpp` are very large.
- `docs/studio/FORMAT.md` says "schema version 3" in its title and 7 in its table, while the code is 8 plus added columns. It needs a refresh.
- `shared/metadata/apps/writing-studio.json`'s description and features were brought up to date on 30 Nov 2026 (0.145); keep them in step when big features land.

## 6. Maintenance

**Run:** `WritingStudio-Setup`, or `build/windows/apps/studio/WritingStudio.exe`.

**Build**

```
cd apps/studio/editor && npm install && npm run build     # editor bundle -> apps/studio/web/editor.js
timeout 1500 cmake --build build/windows --target WritingStudio -j6   # after tools/build-windows.sh has configured build/windows
```

**Test**

| Suite | How to run | Result on 1 Dec 2026 |
|---|---|---|
| Core | `ninja -C build/native studiocore_tests && ASAN_OPTIONS=detect_leaks=0 build/native/studiocore_tests` | 3,596 checks, all passing (`ctest` in `build/native`: 7 of 7) |
| Editor | `cd apps/studio/editor && npm test` | 50 tests, all passing; in Chromium, `node tools/editor-names-check.cjs <folder>` (19 checks), `node tools/editor-sounds-check.cjs <folder>` (7 checks), `node tools/editor-inner-check.cjs <folder>` (13 checks) and `node tools/editor-symbol-card-check.cjs <folder>` (5 checks) |

**Inspection tools** (built with the native tests)

| Tool | What it does |
|---|---|
| `studio_seed_demo <folder>` | Makes the invented demo library used for screenshots |
| `python3 -I tools/wine-survey.py <out> [--size WxH] [--dark] [--zoom 1.5] [--only a,b]` | A screenshot of about 40 pages in Wine (a virtual desktop on Xvfb), each reached through the saved place (0.129) |
| `studio_typeset_dump` | A sample book's pages, PDF, print PDF, EPUB and pre-flight |
| `studio_import_dump` | What an import finds |
| `studio_bible_dump` | A bible site and PDF |
| `studio_bench_seed` | 600 entries and an 80-chapter book, for speed |
| `studio_sync_dump` | Round-trips a library through sync |

**Editor harness:** `tools/editor-harness.cjs` runs the editor in Chromium (Playwright) with a stand-in host.

**Troubleshooting**

| Problem | Cause and fix |
|---|---|
| The editor is blank | The WebView2 Runtime is missing |
| A library won't open | Its schema is newer than this build; or restore a copy from `backups/` |
| Sync errors | The token or repository permission; messages never include the token. Big worlds are sent in batches |
| A slow first open of the bible | The appearance cache is being built; later opens use `cache/` |

**Implementation notes**
- Every library change runs in a transaction.
- Imports run in a separate process.
- Never trust ZIP entries: path, size and ratio limits apply.
- Comments never reach published output.
- A whole-book plan import replaces only what the plan covers, and trashes only empty nodes.
- Bump the suite `VERSION` with every Studio release, because installers carry the suite version.
