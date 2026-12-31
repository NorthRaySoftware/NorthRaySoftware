# Writing & Publishing Studio: architecture

Status: **Milestones 1-4 and 6 built, Milestone 5 (typesetting) first version** (Author Library, manuscript editor, import from EPUB, Word, OpenDocument, HTML, Markdown and text with PDF experimental, the artwork library, and typesetting with PDF export). Next: Milestone 7, publishing (PDF/X and EPUB). Last updated 13 November 2026. Developed by the NorthRay Software project. The Studio is a product for any author.

This records the research findings that shaped the design (full report: the research brief of 13 Nov 2026), the decisions taken, and what each later milestone builds on.

## 0.190.0: author profiles (suite 0.286.0, 31 Dec 2026)

- The director's request of 31 Dec ("author profiles"; then "set which world each author writes"). `studio/authors.hpp`: `Profile{id, name, legalName, bio, photoBlob, website, worlds}` in the library setting `author-profiles` (JSON array); a book's profile id in `book-author:<book>`. `setProfile` writes the profile's names onto the book (`namesFor`: Author is the legal name or the name, Pen name the name when it differs), `applyProfile` onto every book using it, `forBook` orders the world's authors first, `soleAuthorOf` gives a world's only author, `fromBooks`/`linkBooksByName` make profiles from the books' shown names. No schema change: settings travel with sync, ZIPs and backups like any other.
- About the author: `aboutPageOn` (the profile has a bio, and `about-author:<book>` isn't "0") makes `typeset::snapshot` add a back-matter chapter (node `kAboutNode`, matter 2) from `aboutDoc` (the photo as an image at 40% width, the bio's paragraphs, the website). So the typeset book, PDF, ebook and Word document have it; `submission::manuscriptSource` leaves back matter out, so manuscripts don't.
- App (`studio_authors.cpp`): `View::Authors` (appended, so saved views keep their numbers) as a Library tab and sidebar row; author cards (photo or initials, name, pen name of, worlds, books, bio); `Focus::Author` with its panel (name FName, own name FAuthor, photo through `chooseImage(Focus::Author)`, bio FSynopsis, website FSubtitle, worlds as chips, the books, Remove with Undo, the books keeping their names). Committing a profile applies it to its books. Book settings and the book panel: Author profile (the card picker, `PickItem::photo`, with + New author) and About the author page Printed / Left out, or a link to write the bio. `newBook` gives a new book its world's sole author.
- Tested: `testAuthorProfiles190` (making from books with pen names and worlds, linking, renaming through the profile, choosing and clearing, the chooser order, the sole author, a removed profile, reopening, the About page on and off and absent from manuscripts); core tests 4,180, ctest. Wine: the Authors tab (empty, made from the demo books, the panel), the book's Author profile and its card picker, and the About the author page as the typeset book's last page. Not done: an About the author section on the bible website. Not run on a Windows PC.

## 0.189.0: books as one PDF, card choosers, book by book (suite 0.285.0, 31 Dec 2026)

- The director's requests of 25 Dec. `typeset::pdfBytesOf(books, title, author, error, options)` writes several typeset books into one PDF: each book's fonts embedded as its own objects, pictures stored once, each page with its own book's MediaBox and TrimBox (bleed parity counted per book), and with two or more books an `/Outlines` tree with an entry per book (`/PageMode /UseOutlines`). `pdfBytes` now calls it with one book; `writePdfOf` writes atomically. Tests: two books of different sizes give the summed `/Count`, both MediaBoxes, the outline titles in order; one book has no outline; none is an error.
- `studio_combined.cpp` (`cp_`): the Books as one PDF window over the page, from All books and the series page (the series' books in reading order). Rows with cover, place in series, Move up, Move down and Remove; + Add books… opens the card picker with several; Export typesets each book with its own design (`typeset:<book>`) on a worker thread and posts back through `WM_APP_CALL`. Books with no chapters are skipped and listed. Esc closes it; fields under it are hidden. `NORTHRAY_TEST_SAVE_DIR` makes `askSavePath` return a file in that folder without a dialog (tests only; `wine-survey.py` sets it).
- The picker is a card window (`studio_picker.cpp`): `PickItem` gains `book` (its cover), `entry` (its portrait) and `mark` (a short mark on a tile); cards are 150×178 when any item has one, else 180×62, in as many columns as fit, scrolled by the wheel, with the arrows moving by row and column. `openPickerSeveral(title, items, onDone)` keeps the window open, ticks cards and adds Done; `closePicker` runs `onDone`. Accessible names give label, detail, chosen and position. The picker's search field is now placed before `focusFieldSoon_` is handled, so it takes the keys from the first frame.
- Book by book: on a world's character or creature page, `wb_.bookOrder` gives one section per book (`bookPlaceLabel`), with `cal::agesThroughBooks` for the age, the book note (`bn:<book>`, FBookNote) with a placeholder, the versions for that book (`versionsUnder` with a book filter; headed by part and From this book on / Only in this book), + A change in this book (a picker of Summary, Details and the page's sections, adding a `Version` and editing it) and Show the page as of this book (`wb_.asOf`). Under each part a line counts its versions instead. Other kinds keep versions under their parts and notes as before. No data changed.
- Name cards: `sendView` adds `book` (series label and title), `bookNote`, `changed` (the as-of summary or details differ) and, for characters and creatures, `age` (ageless, looks, or `ageText` for that book). `namecard.js` shows them in a band under the summary when there's an age, a note or a change. Checked with `tools/editor-bookcard-check.cjs` in Chromium.
- Tested: core tests 4,148, ctest 8/8, editor tests 54; Wine: the PDF window, the card picker (search, toggling, Done), an export (with books left out), the book-by-book sections with versions, a note and an age. Not run on a Windows PC; in Wine the picker's search box draws stale pixels behind its text (the keys reach it), which needs checking on Windows.

## 0.188.0: time spent not ageing (suite 0.277.0, 24 Dec 2026)

- The director's request of 24 Dec. `cal::AgePause` and `Birth::pauses`, read by `birthOf` from "Not ageing" lines (`isAgePauseLabel`: also Not aging, Stopped ageing and the like; `parseAgePause`: "A to B | why", "until", an en dash; "birth" or "from birth" as the start; no end, "now" or "onwards" for an open one; dates or years alone, a year alone making the age "about").
- `cal::livedBirth(c, b, day)`: the birth moved on by the time not ageing before `day`, overlapping gaps counted once, an open gap or one still going counted up to `day`. A gap whose ends share a month and day moves the birth by whole years, so the birthday keeps its day; any other gap moves it by days. `agesThroughBooks` works out `age` from it and `sinceBirth` from the real birth, with `paused`, `frozen` and `frozenWhy`; no "turns" when frozen or when a gap starts or ends inside the book. `ageText` adds ", not ageing: why" and " (born N years ago)". Checks (`ageDisagreement`), the bible page, the website and PDF (`agesOfEntry`) all go through these. The bible page's "lived N years" uses `livedBirth` at the death.
- Spoilers: `bible::View::detailValue` leaves a Not ageing line out of a reader's guide or an as-of view when it starts after the as-of book's last calendar day, and shows "A onwards | why" for one still going on then. Used by the website's details box and the PDF/Word details.
- Not built (the request's "could come later"): ageing at a rate (half speed, a realm's "Time there").
- Tests: Mara-style whole-year gap (13, born 23 years ago, turns 14 in its chapter), an open gap (frozen at 21), a 60-day gap after book one (24, born 25 years ago; hidden from book one's guide, its end hidden when it spans the book), years alone, two gaps, from birth, and lines that don't read. Wine: a character page with "Born: 5 Kelpmonth 1009 FL" and "Not ageing: 5 Kelpmonth 1027 FL to 5 Kelpmonth 1327 FL | enchanted sleep" in a book starting 1 Kelpmonth 1329 FL shows "19 (born 319 years ago), turns 20 during this book (5 Kelpmonth, in …)".

## 0.187.0: Milestone 10, screen readers continued (suite 0.276.0, 24 Dec 2026)

- Names (`accessible()`) for Planning's board cards ("Chapter 2: Title, Draft. Synopsis…", ListItem, chosen), their status, title, synopsis and viewpoint hits; timeline cards and events; plot threads and their ticks (CheckBox); parts; structure templates and beats; unplaced chips and their Place links; scene cards on a chapter's page; the bible's cards and rows (`StudioApp::entrySpoken`: name, kind, facets, summary), tree rows, member, web, place and family chips, mentions; family-tree cards (picked, married in, tree root) and unnamed nodes; map pins (the pin's label is no longer a second Tab stop); the Maps page's pills, layer rows (Show and Lock as CheckBoxes) and zoom; image-board pictures; the world's own relationships. The Maps page's click-catching card backgrounds no longer take Tab stops.
- `Hit::help`: when `accessible()` names an area that also has a tooltip, the tooltip is kept as UIA HelpText.
- `cjui::speak(HWND, text)` (uia.cpp): a UIA notification raised from `UiaHostProviderFromHwnd` of any window, for windows without the app's own elements. Menus (`menu.cpp`, `Session::speakHover`) say "Menu, N choices" on opening and each choice reached from the keyboard or the menu's search ("Rename, ticked, Ctrl+R, 2 of 8"); submenus say "Submenu". Message boxes (`dialog.cpp`) read title, words, buttons and the default on opening, and the button reached with Tab or the arrows; askText reads its title and how to finish.
- Testing: `NORTHRAY_ACCESSIBILITY_DUMP=<path>` makes every frame write the exposed elements (control type, id, name, chosen, help, in UIA order) to that file; `tools/wine-survey.py` passes it and its `names:<tag>` step copies the list. The UIA client used for 0.186 stalls in `ElementFromHandle` under Wine now, with 0.186's own build as well, so it's a Wine-side problem, not this change. Pages checked: series, Planning board, timeline, structure, threads, a chapter's plan page, the bible's cards, characters, a place page, relationships and a family tree: all exposed controls named. Not checked: the Maps page and unnamed-generation cards in Wine; anything spoken (there's no screen reader to hear it in Wine).

## 0.186.0: Milestone 10, screen readers, performance and crash recovery (suite 0.275.0, 24 Dec 2026)

- UI Automation in cjui (`libs/cjui/src/uia.cpp`, the director's choice of 24 Dec: in shared code, so every app gets it). `Hit` gains `name`, `role` (`AccRole`: Button, Link, Radio, Tab, CheckBox, Slider, ListItem, Edit, Text), `selected` and `value`. `accessible(id, name, role, selected)` records them each frame (like `tooltip`); at the end of `paint` they and the tooltips are merged into the hits. The built-in controls call it themselves (button, linkText, linkButton, segmented, chips, choiceList; slider sets Slider and its value). `WM_GETOBJECT` with `UiaRootObjectId` makes the root provider (`UiaRoot`: Simple, Fragment, FragmentRoot) on first ask; its children are `UiaElement`s, one per exposed hit (focusable or named, `#` ids skipped, first of a repeated id), in paint order, looked up by id each call so they survive frames and answer `UIA_E_ELEMENTNOTAVAILABLE` once gone. Patterns: Invoke (buttons, links), SelectionItem (radios, tabs, list items), Toggle (tick boxes); a press is posted to the window (`WM_APP+0x3A1`) and run from its loop. Focus changes raise `AutomationFocusChanged`; a change in the exposed ids raises `StructureChanged`; `announce()` (and every `flash`) raises a notification. `UIAutomationCore.dll` is loaded at run time (no import library in MinGW); `uiaDestroy` disconnects on `WM_DESTROY`. Links `oleaut32` and `uuid`.
- Studio names: rail items (Tab, chosen), layout toggles (CheckBox), side list rows (ListItem, with counts), section + buttons, review toggles, page tabs (Tab, with counts), menu buttons (", menu"), editable areas (Edit, their tip), world and series cards and links, book cards and rows (`bookSpoken`: title, number, place in series, status), outline rows on a book page, every chooser box (value + ", choose"), the arc headings' Change.
- Checked in Wine 9 with a UI Automation client (`IUIAutomation::ElementFromHandle`, `FindAll` children): 42 elements on the series page with the right names, kinds and screen rectangles. Wine's client didn't return patterns, so pressing and choosing from a screen reader, and Narrator or NVDA speaking, need a Windows PC. Menus and message boxes are separate windows and are not covered yet; nor are the corkboard cards, bible cards, maps and the family tree, which still need names.
- Performance (release build, `studio_bench_seed --time`, now also typesetting and counting each book): a 600-entry bible library opens in 38 ms, families 5 ms; a 200,000-word book of 80 chapters typesets to 579 pages and is counted in 1.2 s on the background thread.
- Crash recovery (`testCrashRecovery186`, POSIX): a process killed with a transaction open leaves none of it; one killed at random moments while adding books and reordering a series (four rounds) always leaves a library that passes `PRAGMA integrity_check`, opens, has every finished book in the series and numbered, and keeps the chapter text. A forked child shares the parent's id generator, so the test moves it on; separate processes seed their own.

## 0.185.0: page targets, the spine estimate, major arcs, supplementary works (suite 0.274.0, 24 Dec 2026)

- Page targets (`studio/pagetargets.hpp`): `count(typeset::Book)` gives the total and each manuscript node's pages from a real typesetting run. The typesetter now carries the node on every page (`Source::Section.node`, `Flow.node`, `Page.node`; a blank recto filler stays with the node before it). `pagesOf` sums a part's chapters. A chapter's target is the `nodes.target_pages` column (`ManuscriptNode.targetPages`); the book's is `targetPages` in the plan setting `plan:<book>`. Plan text carries `Target pages: N` per chapter and `Page goal: N pages` in the header. The app counts in a worker thread (`studio_pagetargets.cpp`): three seconds after the last change, at most every ten seconds for the same design, posting the result through `WM_APP_CALL`. The rings are on the Planning header, the chapter panel and page, corkboard cards and the Typesetting Design tab.
- Spine estimate: `SpineSettings{paper, ownPpi, binding}` in the setting `spine:<book>` (defaults from the paperback or hardback edition); `papers()` gives white 444, cream 400 and thick 333 pages per inch, or the author's own (100 to 1500). `spine(pages, s)` rounds pages up to even, divides by pages per inch, and adds 0.25 in of boards for a hardback. `drawSpineCard` shows mm and inches, a warning when the spine is too thin for words, and the paper and binding controls. Labelled an estimate throughout.
- Supplementary works: `SeriesRole` gains `Before`, `After` and `Alternate` (ids `before`, `after`, `alternate`; the old values keep their numbers). `seriesCategory` maps them to 1 to 5 and `seriesAnchored` marks the four that sit under a main book. `Membership.during` now holds the main book for all four; `setSeriesRole` only accepts a main book as host, and a book that stops being a main book passes its works on as Between. `booksInSeries` (reading order) puts each main book's works straight after it in category order; `autoNumbers` gives `<main>.<category> <letter>` (A to Z by order within the category; Between uses the main book before it, 0 before the first). The 27th work in one category is left unnumbered: the director asked that no scheme past Z be invented without discussing it. `usesAutoNumbers` also accepts the 0.73 numbers (2.5, 2.1), so those series move to the new numbers on their next renumbering. Adding a book to an automatically numbered series renumbers it, so a new main book after supplementary works gets the next main number.
- Major arcs: `Series.arcs` (`series.arcs`, JSON `[{id, name}]` in order) and `Membership.arcId` (`memberships.arc_id`). Library: `addArc`, `renameArc`, `moveArc`, `deleteArc` (books stay, in no arc), `setBookArc` (to the end of that arc), `arcOf` (a supplementary work reads in its main book's arc; a Between book with none in the arc of the main book before it). With arcs, `booksInSeries` sorts the top-level books by arc then reading order, books in no arc last, and `resequenceTx` rewrites reading order to match after each arc change. Sync and the world ZIP carry the new columns through the generic row JSON; the library JSON export has `arcs` and `arcId`. `placementPhrase` gives the Plan and bible words (", set immediately before X", ", alternate perspective on X", ", in arc Y"), which the plan import reads back (making an arc by name if needed).
- App: the series page draws one shelf per arc under an ARC heading with Change (rename, move, delete with Undo); a drop on another arc's book moves the book into that arc first (`Drop::ToArc` for an empty arc). The role chooser on a book's page offers the five kinds, each choosing a main book, and Major arc. The last-place restore now includes series pages.
- Tested: core tests (`testPageTargets185`, `testArcsAndSupplements185`, `testLegacyNumbers185`; updated sub-book numbering in `testSubBooks`), ctest, editor tests, and Wine runs of Planning, the chapter page, Typesetting's spine card and the series page with arcs and supplementary works (shelf and list). Not run on a Windows PC.

## 0.184.0: voices per character, the reading light, On the map, partner kinds, arranged family trees (suite 0.273.0, 17 Dec 2026)

- Read aloud (`studio/readaloud.hpp`): `blocks(docJson)` lists the editor's textblocks (paragraphs and headings, in document order, with the paragraph's `speaker` attribute, which `document.cpp`'s sanitiser now keeps). `stretches(blocks, people)` splits each block into sentences (abbreviations and initials don't end one) and quoted runs (double quotes, or British single quotes when they pair), with UTF-16 offsets so the editor can light them. A quoted stretch's speaker: the block's `speaker` ("-" is the narrator), else a dialogue tag (a name or pronoun beside a speech verb next to the quote; a pronoun goes to the last person of that pronoun), else the one person named in the block's narration, else turn-taking between the last two speakers. `Person` carries search names and a pronoun from `pronounFromDetails`.
- App: `readAloud` reads stretch by stretch in the speaker's voice (setting `readvoice:entry:<id>`, else `readvoice`); before each it posts `readHighlight {block, from, to}` to the editor through `WM_APP_CALL` (block -1 clears it). Skipped Conlang words go to the editor as `readSkipped` (dotted underline decorations) and to the toolbar as Left out (N) (`showReadSkipped`). Right-click sends `contextPara {block, quoted, speaker}` first, so the menu can offer Who says this line, which sends `setSpeaker`.
- Editor: paragraph attr `speaker` (`data-speaker`), a `readLook` plugin with the highlight and skipped-word decorations, scrolled into the middle third; `.reading` and `.read-skipped` in `editor.css` (the light respects reduced motion). Checked by `tools/editor-readaloud-check.cjs` in Chromium.
- On the map: `worldmaps::spotsOf(maps, entry)` lists each label linked to the entry with its map and view; the place and realm pages show On the map ›, and `showOnWorldMap` opens the map, sets the view and flies the camera there (`wm_.flyTo`, consumed after the camera is sized).
- Partner kinds: `PartnerKind {label, how, former, menu}` in `entries.cpp`, one table for menus, words (`partnerWord`), the tree's double lines (`marriageLike`) and the family's in-law test. `Surviving spouse of` and `Late spouse of` are a pair (the living one is the widow). `familyOf` ranks a couple's links (marriage-like over engaged/promised over others) and keeps `formerHow`. `relationFor` reads ex-, separated, late, widow, civil partner, dating, lover and mate before its fuzzy match.
- Family nodes: `FamilyNode {id "fn…", kind generations|person, label, count, parents, children}` saved per scope (`familynodes:<world or book:id>`), cached in `Library`; `nodeLinksOf` gives the family code pseudo Parent of links, so layout and drawing treat a node like a person with no page (`familyName` for its words). Card places (`famplaces:<scope>:<root>:family|own`, [x, y] in card steps) override the layout's cells in the app and in `family_tree.cpp`'s picture; couples on different rows draw a straight line. Dragging starts after 5 px, snaps to quarter steps and offers Undo; Tidy clears the places.
- Tests: `testReadAloud184`, `testOnTheMap184`, `testPartnerKinds184`, `testFamilyNodes184`; two older `relationFor` expectations changed on purpose (ex-wife is now Divorced from, late husband is Surviving spouse of).

## 0.183.0: a world as a folder of text files (suite 0.272.0, 11 Dec 2026)

- `studio/textfolder.hpp`, `textfolder.cpp`, `textfolder_markdown.cpp`. `render(lib, world)` gives units (key, path, text): `node:<id>` (a chapter or scene file: header with title, kind, status, part, summary, id, then Markdown from `docToMarkdown`), `plan:<book>` (`planningMarkdown`), `comments:<book>` (`commentsText`), `bible:<kind>` (`exportMarkdown` for one kind with a stable `exportedAt`, pictures in `Bible/pictures`), `lang:<id>` (`conlang::exportMarkdown`), `maps` and `readme` (write only).
- `sync(lib, world, folder)`: per unit, state in setting `textfolder:<world>` ({path, rb: hash of the Studio rendering, fb: hash of the file}). Only the Studio changed: write. Only the file changed: `applyUnit` (header via `updateNode`; text via `markdownToDoc(body, old)` then `restoreNodeText`, which keeps the old text as a version; plan via `importPlanning`; comments via `importCommentsText`; bible via `importPages`; languages via `replaceParts`), the file left as written and `rb` taken from a fresh render. Both: the Studio's kept, the file saved as "name (changed outside).md". A unit gone from the Studio loses its file if unchanged. New `.md` files in a book's folder become chapters (written again with an id). Chapters are found by the `id` in their header, so a renamed or moved file still matches.
- Markdown: `markdownToDoc` aligns paragraphs by an LCS over their Markdown; identical ones reuse the old node (style, fonts, inner marks, images' placement), edited ones in a same-size gap take the old paragraph style, new ones are Body. Soft line breaks join; `\` + newline is a hard break. Nested lists flatten.
- App (`studio_textfolder.cpp`): World page row, `textfolder-path:<world>` (not synced: sync.cpp skips `setting:textfolder*`), `textFolderTick` every 2 s: `Library::changeCount()` (sqlite3_total_changes) quiet for two ticks, or the files' times/sizes changed, then `syncTextFolder`, which reloads the editor if the open chapter was read.
- Tested: core tests for the converter, the round trip, outside edits, conflicts, new files, trashing, bible reading and that the folder choice isn't in `worldFiles` (3,835 checks); a Wine run with the folder preset wrote the files. Not run on Windows. Not built: deleting a chapter by deleting its file, languages' new files, reading `Maps.md`, changing a part's title from files.

## 0.182.0: key sounds and word delete in popup boxes (suite 0.271.0, 8 Dec 2026)

- Report: typing sounds in "every text box" didn't sound. In Wine (no sound card) a temporary log showed `keySound` reached and played for each key in a bible page's box, so the logic runs; I couldn't reproduce silence and couldn't hear output.
- Real gaps fixed: the rename and ask-text boxes of `cjui::askText` (dialog.cpp) were never given the subclass, and `keySound` required the main window to be in front, which a popup isn't. `cjui::editHook()` is called with each dialog text box; Writing Studio sets it (in `createFields`) to add `keyAssist`. `keySound` now checks the foreground window belongs to this process.
- Still unknown on a real PC: whether Windows plays the in-memory WAV (`PlaySoundW`, SND_MEMORY|SND_ASYNC) on the director's machine; asked for which set and which box.

## 0.181.0: word delete, keyboard sounds, typing shortcuts, a book font and Conlang read aloud (suite 0.270.0, 8 Dec 2026)

- Native text boxes (`createFields`) share the `keyAssist` subclass (studio_app.cpp): Ctrl+Backspace/Delete delete a word Word-style (`charClass`, EM_GETSEL/EM_REPLACESEL, the 0x7F char swallowed) and every key plays a sound through `StudioApp::keySound(kind)` (the PC's set and volume from `writingView`; random WAV from `web/sounds/<set>/`; world setting `keysounds:<world>` "0" turns it off; none in password boxes). The editor already had Mod-Backspace/Delete; `sounds.js` `kindOf` now sounds Ctrl+Backspace/Delete/Z/Y/X/V/C/B/I/U. `sendView` sends sound "off" for a silenced world.
- `editor/src/symbols.js` (tested): IMMEDIATE and AFTER_SPACE tables and `replacement(before, typed, custom)`. `symbolTyping` plugin in editor.js (handleTextInput) inserts the symbol and Backspace undoes it. The world's own pairs are `typing:<world>` (JSON array, at most 200, from at least 2 characters) sent as `msg.typing`.
- Book font: `typeset:<book>` JSON "font" plus `bookfont:<book>`; `chooseBookFont`/`bookFontLabel` (studio_typeset.cpp) pick from `ts::fontFamilies`; `editorFonts` adds the family; `sendView` sends `bookFont`, used as `--text-font`. Ebook and print follow `typeset:<book>`.
- Read aloud: `studio/readaloud.hpp` gains `wordIpa(lang, word)` (own IPA with brackets trimmed, else the letters through the first spelling system, longest first) and `sapiPhonemes(ipa)` (US English codes; stress becomes a 1 after the vowel). `Voice` (studio_languages.cpp) now lists voices, selects one, and speaks `<pron sym>` XML; falls back to plain text if that fails. Settings `readvoice` and `readvoice:<language id>`. Unspeakable words are named in the start note.
- Tested: core tests (wordIpa, sapiPhonemes), editor tests (symbols, sounds: 54). The Windows build compiles. Nothing here has run on Windows; whether the voice honours `<pron>` for non-English voices is unknown. Per-character voices and highlighting skipped words in the text are not built.

## 0.180.0: the globe removed (8 Dec 2026)

- `worldmaps::load` forces `shape = "plane"`; the globe fields (`globeSize`, `north`, `tilt`, a picture's `globeWidth/Lon/Lat`, `coverage`) are still read and written so nothing is lost. The Markdown export no longer writes Shape or the globe lines (import ignores them); `Scale:` is written for every map.
- `studio_maps.cpp`: `wmDrawGlobe`, `wmGlobeMenu`, `wmGlobePoint`, the Map menu's shape items, Arrange pictures, rotate and spin, the globe branches of mouse, wheel and keys and the camera's coasting and follow are deleted. `wm_` still carries unused globe members (`tex`, `texKey`, `roll`, `spin`...), and `globe.hpp` stays because `flatten`, `encodePng`, `decode` and `drawMarker` are shared with the website and printed bible.
- `map_site.cpp`: the six shots and the in-page turnable globe are gone. Compile-checked and core tests only.

## 0.179.0: a flowing bookshelf (8 Dec 2026)

- `bookShelf` (gallery) lays out `Item`s by x/y instead of a fixed grid: a sub-book (membership role During or Between) gets a slot as wide as its cover (at least 84 px), a 12 px gap to the book before it and `tucked = true`; others keep 26 px (20 compact). `bookCard` takes `baseW`/`coverX` so the shelf places the cover. Lines are drawn between consecutive covers in a row; a Between book reaches faintly to the next main book.
- Library settings `shelf-lines` (default on), `shelf-compact`, `shelf-group` (grouping sorts by type name, adds captions, turns tucking and drag-drop off).
- The progress ring moved to the cover's left and only shows when the cover is 90 px or wider. Compile-checked only; not run on Windows.

## 0.178.0: measuring maps, rotate, Edit in Drawing (8 Dec 2026)

- `worldmaps::Map::size/unit` (a globe's way round, a plane's width), `globeDistance` (great circle), `planeDistance`, `parseScale`, `travelTimes`, `formatDistance`, `formatDays`; the Markdown map part has a `Scale:` line. Tested in `testMapScale178`.
- Maps tool 3 (key M): `wm_.rA/rB/rax/ray/rbx/rby` hold two points (lon/lat on a globe, map units on a plane). The globe line is a slerp sampled 64 times and projected with `globe::project`, hidden segments dropped. The readout card is `drawReadout` in `studio_maps.cpp`; `Scale…` uses `cjui::askText`.
- Rotate: `look.north = map.north + wm_.roll`, eased by `wmStepCamera`.
- Edit in Drawing: `NorthRayDrawing --piece scope,map,piece`; `draw::Doc::pieceKey` is persisted so Drawing saves back to `drawing:piece:<id>`.
- Not run on Windows (compile-checked, native tests only).

## What we're competing with, and the gap

| Product | Best at | Weak at | What we take |
|---|---|---|---|
| Reedsy Studio | Free browser editor, goals, version timeline, boards | Online-only, account needed, template formatting, paywalled planning | Goal engine, version browser, boards as views over world records |
| Atticus | Writing and formatting in one, theme builder, cross-platform | Browser-engine print composition, fewer trims | Theme builder, nonfiction elements; beat it on print quality |
| Vellum | Best default styles and print micro-typography, previews | Mac-only, formatting only, little control | "Beautiful by default", per-retailer exports, device previews; Windows is the gap |
| Scrivener | Binder, corkboard, outliner, research, snapshots | Compile is hard; weak print typography | Binder/corkboard/outliner as views of one tree, per-scene snapshots |
| Calibre / Sigil | EPUB metadata, conversion, XHTML editing, EPUBCheck | GPL; no manuscript model | Behaviour only (no code: GPL) |
| Manuskript | Characters, plots, worldbuilding | Little maintenance, basic export | World-level records linked to scenes |
| InDesign / Affinity / Scribus | Page geometry, PDF/X, preflight | Steep, no manuscript structure | Prepress rigour behind a Vellum-simple interface |

The defensible core is **print quality, offline reliability and long-manuscript performance** on Windows. Real-time cloud collaboration isn't the core.

## Decisions

1. **Stack: C++20, Win32 + Direct2D/DirectWrite, CMake, MinGW static builds**, the same as the rest of the suite. Qt was rejected (LGPL relinking duties with static builds, and its text layout doesn't solve book composition). Rust/Typst was rejected for the core: Typst can't produce PDF/X (its issue #6012 is still open), and IngramSpark requires PDF/X-1a or PDF/X-3.
2. **One layout engine.** From Milestone 5: HarfBuzz + FreeType shaping, libunibreak, libhyphen (MPL licence option), an in-house Knuth–Plass line breaker and page builder. It outputs a **page display list**. The Direct2D preview and the PDF writer (with Little CMS for colour) both draw that same list, so the preview can't drift from the export. This is the largest piece of work (roughly 9–15 developer-months to novel-grade quality).
3. **Library storage: a folder with a SQLite database** (`library.db`, WAL mode, transactions, schema version), a content-addressed `objects/` store for images, fonts and snapshot payloads, and rotating `backups/`. SQLite is public domain and the most-tested storage engine there is.
4. **Organisation is metadata, never file location.** Books link to series through *membership* rows (reading order, chronological order, number, kind). Moving a book between series, making it standalone, or moving it to another world changes rows inside one transaction; no files move, and nothing is duplicated.
5. **Editor (Milestone 2):** ProseMirror (MIT) inside WebView2, editing one chapter or scene at a time, with the C++ core as the source of truth. Styles are semantic ("Body", "Chapter Title"), so changing one restyles the whole book. A native editor stays possible later because the model and editor are separate.
6. **Licence rule:** permissive dependencies only (public domain, MIT, BSD, zlib, Apache-2.0, or the MPL option where a library offers it). No GPL/AGPL code linked or bundled: not MuPDF, CKEditor 5, pandoc, Calibre, Sigil or Scribus. EPUBCheck (BSD) will run as a separate optional process.
7. **Print targets (Milestone 7):** IngramSpark's stricter rules by default: PDF/X-1a:2001 (or X-3), CMYK or grey with 100% K body text, ink limit 240%, 0.125 in bleed, 300 ppi images, fonts embedded according to their licence flags (OS/2 `fsType`). EPUB 3.3 with an NCX fallback, plus accessibility metadata.
8. **Imports (Milestone 3):** EPUB (refusing DRM: Adobe ADEPT, Apple FairPlay, Readium LCP; allowing font obfuscation), DOCX, ODT, Markdown, HTML, TXT, each converted into the Studio's own model. ZIP entries are treated as untrusted (no path traversal, size and ratio limits, no nested archives), and HTML/SVG is sanitised.

## Layers

```
libs/studiocore   portable C++ (no Windows code; tested on Linux and Windows)
  model           Library, World, Series, Book, Membership, statuses
  store           SQLite schema + migrations, transactions, trash, backups, export
apps/studio       Windows app: top bar (workspaces, Settings), library sidebar, world/series/book pages,
                  properties panel (native edit controls), cover images (WIC)
later:
  core.text       HarfBuzz/FreeType shaping, hyphenation, line-break opportunities
  core.layout     Knuth–Plass paragraphs, page builder -> PageDisplayList
  render.d2d      preview: draws the PageDisplayList
  export.pdf      PDF/X writer: draws the same PageDisplayList
  export.epub     walks the semantic model (not pages)
  import.*        EPUB, DOCX, ODT, Markdown, HTML, TXT -> semantic model
```

Library hierarchy, manuscript content, worldbuilding data, typesetting rules and exporters stay in separate modules and tables.

## Milestone plan

| # | Milestone | State |
|---|---|---|
| 1 | Foundation, library format, Author Library (World → Series → Book) | **Built** (see below) |
| 2 | Manuscript editor: parts, chapters, scenes, styles, autosave, statistics | **Built** (0.5.0) |
| 3 | Import: EPUB (with DRM refusal), DOCX, ODT, Markdown, HTML, TXT; conversion preview and report | **Built** (0.6.0), with PDF experimental |
| 4 | Artwork: insert, non-destructive crop and scale, units, effective-PPI warnings, artwork library | **Built** (0.8.0) |
| 5 | Typesetting engine | **First version** (0.9.0): shaping, Knuth–Plass, hyphenation, pages, PDF |
| 6 | Preview: spreads, zoom, guides; ebook device simulation | **Built** (0.11.0) |
| 7 | Publishing: PDF/X, EPUB 3, front and back matter, validation, edition profiles | **Built** (0.12.0, editions 0.13.0): PDF/X-1a, EPUB 3, pre-flight, spine, editions |
| 8 | Worldbuilding and planning | **Built** (worldbuilding 0.14.0, planning 0.15.0) |
| 9 | Editorial: snapshots, comparisons, comments, goals, continuity checks | **Built** (0.16.0, comments 0.18.0): changes, snapshots, name checks, goals, comments |
| 10 | Release: accessibility, performance and recovery testing | |

## Milestone 1: what exists

- **Library format** (`docs/studio/FORMAT.md`): SQLite with schema versioning, WAL, foreign keys, every change in a transaction; a backup at each opening (rotating, last 10); a portable JSON export of the whole library.
- **Worlds**: name, description, accent colour, banner image, logo, notes; ordering.
- **Series**: in a world or on their own; name, description, cover, logo, status, notes; reading order and an independent chronological order; numbered and unnumbered instalments; kind (novel, novella, companion, short story, collection).
- **Books**: in a world, in one or more series, or outside any world; title, subtitle, author, pen name, synopsis, genre, language, ISBN, edition, publishing status, tags, cover. Word count is stored but stays 0 until the editor exists.
- **Operations**: create, rename, edit, reorder (drag or keyboard), move books between series and worlds, make a book standalone, move a series between worlds (with its books), delete to Trash and restore, empty Trash.
- **Views**: library sidebar; world page with series and standalone books; series page in reading or chronological order; bookshelf (gallery) and list views; sort by title, series order, author, status or last change; filter by text, status and tag.

Not in Milestone 1 (and not shown as working): manuscripts and the editor, imports, worldbuilding records, typesetting, preview, publishing. Their workspace tabs are visible but disabled, and they say which milestone brings them.

## Milestones 2 and 3: what exists (0.5.0)

- **Manuscript model** (`libs/studiocore/src/manuscript.cpp`): parts, chapters and scenes per book, nesting rules, moves, Trash and restore, word counts, saved versions. Schema 2 (`docs/studio/FORMAT.md`).
- **Document model** (`document.cpp`): the editor's JSON, a sanitiser that enforces the schema, word counting, plain text, and a builder for importers.
- **Editor** (`apps/studio/editor/src/editor.js`, bundled into `apps/studio/web/editor.js` with esbuild): ProseMirror in WebView2 (`web_pane.cpp`), one chapter or scene at a time; the app saves what it reports, and asks for a final save before switching or closing. Pictures are served from the library's `objects` folder through a WebView2 virtual host; the page can't navigate anywhere else.
- **Import** (`import.cpp`, `markup.cpp`, `text.cpp`, `pdf.cpp`): a two-step plan/apply design with a preview. EPUB: safe ZIP reading (miniz, size/count/ratio limits), DRM refusal (Adobe ADEPT, Apple FairPlay, Readium LCP, encrypted content; font obfuscation allowed), OPF metadata and cover, EPUB 3 nav or NCX, parts from a two-level contents, chapters split across files rejoined, CSS classes mapped to italic/bold/small caps/centring/no-indent, scene breaks from `<hr>`, ornaments and asterisms. Text/Markdown: chapter headings by pattern. PDF: PDFium loaded at run time; lines rebuilt from glyph positions, running headers and page numbers removed, headings from type size or the PDF's bookmarks, hyphenation rejoined; password-protected, copy-restricted and scanned PDFs are refused with a reason.
- Tests: `tests/studiocore_tests.cpp` (documents, manuscripts, upgrade from schema 1, EPUB and text import against `tests/fixtures/`), and `studio_import_dump` for looking at what an import finds.
- **Word and OpenDocument** (`docx.cpp`, 0.6.0): both are turned into simple semantic HTML (heading levels from styles or outline levels, style names as classes, run formatting resolved through character and paragraph styles, lists from numbering, quotes, tables as rows, links, pictures, footnotes gathered into a Notes section; tracked deletions, field codes and duplicate fallback drawings left out), then share the EPUB converter and chapter splitting. Documents without heading styles are split at paragraphs like "CHAPTER ONE" or "Prologue". Imports run in a helper process (`WritingStudio.exe --import-worker`), so a reader crash can't close the app.

## Interface (0.7.0)

- **No menu bar.** Every command has a place in the window: New book, Import and New world on the Library page; Move to Trash (and Move up/down for chapters, Import into this book for books) in the details panel's MORE row; + Chapter / + Scene / + Part in the outline; previous and next chapter buttons and formatting in the editor toolbar. The **Settings** page (top bar, or Ctrl+,) holds the library folder actions (open or create, show folder, export, back up), appearance (theme, bookshelf or list, details panel) and the full list of keyboard shortcuts. Alt on its own does nothing. Accelerators are still built in `buildMenu()`.
- **Details panel:** one layout for worlds, series, books, chapters and scenes, built from `panelHeading` (a ruled section with a small-caps label) and `panelChoice` (a labelled menu button for status and kind).
- **Saving indicator:** the editor sends `saved-state {dirty:true}` when typing starts and `change` after 800 ms; the app stores it and answers `saved {id, ok}`. The editor and the status bar show "Saving..." then "Saved" (or "Not saved"). Library fields show "Saving..." until their 700 ms save runs.
- **Navigation:** Ctrl+Up / Ctrl+Down (in the text: editor message `navigate`; elsewhere: accelerators) move by chapter, skipping parts with no text of their own. Up/Down walk the outline without moving focus to the text; Enter moves to the text. Double-clicking a book opens it in Writing.
- **New chapters, scenes and parts** are created as "New chapter" etc. with the title selected (`load` is sent with `focus:false` so the editor doesn't take the keyboard); Enter in the title goes to the text.
- **Your place:** `settings.json` keeps `lastBook`, `lastNode` and `lastInWriting`; `restorePlace()` reopens them on start (cleared when a different library is opened).
- **Editor:** an empty document shows the placeholder sent with `load` (by kind). Switching chapters jumps to the top without smooth scrolling, so it doesn't flicker.
- **No scroll bars:** none in the window (cjui draws none), the editor page (CSS) or the multi-line text fields (no `WS_VSCROLL`; a subclass scrolls them with the wheel).

## Milestone 4: artwork (0.8.0)

- **Core** (`libs/studiocore/src/artwork.cpp`, `include/studio/artwork.hpp`): `imageInfo` reads pixel size from PNG, JPEG, GIF, WebP and BMP headers without decoding; trim sizes (6 × 9 in default, 5.5 × 8.5, 5.25 × 8, 5 × 8, B-format, A5, Royal, 8.5 × 11) with an estimated text width (trim width less 1.25 in until typesetting sets real margins); `Placement` (crop fractions, width as a fraction of the text width, alignment) with `clampPlacement`; `printSize` (printed size and effective ppi), `printQuality` (300+ sharp, 150-300 soft, below 150 poor) and `sharpWidthFraction`; units (in, cm, mm, px).
- **Artwork library** (schema 3, `artworks` table): each stored picture listed once by content; add, rename, kind, notes, Trash and restore; `artworkUsage` finds the chapters whose text uses it. Imports and older libraries register their pictures automatically.
- **In the text**: the editor's image node carries the placement; a node view shows the crop, width and alignment without touching the file. Selecting a picture sends `picture {pos, attrs}`; the details panel then shows the PICTURE section (drag the frame or a corner to crop, width slider, left/centre/right, caption, screen-reader description, printed size and ppi for the book's trim, and a "make it sharp" width). The app answers with `setPicture` / `removePicture`. New pictures start at the widest size that prints at 300 ppi.
- **Artwork page** (Library sidebar): a grid with a print-quality dot for each picture; the panel shows name, kind, notes, pixel size, the largest sharp print size, the chapters using it, and "Insert in" the chapter open in Writing.
- **Scenes**: "+ Scene" adds a *** divider at the end of the open chapter (cursor on the new scene's first line) rather than a separate scene page; scene pages from imports still work.

## Milestone 5: typesetting, first version (0.9.0)

`libs/studiocore/include/studio/typeset.hpp`, `src/typeset*.cpp`:

- **Input**: `snapshot(lib, book)` copies what's needed (titles, chapters' document JSON, picture paths and sizes), so `typesetBook(Source, Design, Resources)` runs on a worker thread while editing carries on.
- **Fonts and shaping** (`typeset_fonts.cpp`): FreeType 2.13.3 (trimmed: TrueType, SFNT, psnames, smooth) and HarfBuzz 10.1.0 (one translation unit, no dependencies), both static. One process-wide font cache with a recursive lock. Families are folders of `-Regular/-Italic/-Bold/-BoldItalic.ttf`; bundled: Crimson Text and Gentium Book Plus (OFL). Small capitals use `smcp` when the font has it, otherwise scaled capitals.
- **Hyphenation** (`typeset_hyphen.cpp`): Liang's algorithm, written here, over hyph-utf8's en-GB (MIT) and en-US patterns, with their exception lists; at least 2 letters before and 3 after a break; names in capitals or small capitals aren't broken.
- **Paragraphs** (`typeset.cpp`): the document model becomes blocks with paragraph styles (body, first, centred, epigraph, attribution, verse, letter, note), headings, quotes, lists (hanging bullets and numbers), scene breaks and pictures. Text becomes boxes, glue and penalties; Knuth–Plass total-fit breaking (tolerance 2.5, then 12; hyphen penalty 50, consecutive-hyphen demerits 3000, fitness classes) and first-fit for ragged settings. Lines are reshaped as whole words so kerning and ligatures are right, then justified by spreading the spaces.
- **Pages**: a baseline grid; title page and blank verso; part pages (recto) with a blank back; chapters on a new page (optionally recto) sunk by `chapterSinkLines`; scene breaks; pictures with their crop and caption (scaled down if taller than the page); orphan, widow and heading-at-foot control; running heads (book title in small capitals on versos, chapter in italic on rectos) and folios.
- **Output** (`typeset_output.cpp`): one display list (glyph runs, rules, pictures) drawn two ways: `renderPage` (FreeType, sub-pixel positioned, for the preview) and `writePdf` (PDF 1.7: Type0/CIDFontType2 fonts with the whole TrueType file embedded, widths, ToUnicode maps for search and copy; JPEGs passed through, other pictures decoded with stb_image and Flate-compressed; TrimBox = MediaBox). Font subsetting came in 0.10.0; PDF/X-1a, bleed and CMYK in 0.12.0 (Milestone 7).
- **Design**: four presets (Classic, Open, Ragged right, Large print) plus typeface, size, line spacing, trim (the book's), justification, hyphenation, chapters on rectos, running heads and title page. Saved per book as `setting:typeset:<book id>` in the `meta` table (no schema change).
- **App** (`apps/studio/src/studio_typeset.cpp`): the Typesetting tab; design controls on the left; spreads in the middle (page 1 alone, then pairs), drawn from `renderPage` at the screen's pixel size and cached per spread; contents with page numbers, settings and notes on the right; Export PDF. Arrow keys, Page Up/Down, Home/End and the wheel turn pages.
- Tests: `testTypeset` in `tests/studiocore_tests.cpp` (hyphenation, justification, running heads, every glyph mapped to text, pixels, PDF structure, trim sizes, missing fonts), and `studio_typeset_dump` writes a sample book's pages and PDF for inspection. `studio_seed_demo <folder>` makes an invented demo library (a world, a series, three books, a bible, a planned and partly written manuscript, a snapshot and a revision) for screenshots.
- **0.10.0 additions**: a contents page (set twice: once with placeholder numbers to fix its length, then with the real page numbers once the pages are laid out); a copyright page on the title verso built only from the book's author, edition and ISBN (blank if none); lead-in small capitals for a chapter's first three words; margin controls; PDF fonts subset with HarfBuzz's subsetter (glyph ids kept, layout tables dropped, `ABCDEF+` names), which cut the sample PDF from 207 KB to 65 KB. HarfBuzz is now built from `harfbuzz-subset.cc` (the whole library plus subsetting).
- **PDF import fixes (0.10.0)**: in `buildFromLines`, a size-detected heading under a "Chapter ..." line joins it as its title, and size-only headings before the first "Chapter"/"Part" line are left as front matter (not for Markdown); PDF metadata placeholders ("unspecified", "untitled", ...) and Word's "Microsoft Word - " title prefix are dropped.

## Milestone 6: previews (0.11.0)

- **Print**: the Typesetting view shows spreads or single pages, at fit, actual size (a point at its real size on a 96-dpi screen) or 200%, scrolled with the wheel when larger than the window; guides draw the text block, the baseline grid and the spine edge. Pages are rendered at the screen's pixel size and cached for the visible pages only.
- **Chapter openings** (typesetting): `chapterStyle` "title", "number" (“CHAPTER ONE” letter-spaced above the title) or "numeral"; `splitChapterTitle` keeps numbers already in titles ("Chapter 3: The Storm") and leaves front and back matter unnumbered; drop caps (three lines, sized so the capital spans from the first line's cap height to the third baseline); `frontRoman` numbers front matter i, ii, iii and starts the story at 1 on a recto.
- **Ebook HTML** (`libs/studiocore/src/ebook.cpp`): `ebook::build(Source, pictureUrl)` turns each part and chapter into a `<section>` with `h1`, paragraph-style classes (`first` after headings and breaks), `em`/`strong`/`span.sc`/`u`/`s`/`sup`/`sub`/`code`, links (web and mail only), `hr.scene`, lists, quotes and `figure` (width as a percentage, crop as `data-crop`); everything escaped. `ebook::stylesheet()` is the reading stylesheet. Milestone 7's EPUB export reuses both.
- **Ebook preview** (`apps/studio/web/ebook.html`, `ebook.css`, `ebook.js`; `apps/studio/src/studio_preview.cpp`): a second WebView2 pane. The page draws the device (phone 390×820, 6-inch e-reader 640×900 with e-ink greys, tablet 860×1150) scaled to fit, flows one chapter at a time into CSS columns the size of the screen, and turns pages by click, arrow keys or wheel. Reader settings: page colour (white, sepia, night), text size, font (the book's typeface from its typesetting design, served from a `fonts.nrstudio.localhost` host, or a system serif or sans). Settings are remembered in `settings.json`.


## Milestone 7: publishing, first version (0.12.0)

`libs/studiocore/include/studio/publish.hpp`, `src/publish.cpp`; `apps/studio/src/studio_publish.cpp`.

- **PDF/X-1a:2001** (`typeset::writePdf` with `PdfOptions::printReady`): the same display list as the proof PDF, written as PDF 1.3; text and rules in DeviceGray `0 g` (pure black, black plate only) instead of the screen's warm near-black; JPEGs passed through only when greyscale, everything else decoded and written as DeviceGray or a plain CMYK conversion (`colourPictures`); no transparency (alpha is composited on white); an `/OutputIntents` entry with `/S /GTS_PDFX` and the registered condition `CGATS TR 001` (SWOP), so no ICC profile has to be embedded; Info with `/GTS_PDFXVersion`, `/GTS_PDFXConformance`, `/Trapped /False`, `/ModDate`; a trailer `/ID`. With `bleed`, pages are 0.125 in larger at the top, bottom and outside edge (right on rectos, left on versos), content shifted with a `cm`, and the `/TrimBox` marks the finished page inside the `/MediaBox`/`/BleedBox`. Checked with qpdf; no external PDF/X validator is run.
- **EPUB 3** (`publish::buildEpub` / `writeEpub`): a zip written here (`mimetype` first and stored, everything else raw-deflated with miniz's `tdefl`, CRCs with `mz_crc32`). `OEBPS/` holds `content.opf` (dc metadata, `urn:isbn:` from a valid ISBN or a name-based `urn:uuid:` from the book id, `dcterms:modified`, schema.org accessibility metadata), `nav.xhtml` (contents, with parts holding their chapters, and landmarks), `toc.ncx` (EPUB 2 readers), `style.css` (`ebook::stylesheet()` plus page styles), cover/title/copyright pages, one XHTML file per part or chapter from `ebook::buildCropped` (the preview's HTML, `epub:type` and `role` added, scene breaks as a `div role="separator"`), and `images/`. Pictures are cropped and scaled (2400 px longest side) ahead of time with stb_image and written with stb_image_write (JPEG q90 for opaque photos, PNG otherwise); uncropped JPEG, PNG and GIF files within the size go in unchanged; WebP and BMP are converted. Control characters are dropped from all text so every file is well-formed XML.
- **Pre-flight** (`publish::preflight(Source, Book*)`): Problem / Advice / Ok checks for title, author, ISBN (ISBN-10 and -13 check digits: `validIsbn`), language, description, empty chapters, cover size (1600 px tall), pictures without descriptions, effective print resolution of every placed picture (150 and 300 ppi), page count (24 minimum), spine text (about 100 pages), the typesetter's warnings, embedded fonts.
- **Spine** (`spineInches`): pages × 0.002252 in (white) or 0.0025 in (cream), with the page count rounded up to even; the tab adds trim, bleed and full cover size, in the user's units.
- **App**: the Publishing tab sets the book's pages again on opening (the Typesetting design, `prepareTypeset`) and re-checks when they finish; a step list on the left; checks, spine and cover, and three files (print-ready PDF with bleed and colour switches, EPUB, proof PDF) in the middle; notes on the right. Paper, bleed and colour were saved per book as `setting:publish:<book id>` (0.12.0); from 0.13.0 they belong to editions.
- Tests: `testPublish` (ISBNs, spine, EPUB structure read back with miniz, crops applied, identifiers stable, no control characters) and PDF/X checks in `testTypeset`; `studio_typeset_dump` also writes `print.pdf` (with bleed) and `book.epub` and prints the pre-flight list.

### Editions (0.13.0)

- **Library** (schema 4, `src/editions.cpp`): an `editions` table (kind: paperback, hardback, large-print, ebook; name; ISBN; for print editions an optional trim, a design preset, paper, bleed, colour). `ensureEditions(book)` gives a book with none a paperback (taking the book's ISBN and its 0.12.0 publishing settings) and an ebook. Editions are removed for good, not trashed, and go with their book (ON DELETE CASCADE); they're in the JSON export.
- **Copyright page**: `snapshot()` lists every edition's ISBN (`Source::isbns`), so the typeset copyright page and the EPUB's read "ISBN 978... (paperback)", one line per edition.
- **Publishing** (`publish::editionSource`, `editionDesign`): an edition is the book's snapshot with that edition's ISBN, kind and trim, set with the book's Typesetting design or the edition's own preset (a new large-print edition starts with the large-print design). Pre-flight takes the edition's kind: ebooks get no print checks, print editions no ebook cover checks, and two editions sharing an ISBN is a problem.
- **App**: editions are listed in the Publishing sidebar (+ Add an edition); the right-hand panel edits the chosen one (name, ISBN, kind, trim, design, remove). Print editions are set on their own worker thread (`WM_APP_EDITION`), separate from the Typesetting tab. Print editions get spine and cover measurements (hardbacks: the thickness of the pages, with the printer's case template for the rest), the print-ready PDF and a proof; the ebook edition gets the EPUB. Once a book has editions, its details panel lists their ISBNs instead of one ISBN field. The last edition used is kept as `setting:publish-edition:<book id>`.

## Milestone 8: worldbuilding (0.14.0)

- **Library** (schema 5, `src/entries.cpp`): `entries` (a world's, or an independent book's when `world_id` is empty: kind character / place / group / thing / lore / event, name, other names as a JSON array, summary, details as "Label: value" lines, notes, picture blob; in the Trash like books) and `entry_links` (from, to, label). Relationships are stored once and read from either side through `relations()` ("Lives in" / "Home of", "Parent of" / "Child of", ...); a link to an entry in the Trash isn't shown. Emptying the Trash of a world or book takes its entries with it (ON DELETE CASCADE).
- **Appears in** (`mentionsOf`): the plain text of every chapter and scene in the world's live books (or the one book) is searched for the entry's name and other names as whole words (a word character is a letter, a digit or any byte of a non-ASCII character, so "Maren's" matches and "Marenna" doesn't), with a count and the first appearance in context. It runs when an entry is opened or its names change.
- **App** (`apps/studio/src/studio_world.cpp`): the Worldbuilding tab (from a world, a series, a book or any book workspace: the book's world, or the independent book itself). The sidebar filters by kind and lists the world's books; the middle shows cards (picture or initials, kind, name, summary) or one entry (details as a table, relationships with links to the other entry, notes, where it appears; a mention opens that chapter in Writing); the right-hand panel edits it (name, kind, other names, summary, picture, details, notes, Move to Trash). A world's Library page summarises its entries and links to it. The Trash lists entries.

## Milestone 8: planning (0.15.0)

- **Library** (schema 6): chapters and scenes gain `pov_id` (a worldbuilding entry) and `target_words`, added to existing libraries with `ALTER TABLE` like the trim size before them. The book's own target is `setting:plan:<book id>` (`{"targetWords": n}`). `appearancesIn(book)` reads each chapter's and scene's text once and finds every entry of the book's world (or the independent book) in it, most mentioned first, using the same whole-word matching as `mentionsOf`.
- **App** (`apps/studio/src/studio_plan.cpp`): the Planning tab. The sidebar shows progress towards the book's target and filters by status (outline, draft, revised, final); the board shows parts as headings and every chapter and scene as a card (number, status with its colour on the card's edge, title, synopsis, viewpoint, the characters found in its text, words against its target, a chapter counting its scenes too). The panel edits the selected card (title, status, viewpoint from the world's characters, target, synopsis; the entries appearing in it link to Worldbuilding; open in Writing; move earlier or later) or, with nothing selected, the book's target. A new `FTarget` field takes numbers only.

## Milestone 9: review, first version (0.16.0)

- **Library** (schema 7, `src/review.cpp`): `snapshots` and `snapshot_nodes` keep a whole book's chapters, scenes and parts (title, kind, document JSON, words, position) until removed, apart from the autosaved `node_versions` (pruned to 40 per node). `writing_log` (day, book, words) gains the words a save adds (`saveNodeContent` only, so imports and restores don't count); `localDay` is the computer's local date. `restoreNodeText` restores any text, keeping the current one as a version first (`restoreNodeVersion` uses it).
- **Comparing** (`review::diffText`): Myers' algorithm on paragraphs, then on words (compared without their trailing spaces) inside each run of changed paragraphs paired up; the rest of a run is whole paragraphs added or removed. A work limit falls back to "all replaced" for pathological inputs. `stats` counts words added and removed.
- **Names** (`review::nameChecks`): words starting with a capital and never written in lower case in the book (possessive "'s" removed; all-capitals words and a short list of titles, days, months and the like skipped). One within 1 letter (2 for names of 8 letters or more) of a word in an entry's name or other names is a likely misspelling, wherever it appears; otherwise one used at least three times, at least once mid-sentence, and not in the bible, is reported as missing from it. Names marked as fine are kept as `setting:names-ok:<book id>`.
- **App** (`apps/studio/src/studio_review.cpp`): the Review tab. Changes: a chapter or scene and something to compare it with (its saved versions, and every snapshot holding it); the text is laid out word by word once per width (added words shaded, removed struck through in red) and drawn only where visible; Restore. Snapshots: take (named from the date, renamed in the panel), list, remove; the selected one against the book now, chapter by chapter, each opening Changes. Names: each finding with Show it, It's another name for…, Add to the bible, It's fine. Goals: today, 7 and 28 days, the streak, a 28-day chart (this book over all books) and the daily goal (`setting:goal:daily`); Writing's status bar shows today's words against it.

## Comments (0.18.0)

- **Library** (schema 8, `src/comments.cpp`): a `comments` row per comment (id, node, body, quote, created, modified, resolved). The comment's place is a `comment` mark in the node's document holding its id (8 to 32 hex digits; several may overlap); the sanitiser in `document.cpp` keeps only valid ones. `resolveComment` keeps the mark so a comment can be reopened; `removeComment(id, stripText)` deletes it and, when asked, takes the mark out of stored text. `commentAnchored` says whether the mark is still there. Typesetting, the ebook and EPUB ignore the mark (tested), so comments never reach what's published.
- **Editor** (`editor/src/editor.js`): the `comment` mark (`excludes: ""`, not inclusive). Comment (✎) on the toolbar or Ctrl+Alt+M marks the selection with a random 16-hex-digit id, saves straight away and sends `{type:"comment", id, node, quote}`. The cursor in an open comment sends `commentFocus`. Highlights are decorations (`cm-open`, `cm-active`), so resolved comments, sent by the app as `{type:"comments", resolved}`, keep their mark but aren't shown. `selectComment` selects a comment's words; `stripComment` removes its mark (the app uses this for the open chapter, because the editor holds that text).
- **App** (`apps/studio/src/studio_comments.cpp`): `Focus::Comment` shows one comment in the panel (the words it's on, what it says in the description field, made/changed, Resolve or Reopen, Delete, a note when its words were deleted). A chapter's or scene's details list its open comments (and resolved ones on request). Review has a Comments section: every comment in the book by chapter, Open or All, each opening its words in Writing. The demo library from `studio_seed_demo` has some.

## Writing tools and backups (0.20.0)

- **Writing view** (`editor/src/editor.js`, `web/editor.html`, `web/editor.css`): the "Aa" button opens a panel (`#viewmenu`) with font (Serif: Cambria/Georgia; Book: Palatino Linotype/Book Antiqua; Sans: Segoe UI; Typewriter: Courier New), size (1.0, 1.12, 1.26, 1.42 rem), page width (36, 44, 56 rem) and switches for focus mode, typewriter scrolling, spell check, style hints and name links. They're CSS variables (`--text-font`, `--text-size`, `--page-width`) and classes on `<html>`. The editor sends `{type:"view", settings}` when the writer changes one; the app keeps it as `writingView` in `settings.json` and sends it back with `{type:"view", settings, names}` when the editor is ready and before each `load`.
- **Focus mode** (Ctrl+Shift+F): a decoration plugin (`focusLook`) gives every top-level block but the one holding the cursor the class `dim` (faded); the toolbar fades until pointed at. The app's `focusMode()` drops the outline and details panel from the Writing layout (`pageRect_` spans the window).
- **Typewriter scrolling** (Ctrl+Shift+T): after each change of text or selection, the scroller moves so the caret sits at 42% of the window's height; the page gets 55vh of space below so the last line can get there.
- **Spell check**: the editor's `spellcheck` attribute (WebView2 uses Windows' spell checker and the language of the page, the book's language); now switchable.
- **Style hints** (`lookups` plugin, off by default): per text block, doubled words, filler words (very, really, just, actually, basically, suddenly, literally, quite, somewhat, totally, completely, simply), a be-verb followed by an -ed word ("maybe passive"), and sentences over 40 words (dotted). Inline decorations with a `title` saying why; a count in the toolbar. Worked out again only when the text or the view changes. Never edits the text. Better rules and writer-made rules are being researched (see the roadmap).
- **Names** (`lookups` plugin, on by default): the app sends every live entry of the book's world (or the independent book) with its other names; one Unicode-aware whole-word pattern, longest names first, marks them `.wl` with the entry id. Ctrl+click sends `{type:"entry", id}`; the app opens the entry in Worldbuilding.
- **Backups** (`Library::backup(err, keep, madePath)`, `changesMade()` = `sqlite3_total_changes64`): on opening (as before, newest 10), every 30 minutes if anything changed (`kBackupTimer`, newest 20) and on closing if anything changed. `settings.json`'s `backupFolder`: after each backup, `mirrorBackups()` copies backups that folder doesn't have yet into `<folder>\<library folder name> backups\` (as `.part`, then renamed, so a sync client never sees half a file), keeping the newest 20. A folder inside the library is refused; a missing drive is reported and the copy waits for the next backup. Settings has a BACKUPS section.
- Tested: the editor in Chromium with Playwright (hints of each kind, names linked, Ctrl+click reporting the entry, focus mode fading, the panel, the setting sent back); `testBackup` in `studiocore_tests` (the copy opens as a library with the book, the path is reported, changes are counted, only the newest are kept); the app under Wine (Settings, backups copied to the second folder). WebView2 isn't available under Wine, so the editor inside the app needs checking on a real PC.

## Style hints and writers' own rules (0.21.0)

Based on the research report "Better Style Hints and Custom Rules" (14 Nov 2026): fewer, higher-signal hints by default; context (dialogue vs narration) before more rules; judgement calls (filter words, passives, hedges) off by default and explained; a form-first rule model like Vale's checks (existence, substitution, occurrence, repetition, consistency) with a safe pattern engine.

- **Engine** (`editor/src/hints.js`, pure functions, tested with `npm test` in `apps/studio/editor`: `test/hints.test.mjs`, 18 tests): `analyse(blocks, opts)` returns `{hints: [{from, to, key, cat|rule, name, msg, why, text, context}], counts, slow}`.
  - *Dialogue*: `dialogueRanges` per paragraph; double quotes, and single quotes told from apostrophes by what's around them (‘ after a space opens; ’ closes only before a space or punctuation and not between letters); an unclosed quote runs to the end of the paragraph.
  - *Sentences*: `Intl.Segmenter`, joining after titles such as "Mr.".
  - *Categories* (`CATEGORIES`; `essential` ones show in Quiet): doubled words (not "had had"/"that that"), mixed spellings and dashes (en-GB/en-US pairs such as -ise/-ize, -our/-or, grey/gray, towards/toward; closed em vs spaced en/em dashes; the less-used form marked, the book's language breaking ties), redundancies (phrase list with suggestions), adverbs on dialogue tags (speech verb within two words of an -ly word that isn't on a not-an-adverb list, next to dialogue), fancy dialogue tags (said-bookisms next to dialogue), echoes (same distinctive word, simple stem, within 50 words of narration; stop words and every word of the bible's names skipped), repeated sentence starts (3+ in narration), clichés, filler words (two or more in a paragraph), long sentences (over 40 words of narration); off by default: started/began to, There was/were openings, filter words, possible passive (be/get + participle, irregular list, adjectival participles skipped), hedges. All word-choice kinds skip dialogue.
  - *Word lists* were written for NorthRay (no third-party lists copied; LanguageTool and commercial tools only informed the design).
- **Writers' rules**: kinds `flag`, `replace` (pairs), `limit` (max per chapter or per 1,000 words), `nearby` (within N words), `consistent` (first spelling kept if used), `pattern`; options `where` (all / narration / dialogue), `wholeWord`, `inflections`, `caseSensitive`, `message` (`%s` = the match), `explanation`, `enabled`. Word lists become one escaped alternation (no backtracking risk); patterns run with **re2js** (MIT, RE2's linear-time matching, no backreferences), at most 300 characters, and a rule taking over 150 ms on a chapter is paused for the session. `readRuleSet` checks imported files (kept fields only, broken rules listed and skipped).
- **Scope**: rules and ignored words belong to the book's world (`setting:style:world:<id>` in the library's `meta` table), or to the book when it's in no world (`setting:style:book:<id>`): `{version:1, rules, ignore}`. The app sends them with `{type:"view", ..., style:{scope, name, label, rules, ignore}}`; the editor sends `{type:"styleRules", rules, ignore}` to save. Export and import use `.nrstyle.json` files through the app's file dialogs (`styleExport`, `styleImport` → `styleImported`).
- **Interface** (`editor/src/style_ui.js`): the hint count in the toolbar opens the hints list (Off / Quiet / Full, each kind on or off with its count, stepping to the next one, the writer's rules with counts, Flesch reading ease clamped to 0–100 as a rough guide); hovering an underline shows a card (why, Ignore once, Ignore "…" in the world, Turn off this kind / Edit the rule); the rules editor covers the page (list with live counts, a form per kind, ignored words, Import, Export). Each kind of hint has its own underline style as well as colour. Hints are worked out 350 ms after typing stops and mapped through edits in between.
- **Settings** (`writingView`): `hints` is now "off" | "quiet" | "full" (old true/false read as full/off; default quiet), `hintCats` holds the writer's on/off per kind.

## No status bar (0.21.0)

The status bar is gone from every app. `AppWindow::drawToast(area)` shows `flash` messages as a rounded note that rises in near the bottom of the given area. Writing Studio: today's words at the foot of the outline while writing, "Saving..." / "Not saved" as a small note at the page's corner (only while it applies); the library path is in Settings. NorthRay Launcher: when updates were last checked is on the Updates page. NorthRay Files: counts and selection at the foot of the sidebar (a note at the list's corner when the sidebar is tucked away). NorthRay Browser: messages in a small layered window over the page (`updateNote`, since nothing can be drawn on the page's own window), and WebView2's own link bubble (`IsStatusBarEnabled`).

## Themed menus and name cards (0.21.1)

- **Menus**: `cjui::trackMenu(HMENU, POINT, owner)` turns a Windows menu built with `AppendMenuW` (text, `\t` shortcuts, checks, greyed items, separators, submenus) into `cjui::showMenu` items, drawn in the window's palette (`setMenuPalette`, called by `AppWindow::applyPalette`). Every `TrackPopupMenu` in the Studio now goes through it.
- **Name cards** (`editor/src/namecard.js`): `sendView` sends, for each bible entry, its name, kind, other names, summary (600 characters), the first six non-empty details lines and its picture's object hash. Hovering a linked name (400 ms) shows a card: picture from the objects host (initials if none or it fails), kind, name, "Also:" names, summary, details as a two-column list, and Open in Worldbuilding (`{type:"entry"}`). A style hint on the same words keeps its own card.

## Planning: corkboard, timeline and structure (0.22.0)

- **Views** (`pl_.view`, the sidebar's VIEW list): Corkboard (`drawPlanBoard`), Timeline and Structure (`studio_plot.cpp`).
- **Corkboard**: the board drawn as cork (a seeded grain) with index cards (red heading rule, faint blue lines, a pin in the status colour). Cards register `Drop::NodeRow` drops with `horizontal = true`; dragging a card (`pl:card:` hits arm a `DragState::Node`) uses the outline's drop logic read left to right: the outer thirds put it before or after, the middle third of a chapter takes a scene into it (`Library::canContain`).
- **Timeline**: `setting:timeline:<book>` holds `{"unit": "day"|"week"|"month"|"year", "nodes": {"<node>": {"day": n, "when": "words"}}}` (`storyTimes`, `setStoryTime`, `timelineUnit`). The details panel's WHEN IN THE STORY has two new fields, `FStoryDay` (a number; blank takes it off) and `FWhen`. The view has a lane per viewpoint character (then "No viewpoint"), cards stacked when they'd overlap, ticks every few units, a line joining cards in reading order (orange where it goes back in time) and, below, chips for cards not placed yet with Place (after the last). Dragging a card (`planMouseDown/Move/Up`) moves it in whole units; Shift with the wheel scrolls along.
- **Structure**: `setting:structure:<book>` holds `{"template": id, "beats": {"<beat>": "<node>"}}`. Six templates with beats at fractions of the book and guidance written for NorthRay. The view shows the book as a bar of chapters by words (or targets, or equal shares before there's text) with the beats marked, and a row per beat: its position, guidance, the chapter at that length, a chooser for the chapter that carries it, and whether the chosen one comes early or late. `outlineFromStructure` adds a chapter per beat (status Outline, the beat's guidance as synopsis) and matches them.
- **Names** (`nameParts`, `searchNames` in `entries.cpp`, and the same rule in the editor): a character's name and other names also match by their parts (contiguous runs of words starting and ending on a capitalised word that isn't a title or joining word, plus first and last). `countNames` takes longer names first and counts a place once. In the editor, a name shared by several entries links to all of them (`data-entry` holds every id) and its card shows each.
- **cjui fix**: a hit's action is copied before it runs, because an action that opens a menu or dialog lets the window repaint, which rebuilds the hits and freed the running action (it could choose the wrong item or crash).

## Spell checker, wiki links and image boards (0.23.0)

- **Spell checker** (`editor/src/spell.js`): nspell (MIT) with the SCOWL Hunspell dictionaries (`web/dict/en-GB.*` -ise, `en-US.*`), fetched from the editor host (`connect-src 'self'`) by the book's language. Known words: the dictionary, every word of the bible's names, and the scope's own dictionary (`style.words`, saved with the style rules as `words`); British -iz- forms are accepted when the -is- form is a word; possessive 's and CAPITALS, numbers and codes are skipped. Misspellings join the hint pass as `cat:"spell"` (red wavy line, not counted as style hints); the card offers up to five suggestions ranked by Damerau distance and commonness (keeping the word's capitalisation), Add to the dictionary for the world, and Ignore once. While the dictionary loads (or if it can't), the browser's own spell check is used.
- **Hint settings migration**: `writingView` gains `v: 2`; settings without it (0.20's `hints:false`, 0.21's default "quiet") become "full" unless "off" was chosen. The default is now "full" (the noisy kinds stay off by their own defaults).
- **Wiki links** (`findNames` in `entries.cpp`: spans of entries' names in any text, longest first, never overlapping, shared names giving every id; tested): `drawLinkedText` lays out text word by word and draws names as dotted links (dashed when shared; `openEntryChoice` offers a menu). Used for an entry's summary, details values and notes. LINKED FROM lists the entries whose text names this one.
- **Image boards** (`studio_boards.cpp`): `setting:boards:world:<id>` or `boards:book:<id>` = `{"boards": [{"id", "name", "items": [{"id", "blob", "x", "y", "w", "caption", "entry"}]}]}`. Pictures are added with `addArtwork` (so they're in Artwork) and laid out in rows; on the board they're dragged to move and by the corner handle to resize (`boardMouseDown/Move/Up`); `Focus::Board` edits the name, `Focus::BoardItem` the caption, the tied entry (a tag on the picture opens it) and "Use as the entry's picture". Removing a picture or deleting a board leaves the pictures in Artwork.

## Name parts, revised (0.23.1)

A character's name stands for them by its first name or last name alone, or by a run of words that includes the first or the last (titles and joining words aside): "Snarf Jill Grave" gives Snarf, Grave, Snarf Jill, Jill Grave and Snarf Grave, never Jill alone. Every name is also matched in capitals ("JACKSON"). Same rule in `nameParts`/`searchNames` (core: Appears in, planning casts, wiki links) and the editor's links; tested in both.

## Skipped middle names and far suggestions (0.23.2)

Name parts also include every in-order selection of the named words that keeps the first or the last ("Albus Brian Dumbledore", "Albus Dumbledore"); names over 8 words use their first 4 and last 4. Spelling: when nspell offers fewer than 3 suggestions, `farSuggestions` scans the dictionary's base words with the same first letter, adds the misspelling's own ending (s, es, ed, ing, ...) where that makes a real word, and keeps those within 2-4 edits (by length). Tested in `test/spell.test.mjs`.

## Fixes and the thesaurus (0.24.0)

- **Fixes** (`hints.js`): a hint can carry `fixes: [{label, from, to, text, orig}]` (document positions and the text they replace; `applyFix` does nothing if that text has changed). `removal()` takes a word out with a space beside it (and a comma after it), capitalising the next word at a sentence start; `matchCase()` keeps capitals. Doubled words, fillers, hedges and tag adverbs: remove; fancy tags: "asked" (after a question) or "said"; redundancies and the writer's replace/consistent rules: their replacement; spellings and dashes: the chapter's main form; clichés: `CLICHE_PLAIN` (plainer starting points, the possessive carried over); began/started to: `beganFix` (past with an irregular list, third person, or the base form). Echoes carry `earlier` (the earlier use's range; "Show the earlier one" selects it).
- **Thesaurus** (`spell.js`): `web/dict/thesaurus.json` (about 2 MB, fetched on first use) is built by `tools/build-thesaurus.mjs` from WordNet 3.1: for every word or phrase of up to four dictionary words, its three most used senses per part of speech, ordered by tag counts, with similar adjectives and, for nouns and verbs with few synonyms, their most used narrower terms; `"word": "n:a|b;v:c|d"`. `synonyms(text)` takes endings off (-s, -ed, -ing, doubled consonants, -ly) and puts them back on words of the right kind (verb phrases on their first word: "kicked the bucket"), checked against the spell checker, in the original capitalisation.
- **Other words** (≈ on the toolbar, Ctrl+Shift+O): the selection (punctuation trimmed, up to six words) or the word at the cursor; the card stays until a click elsewhere.

## Twinkling stars (cjui, 0.24.0)

`northray::nightSky` dims and brightens each star on its own slow sine (3-10 s, between 60% and 115% of its brightness), seeded by its index so the sky keeps its layout. It reads `cjui::ambientTime()` (seconds, or -1 when Windows' client-area animations are off) and calls `wantAmbientFrame()`; `AppWindow::paint` then sets an 83 ms timer (about 12 frames a second) while the window is visible and not minimised. Checked under Wine: between two frames only star pixels change.

## Hints with fixes, worldbuilding facets, front matter, symbols (0.25.0)

- **Every hint suggests something** (`hints.js`): long sentences `splitFixes` (break at ", and" / ", but" / ";" / ", which" near the middle, both halves 40+ characters); "There was" `thereFix` ("There was a dog barking" → "A dog was barking"); passives `activeFix` (whole sentence "X was Ved by Y." → "Y V-ed X.", irregular participles listed); repeated starts `joinFix` (two short sentences joined with "and"); tag adverbs offer verbs (`STRONGER`: quietly → whispered); filter words get advice with an example (`filterAdvice`). Fancy tags are judged over the chapter: action tags (`ACTION_TAGS`: smiled, grinned, sighed...) always; others when there are 5+ and more than plain tags, or the same one's third use.
- **Spelling**: far suggestions always run; a candidate with the same letters scores 1.5 closer (Capitan → Captain); `SPLIT` words (alot → a lot).
- **Creatures** (`creature` entry kind). **Facets** (`studio_world.cpp`: gender, race, realm for characters; type and realm for places; type and realm for creatures) live as "Label: value" lines in the details (`facetOf`/`withFacet`, several labels read: Gender/Sex, Race/Species, Realm/Plane, Type); open lists (race, realm) offer what the world already uses first. The sidebar lists values in use under the selected kind; `wb_.facet` = "key=value" ("key=-" not set). **Kind colours** (`kindColor`, CSS `.k-<kind>` with `--k`): card band, initials, kind label, sidebar dot; editor name links and name cards.
- **Relationships per kind**: `relations()` lists both directions of every pair; `relationsFor(kind)` gives each kind's choices with the kinds they usually point at (offered first in the entry menu).
- **Review**: `review::replaceName` (whole words in every chapter's document JSON; old text kept with `restoreNodeText`); "Change to <like>" and "Change to…" (bible names, closest first); "Add to the bible…" asks the kind. Name checks fold ’ into ' and skip word forms (same first letters, only the last one or two differ).
- **Show it**: `showInWriting(book, node, words)` → `{type:"find", words}`; the editor's `foundLook` highlights every use, selects the first and scrolls it to 40% of the window; the highlight goes at the next edit.
- **Front and back matter**: `nodes.matter` (0, 1, 2; chapters only; column added on open). Typesetting never numbers them; front matter before the story keeps roman folios.
- **Symbol fallback** (`typeset_fonts.cpp`): `Fonts::useFallbacks(fonts/symbols)` opens every .ttf there in name order (Noto Sans Symbols 2, Noto Sans Symbols, Noto Emoji; OFL). `shape()` splits text into runs by coverage (spaces, ZWJ and variation selectors stay with their neighbours), shapes each run in its face, and records `Shaped::faces`; `Setter::emit` starts a new glyph run whenever the face changes, so the PDF embeds (and subsets) the symbol font too.
- **Panels**: `settings.showSide` (F3, or the button beside Settings) and `showPanel` (F4); the editor sends `togglePanel` for F3/F4.

## Comic scripts, bible by book, races and realms (0.26.0)

- **Format**: `setting:format:<book>` = "comic" (details panel). Choosing it gives a book with no design the `comic-script` preset.
- **Editor**: paragraph styles page, panel, dialogue, caption, sfx (also kept by `document.cpp`'s sanitiser); `comicLook` decorates each with `data-label` (PAGE ONE (right · two panels), Panel n, balloon numbers; pages continue from `comicPageStart`, the page paragraphs in earlier chapters) and the speaker before the colon in bold; `comicEnter` (page → panel → dialogue; Enter on an empty line goes back to a panel); input rules for "PAGE ", "PANEL ", "CAPTION: ", "SFX: " and "NAME: "; Alt+1 to Alt+5.
- **Typesetting**: `Design::comicScript` (preset "Comic script": Courier Prime, OFL, 12/14.4 on 8.5 × 11 in, 1 in margins, ragged, no hyphenation). `comicBlocks` numbers pages (spelled, left/right, panel count), panels and balloons (SFX unnumbered), and a page block has `breakBefore`, which starts a new page.
- **Bible by book**: `booksInReadingOrder` (each series in reading order, then books in no series); each entry's first book from `appearancesIn`, cached until `changesMade()` moves. Places nest under the place they're "Located in"/"Part of" (or that "Contains"/"Includes" them), depth-first, in their outermost place's book. In Characters, each book's entries are split by gender (listed order, others, Not set) with a sign and colour.
- **Races and Realms** are entry kinds; the race and realm facets list the bible's own first, and choosing a listed one it lacks creates the entry.
- **Link buttons** (cjui `linkText`): a framed button 7 DIPs around the label's text, so callers that measure the label still place it.

## The NorthRay look (0.27.0)

The Studio uses `cjui::northray::palette` (cool neutrals, aurora-green ribbon) instead of its own warm paper and ink blue; the top bar is the night sky with the aurora band (`northray::nightSky`, `auroraBand`, caption buttons on night), with the app mark (`web/studio-mark.png`, from `resources/writing-studio.svg`) and "NorthRay / WRITING STUDIO" like the Launcher. The editor's CSS variables follow the same palette. The icon (`writing-studio.svg/.ico`, `shared/metadata/icons/writing-studio.png`) shares Browser's and Files' sky, aurora and north star, with an open book and a ribbon on the horizon; the installer art matches Files'.

## 0.177.0: bible quotes, release 2 (8 Dec 2026)

- `bible_markdown.cpp`: an entry's `### Quotes` part: `Mode: <mode>` then `- Book / Chapter | trim: S, E | words`. `readPage` reads it into `Exact::quotes` (split on the first two ` | `, so the words may contain bars); `importExact` sets the entry's whole set from the page (when the page has the part), finding each chapter by book title and chapter title in `booksInOrder`, keeping the id of the same chapter and words, and listing a quote whose chapter isn't found in `Import::unread`. Tested in `testQuotesMarkdown177`.
- `StudioApp::quoteFromScene(node)` (studio_plan.cpp): sentences of `bible::quotableText` (up to 100) in a picker, then characters and creatures (the scene's cast first), then `quotes::add`. Reached from the scene card's link and its tools. Compile-checked only.

## 0.176.0: month pickers (8 Dec 2026)

- `monthMenu` in `studio_calendar.cpp` opens `openPicker` (month name, number as the detail) instead of a tools menu; all sixteen call sites share it. Compile-checked only.

## 0.175.0: remembered panels (8 Dec 2026)

- `wm_.layersOpen` and `wb_.kindsOpen` are loaded once per library from the settings `ui:maps-layers` ("closed" when shut) and `ui:name-kinds` ("open"), and written when toggled. Planning's and the bible's per-selection panels are not remembered: they follow what is selected. Compile-checked only.

## 0.174.0: more pickers (8 Dec 2026)

- Converted from `popupAt`/`popupAtCursor` to `openPicker` (each item's `act` does the change, so nothing waits for a return value): `newEntry` (kind, which re-calls itself with the kind), `entryKindMenu`, `entrySpoilerChoice`, `entryNoteBookChoice`, the quote mode link, `chooseViewpoint`, the place chooser, the status in three places (`studio_plan.cpp` card and panel, `studio_planpage.cpp` chip), `chooseBreakViewpoint`, the cover's typeface, and on Maps the layer opacity, appears-on-zoom and realm choices. Left as menus: the quote trim and map pin right-click menus, the import choices in `studio_pages.cpp`, the language-import choice. Compile-checked only; not run on Windows.

## 0.173.0: the Maps page as a globe viewer (7 Dec 2026)

- `drawWorldMaps(r)` draws the board over the whole page (`studio_pages.cpp` skips the world strip and tools card when `wm_.open`); `wm_.full` ends the zoom area and gives it the whole window (no rail, top bar). The controls are lambdas (`drawTop`, `drawStrip`, `drawViews`, `drawSelection`) called after the board and layers panel so their hits win; each card registers an empty `wm:cardbg*` hit so clicks on it don't turn the globe. Icons are drawn in code (`gfx_.path`, lines, circles).
- Camera (`studio_maps.cpp`): `wmStepCamera(sphere)` runs once a frame. A flight (`wmFly`, `wmFlyPlane`) uses `smootherStep` over a duration from distance and zoom change, with a zoom dip (`flyHop`) on long trips; otherwise `tZoom` and `tLon/tLat` are followed exponentially (`wmZoomBy`, wheel drift, arrow keys), a drag's velocity (`vLon/vLat`, smoothed in `wmMouseMove`) coasts after release and decays, and `spin` adds 7 degrees a second. Anything that sets `wm_.zoom` directly is taken as a jump (`zoomSeen`). A moving camera sets `lastMove` so the globe is drawn lighter, and clears `renderKey`.
- Keys: F full screen, Esc leaves it, + and - zoom, R and N home, Space stops, arrows turn a globe with nothing selected. Double-click on a globe flies in 1.9 times.
- `pageTabs` is one row: mode 0 as before, mode 1 smaller text and padding, mode 2 icons (current tab named, tooltip for the rest), then a proportional squeeze. Returns a fixed 40 high.
- Not done: tilt (the renderer is orthographic), fading controls, a rotate control. Not run on Windows.

## 0.172.0: settings that show their choices (7 Dec 2026)

- cjui: `AppWindow::choiceList` (one option per row, round mark, one Tab stop via `rover`). Studio: `panelChips` (label then chips) beside `panelChoice`.
- Share (`studio_share.cpp`): who it's for, book versions, chosen quotes as `choiceList`; quotes a book and the design (up to twelve presets) as `chips`; design typeface and the headings/text typefaces through `openPicker`. `popupAt` removed. Publish (`studio_publish.cpp`): kind as chips; trim, design, add edition through the picker. Review: chapter and compared-with through the picker.
- Compile-checked only; the look and keyboard behaviour need a Windows check.

## 0.171.0: the searchable picker (7 Dec 2026)

- `studio_picker.cpp`: `openPicker(title, items, addLabel, onAdd)`, `closePicker`, `pickerKey`, `pickerMatches`, `drawPicker`. State in `picker_`; one new native field `FPicker` (borderless like the others, placed raw with `placeField(f, r, true)` so the zoom mapping doesn't move it). `drawFrame` now wraps `drawFrameBody` and draws the picker last so its hits (backdrop, card, rows) win; while open `hideUnplacedFields` hides every other field so none shows through the card. Matching: every typed word anywhere in label or detail, case-insensitive; ten rows, then a count.
- Converted: the typeface list (`studio_typeset.cpp`) and `addRelationship` (`studio_world.cpp`, two pickers in turn, a new kind of relationship as the add row). Left as menus: month lists, the group-members toggle loop, and the many short action menus (later releases).
- Verified: compiles for Windows only; no test can run the UI (Wine crashes). Needs a Windows check: typing in the box, Up/Down/Enter/Esc, clicking outside, zoom other than 100%.

## 0.170.0: book bookmarks and the first shared controls (7 Dec 2026)

Request and 20 answers: `claude/studio-dropdowns-bookmarks-answers-2026-12-07.md`. The director merged the bookmarks with the shared controls into one release; the rest of the dropdown pass follows.

- **Core** (`library.hpp/.cpp`): `BookType::colour` ("#RRGGBB"); fixed colours for the seven built-in types; own types persist `colour` in the "book-types" setting and `setCustomBookTypes` picks an unused palette colour when none is given (`bookTypeColourPalette()`, twelve colours apart from the built-ins); `Library::bookTypeColour(id)` and `suggestedTypeColour()`; `bookSizeFactor(role, type)`: Main 1.0, between/during 0.75, times 0.92 / 0.85 / 0.78 / 0.70 by the type's upper word limit (serial 0.85, no type 1.0).
- **cjui**: `AppWindow::chips(id, x, y, w, options, selected, onSelect, dots, canClear)` returns its height; `rover(ids)` and `rovers_` give a row one Tab stop (the chosen option, or the one with focus) and Left/Right between its options; `segmented` registers the same rover and now fills the current choice in `pal_.ribbon` with `pal_.paper` text, so every NorthRay app using it changes look.
- **Studio**: `drawCover` now draws `drawCoverArt` then the bookmark (solid with a hairline shadow, or faint with dotted edges for a length-fitted suggestion that a click accepts; tooltip with the type name; hits only on covers 40 px wide or more). `bookCard` draws the cover at `bookSizeFactor` size, bottom edge fixed, centred in its slot. `bookCollection` is now the key-and-filter wrapper (chips of types in use, `typeFilter_`, reordering disabled while filtered) around `bookShelf` (the old body). Settings > Your own book types shows each type's bookmark and a colour row of palette swatches.
- **Shared bible website**: `BookPlan::typeColour`; the Plans page puts an inline SVG bookmark before each book's type. The printed bible's plan pages name the type only (the document builder has no shapes).
- **Tests**: `testBookmarks170` (colours, suggestion, persistence, size factors) and a Plans-page check; 3,768 core checks.
- **Not verified**: the Windows UI is compile-checked only (Wine crashes); the look of the bookmark, key chips, colour row, and arrow-key movement between chips need a Windows PC.

## 0.169.0: maps, fourth part (7 Dec 2026)

**Labels** are `worldmaps::Label` (id, text, spot x/y in map units, dx/dy in screen pixels, view, entry, visible), kept in the map's JSON (`labels`). The spot is on the picture, so it follows the map on zoom; the text offset is in pixels, so it is the same size at any zoom. `globe::labelLonLat` carries a spot to a longitude and latitude through the top picture's patch, `globe::spotAtLonLat` the other way, and `globe::project` is the inverse of `sample` (on the near side only).

**Sharp pictures.** `Gfx::loadImage(path, cap)` keeps a second copy of a picture at up to 8192 px; `Gfx::drawImageSharp(path, dst, visible, opacity)` uses it when the picture is shown larger than the ordinary 1600 px copy and draws only the part inside `visible`. The globe's render size follows the screen (`side * dpiScale`, up to 2000, 640 while it is being turned) and its texture is 8192 wide when covering part of the world, zoomed in or on a big screen.

**The Maps page** (`apps/studio/src/studio_maps.cpp`) was rebuilt: rows of pills, a contextual row for the selection, an On this map panel, a navigation cluster. Selection is `wm_.sel` (with `wm_.piece` the last picked) and `wm_.label`; tools are `wm_.tool` (0 select, 1 hand, 2 label). Mouse drags: 1 pan, 2 move, 3 turn the globe, 4 arrange on the globe, 5 resize (handle 1..8 round the group box, corners keep the shape unless Shift, the opposite side stays put, attached layers scale with their picture), 6 box select, 7 move label text, 8 move label spot. `wmKey` handles Delete, Esc, arrows, Ctrl+A, V/H/L; `WM_SETCURSOR` asks `wmCursorName`. Closing: a second `WM_CLOSE` while waiting now finishes immediately.

**Carrying.** `paste::mapsText` / `paste::importMaps` (`bible_markdown.cpp`) write and read the `# Maps` part (`exportPages` skips it); the world ZIP already carried the maps' pictures. `studio/map_site.hpp` (`mapsite::buildPage`, `mapsite::figures`) builds the website's `maps.html` (plane: stacked `<img>` by per cent, view tabs, layer tick boxes, labels as HTML; globe: a 2048 texture, six 800 px shots with labels projected over them, and an in-page canvas globe that falls back to the shots when the browser will not let a page read its own pictures) and the printed bible's pictures (`globe::flatten`, `globe::drawMarker`, `globe::encodePng`). A label linked to an entry the view does not show is left out.

**Tested:** core tests 3,739 (labels, projection round trips, flatten, markers, PNG round trip, Markdown round trip, the site's maps page and shots including real pixels, the printed figures). **Not run anywhere:** the Windows Maps page (selection, handles, cursors, panels), the in-page globe's JavaScript, and the new close behaviour; they are compile-checked only.

## 0.27.1

- The hint card's fix buttons call `styleApi.replaceWord` (the object passed to `initStyleUi` is now named, so its own methods can reach each other; before, `api` was undefined and every fix silently failed). Checked in Chromium by clicking every kind of fix.
- `attachedTo(block, from, to)`: a verb is a dialogue tag only when it's within three words after a closing quote whose line ends in , ? or ! or right before an opening quote with a comma between. Fancy tags and tag adverbs use it; fancy tags are then marked for action tags, a third use of the same one, or 6+ at over twice the plain tags.
- Creatures nest by "Kind of" / "Has kind" (`parentPlace` covers places and creatures; `isUnder`); the creature panel has "A kind of"; the sidebar lists top-level kinds with everything under them (`wb_.facet` = "under=<id>").

## 0.27.2

- Action tags (`ACTION_TAGS`) are marked only when `commaJoined` (the speech ends with a comma before the tag, or the tag comes first): after ? ! or . they read as beats.
- Members (`addMembers`): groups and races list "Member of" / "Has member" links as cards; the menu ticks characters and creatures in and out and stays open for the next. Those links aren't repeated under Relationships.
- Characters: `wb_.groupBy` (gender, race, none); creatures split by their top-level "Kind of" ancestor ("Other creatures" for those in no family).

## 0.28.0

- Review copies (`libs/studiocore/src/reviewcopy.cpp`, `review.hpp`): `makeReviewCopy` fills `web/review-copy.html` ({{LANG}}, {{TITLE}}, {{AUTHOR}}, {{DATA}} inside a JSON script tag, with `</` escaped). Each chapter is sent with its node id and its HTML from `ebook::documentHtml`, and pictures up to 3 MB are embedded as data URIs. The reader's page keeps its comments in localStorage (`nr-review-<copy>`). "Send my comments" downloads a `.nrcomments` file (`format: "nrcomments"`), which holds each comment's node, quote, prefix, suffix and text.
- `importReviewComments` checks that the file belongs to this book. `markQuote` finds each quote in the chapter's ProseMirror JSON, ignoring differences in whitespace and preferring the copy whose surrounding text best matches the prefix and suffix. It splits the text nodes and adds a `comment` mark. The comment reads "Reader: text". A comment on a whole chapter, or on words that have since changed, has no mark and is listed with the chapter. Review › Comments has "Make a review copy…" and "Import a reader's comments…" (`studio_comments.cpp`).
- `cjui::messageBox` (`libs/cjui/src/dialog.cpp`): a themed modal with the aurora band, an icon, primary and secondary buttons and keyboard support, using `menuPalette()`. It falls back to `MessageBoxW` if Direct2D isn't available. Every app uses it in place of `MessageBoxW`.
- Top bars: inactive tabs are drawn in `kNightInk` at 0.8 alpha. The Browser side-tabs title uses BodyStrong at full ink.
- Apostrophes: `searchNames`, the spelling extra words (`setExtraWords` normalises ’ ‘ to ') and the editor's name words accept both ' and ’.
- Editor: `deleteWord(±1)` is bound to Mod-Backspace and Mod-Delete; width `fit` is `calc(100% - 48px)`; `hyphens: manual` with `overflow-wrap: break-word`. Enter is `chainCommands(comicEnter, splitListItem)`. A duplicate "Enter" key had dropped the list command.

## 0.29.0: EPUB styling and covers

- **Ebook style** (`ebook::Style`, `ebook::styleFrom(Design)`): chapter openings ("number": `h1.numbered` holding `span.chapnum` "Chapter One" and `span.chaptitle`; "numeral": `span.numeral`), numbered like the typesetter: `typeset::chapterTitleParts` and `spelledNumber` are now public. Prologues, other special titles and front and back matter are not numbered. `markOpening` wraps a chapter's first paragraph: `span.dropcap` (the first letter, with any opening quotation marks) and `span.leadin` (the first three words). `stylesheet(style)` adds the indent or spaced paragraphs, alignment, hyphenation, the scene break as a CSS string (spaces widened to em spaces) and, when a typeface is embedded, `body { font-family }`. The preview and the EPUB build from the same style.
- **EPUB** (`EpubOptions::style`, `fontsFolder`, `fontId`): the book's family goes in `OEBPS/fonts/` with `@font-face` rules ("NR Book") and its `OFL.txt` (a `text/plain` foreign resource). `fontMayBeEmbedded` reads OS/2 `fsType` and refuses restricted or bitmap-only fonts, with a note. The copyright page says "Set in …". The cover page is an SVG of the picture's own size (`viewBox`, `preserveAspectRatio="xMidYMid meet"`, `properties="svg"`), so it fills any screen. Scene breaks use the design's symbol.
- **Covers** (`studio/cover.hpp`, `src/cover.cpp`): `cover::render(Spec, fontsFolder, w, h)` draws a cover at 1600 × 2560. Text is shaped with HarfBuzz and rasterised with FreeType through the typesetter's `Fonts` (1 pt = 1 px). Pictures are scaled to fill and focused by `focusY`. The output is written as PNG with miniz. There are four layouts (classic, picture, band, minimal) and seven palettes. `fit` finds the largest size and fewest balanced lines for the title. `toJson` and `fromJson` keep the design in `setting:cover-design:<book>`, with the picture as a blob id.
- **App** (`studio_cover.cpp`): the cover designer replaces the Publishing page while open, with the words in the right-hand panel (`Focus::Cover`, reusing FName, FSubtitle, FAuthor and FDescription). The preview is rendered at 500 × 800 to a numbered file in the state folder. "Use as the book's cover" renders the full size, stores it as a blob and sets `coverBlob`. Ebook editions have a "Cover and look" step: the cover, Design / Use a picture, and two choices stored in `setting:ebook-look:<edition>` (`font`: book or reader; `spaced`). `ebookStyleFor` combines these with the book's Typesetting design.

## 0.31.0: tidying the world bible, creatures by level

- `Library::findEntryNamed` compares names by `nameKey`: lower case, curly apostrophes made straight, spaces squeezed.
- `mergeEntries(keep, other)` moves `other`'s name and other names, its summary, details and notes, and its picture (if `keep` has none) into `keep`. Facet lines are kept once per label. Its links are re-pointed, with no self-links and no duplicates, and so are nodes' `pov_id`. It all happens in one transaction; `other` goes to the Trash.
- `tidyBible(world)` moves entries kept with the world's books into the world, then merges copies until none are left: the same `nameKey` and kind, or a character and a creature of one name (kept as the character, which keeps the creature's "Kind of"). It runs after `moveBookToWorld` and `addBookToSeries`, and the app runs it for every world when a library opens.
- `kindSuggestions` comes from a facet line in another entry ("Race: X"), a "Kind of" link pointing at a character, and the endings of people's names (-ians, -ites, -folk...). Choices are dismissed per world in `setting:kind-ok:<world>`.
- Review's "Add to the bible" refuses a name that is already in the bible.
- Creatures (`drawCreatureTree`): with `wb_.facet` empty, the species are shown as cards; with "under=<id>", the kinds under that entry, then the characters linked to it with "Kind of" ("named"). A path leads back up. Cards are `wb:tree:<id>` drag sources (`DragState::Entry`) and `Drop::KindOf` targets; there's a "species of its own" zone while dragging. `setKindOf` refuses to create a loop. A character's page has "A creature?" for choosing its kind.
- The gender and sex signs are drawn in the Title font on character cards and group headings.

## 0.32.0: entry pages, notes per book, galleries

- One column, `entries.page` (TEXT, JSON, default `'{}'`), added through the "adds" list, so `kSchemaVersion` stays 8 and older builds still open the library (they keep the column). It holds `sections` (`[[title, text], ...]`), `gallery` (`[{blob, caption}]`) and `bookNotes` (`{bookId: text}`), and it is written by `detail::entryPageText` and read by `detail::readEntryPage`. The export JSON includes it as `page`.
- `Entry::section`, `setSection`, `bookNote` and `setBookNote` (an empty note is removed).
- Templates: `defaultEntryTemplate(kind)` is built in. A world's own template is the setting `entry-template:<world>:<kind>`, one section per line; empty means the built-in one, and a single space means none. `entryTemplate`, `setEntryTemplate` (writing the built-in one clears the setting) and `entrySections(e)` (template order, then any extra written sections).
- `mergeEntries` joins sections and book notes with `joinText`, and adds gallery pictures it doesn't already have.
- The app's entry page shows written sections, a "Still to write" row of chips (each picks `wb_.section`), notes per book in reading order, the gallery (`wb_.picture` selects; the panel has its caption, "Use as the main picture" and "Remove"), and the image boards whose JSON has `"entry": <id>`. Those boards are left out of the sidebar, their back link goes to the entry, and the board panel's "Kept in" moves a board between the sidebar and an entry.
- Panel fields `FSection`, `FBookNote`, `FTemplate` and `isMultiField()`. `focusFieldSoon_` scrolls the panel to a field and focuses it once it's placed.

## 0.32.1: only the author's races

- The "race" facet has no built-in options. `facetChoices` offers the bible's Race entries and race values already written on characters. The panel's Race list ends with "New race…", which creates a Race entry called "New race", opens it, and focuses the Name field with its text selected (`focusFieldSoon_ = FName`).
- The studiocore family tree (`familyOf`, `familyLayout`, `families`, in `family.cpp`) is in, with tests; the app doesn't draw it yet.

## 0.33.0: family trees

- `Library::familyOf(id)` reads "Parent of" and "Child of" (either direction), "Partner of" and "Married to", and "Sibling of". Siblings also include anyone sharing a parent; `familyOf(id, false)` leaves that out, so a parent loop can't recurse.
- `familyLayout(root, limit)`:
  - A breadth-first walk gives each person a generation (partners and siblings 0, parents -1, children +1), up to `limit` people (`cut` says some were left out).
  - Units are a person plus their partners in the same generation.
  - Generations are placed from the eldest down: each unit sorted by the mean x of its members' parents, then pushed right to avoid overlap (0.25 gaps between units).
  - Two passes, from the youngest generation up, move parent units towards the middle of their children, within their neighbours.
  - x is in card widths. `families(world)` returns the connected families of two or more people, named after the most common surname (the last word) and rooted at the eldest; largest first.
- App:
  - The Family section on a character's page (`drawFamilySection`). `addFamilyMember` offers a new character (created, linked, opened with `focusFieldSoon_ = FName`) or an existing one.
  - `wb_.familyRoot` shows `drawFamilyTree`: cards of 176 × 66 scaled to fit, down to 0.66, and wider than that `wb_.treeX` is moved with Shift and the wheel.
  - Partners have one line between them, or two for "Married to". Children are grouped by parent set: a line down from a couple's midpoint (or below a single parent), a bar across, and a line down to each child.
  - A "Family trees" chip row sits on the Characters list.

## 0.34.0: the world bible's last round (names as you write, maps, checks, glossary, magic, spoilers, sharing)

- **Names as you write.**
  - `WebPane::setContextItems` adds NorthRay's items to the editor's WebView2 right-click menu (`ICoreWebView2_11::add_ContextMenuRequested`). The Studio now builds against `libs/third_party/webview2-sdk` (`WebView2MinGW.h` supplies the interface ids).
  - On a right-button mousedown the editor posts `contextWord`: the selection, or the word under the pointer widened to neighbouring capitalised words. Choosing the menu item sets a timer, and `addNameToBible` then asks for the kind.
  - Writing's panel lists `review::nameChecks` Unknown names found in the open chapter (worked out again at most every 4 s), with "Add" and "Not a name" (`names-ok:<book>`, shared with Review).
- **Maps.** `Entry::mapBlob` and `pins` (`{entry, x, y}` from 0 to 1) are kept in the page JSON as `map`. `drawMapSection`: while `wb_.pinning` is set, a click on the map puts the pin at the pointer (`mouseX/mouseY`). `pinMenu` opens, moves or removes a pin. A Maps row of cards sits on the Places and Realms lists.
- **Checks.** `review::continuityChecks(lib, world, book)` (`continuity.cpp`):
  - Detail lines with the same label and different values.
  - Sentences naming exactly one character, compared against that character's Eyes, Hair and Age: colour words near "eyes" or "hair" (grey and gray, gold and golden counted as the same), and "N years old", "N-year-old" or "aged N".
  - Unused entries: no appearance in any book's `appearancesIn`.
  - The Checks page also lists Variant names from `nameChecks` for every book. Dismissals are kept in `checks-ok:<scope>` as `spell|`, `fact|<key>` and `unused|<id>`.
- **Glossary.** `Entry::pronunciation` (page JSON `say`; panel field FAlt, "How it's said") is shown under the name. The Glossary page sorts names and other names, leaving out "the ".
- **Magic and powers.** The new kind `magic` (colour #B3439E / #E37FD0) has its own template and relations. Lore's built-in template is now What it is, Details, History.
- **Spoilers.** `Entry::revealed` maps keys to a book: "entry", "summary", "detail:<label>" or "section:<title>" (page JSON `revealed`). The panel's Spoilers section sets them, and badges show on the page.
- **Sharing** (`studio/bible_export.hpp`).
  - `View` filters a bible: every entry, or for a reader's guide (`readersGuide` and `upTo`) only entries and facts revealed by that book. A reader's guide also leaves out notes and notes per book.
  - `exportWebsite` writes index.html, glossary.html, an `e-<id>.html` page per entry, style.css (light and dark) and images/ (the type is sniffed from the bytes). Names are linked with `findNames`, and map pins are positioned by percentage.
  - `printableSource` builds a `typeset::Source`: a Part per kind, a chapter per entry (matter 2, so it's headed by the name with no number, built with `doc::Builder`), and a Glossary at the back. The app typesets it with the first preset (`chapterSinkLines` at most 3) and writes the PDF.
  - `pictureSize` reads PNG, GIF, JPEG and WebP headers.

## 0.34.1: searchable, scrolling pickers

Choosing who a relationship (or a family member) is with used a plain pop-up list that could run off the screen.
cjui's `showMenu` (and so `trackMenu`) now gives any top-level menu with 13 or more choices a type-to-search field
(letters filter by label, Backspace and Esc clear) and caps it at 14 rows, scrolling by wheel, arrow keys and Page Up/Down,
with small arrows at the edges instead of scroll bars. Every long pop-up list in the suite gets this.

## 0.34.2: question boxes at display scaling; names beside typographer's punctuation

- `cjui::messageBox` sized its window for the display's DPI but drew at 96 DPI (no `Gfx::setDpi`), so above 100%
  scaling the buttons were drawn smaller than, and away from, their click areas: only the keyboard worked. Fixed for
  every app (`d.gfx.setDpi(dpi)` before layout); checked in Wine at 144 DPI.
- Whole-word name matching (`studio/words.hpp`, used by `review::replaceWholeWord` and the mention counts in
  `entries.cpp`) decodes the UTF-8 character on each side instead of treating every non-ASCII byte as a letter, so
  curly quotes, apostrophes (possessives), dashes, ellipses and non-breaking spaces end a name; letters in any script
  still don't. Tested with “Marren, wait!”, Marren’s, Marren—, …Marren…, and not Marrenson, ÉMarren or Marrené.

## Sharing the book being written with NorthRay Capture (0.34.4, 16 Nov 2026)

- summary.json (beside the settings) also gives "book", "series" and "cover" for the book of the chapter in the
  editor: its title, its series line (`seriesLine`, shared with the cover designer: "Book Three of The Alvora
  Chronicles" when it's numbered in a series) and its cover's library file. NorthRay Capture's Book card shows them.
  Nothing leaves the PC.

## 0.35.0: polish (18 Nov 2026)

- **Editor** (`editor/src/editor.js`, bundled to `web/editor.js`):
  - A gliding cursor: `#caret` inside the article, placed from `coordsAtPos` on every selection change, focus, resize
    and view change, with a short transform transition and a breathing animation; `.smooth-caret` hides Windows' caret
    only while it shows (not while selecting, during IME composition, or read-only). Reduced motion turns both off.
  - Kept in the editor's own storage (localStorage; only conveniences): each chapter's scroll (`nr.scroll`, put back on
    load), and earlier versions for undo after reopening (`nr.undo.<chapter>`: the text as opened, then at most every
    90 s while writing and on leaving it; 12 kept, at most about 700 KB per chapter, least recently used chapters let go
    when storage is full). `makeState` replays them oldest first as whole-document replacements, each its own undo step
    (`closeHistory`), so Ctrl+Z steps back through them.
  - "Saved just now / a moment ago / N minutes ago / at 14:05", kept current every 10 s.
  - Style hints are worked out again only after typing pauses for 1.4 s (was 0.35 s).
  - Warm night paper (`paper: "night"` in the view settings, Aa menu): its own palette in either theme.
  - Review's "show it" (`selectComment`) centres the words and lights them up for 2 s (`cm-flash`), resolved or not.
  - Ctrl+K and Ctrl+/ in the text go to the app (`appCommand`); Link is now Ctrl+Alt+K.
- **App**:
  - Ctrl+K (`quickJump`): a searchable cjui menu of the book's chapters and scenes (indented, with words), its bible
    entries (with kinds) and the other books; choosing one opens it in Writing or Worldbuilding.
  - Ctrl+/ (`showShortcuts`): a GDI popup with the shortcuts in three columns, from `shortcutGroups()`, the same list
    the Settings page now draws.
  - The goal bar: today's words against the daily goal, 3 px along the foot of the top bar while writing (gold when
    reached, a tooltip with the numbers).
  - Drop lines (`drawDropLine`, `drawDropInto`): a rounded line with a ring at its start and a soft glow, or the row
    tinted and outlined for "inside"; outline, corkboard and library.
  - Bible cards: 100 px portraits (were 72); the cards are taller.
  - Family tree: Ctrl + wheel zooms about the pointer (`wb_.treeZoom`, 0.45 to 1.8; 0 = fit), and dragging the
    background pans it (`wb_.treePan`).
  - Planning: cards get a band and a wash in their viewpoint character's colour (`povColour`, ten colours chosen by a
    hash of the entry's id); the timeline's lanes show the same colour.
  - The text's right-click menu loses the browser's own items (back, reload, print, save, share, inspect, translate,
    read aloud and the like) and doubled separators.
- **Library**: `appearancesIn` keeps each chapter's result, read again only when its text's length, word count or
  modified time changes or the bible's names do (`appearanceCache_`), so Planning opens a long book without reading
  every chapter each time. Tested in `studiocore_tests` (994 checks).
- Already there: the selection's word count while selecting, focus mode dimming other paragraphs, word counts in the
  outline, and reopening the last book and chapter.
- Tested: the editor in Chromium with Playwright (cursor, scroll per chapter, saved text, night paper, undo after a
  reload); the app in Wine (Ctrl+K and choosing, the shortcuts sheet, the family tree's zoom and pan). Needs the real
  editor on Windows: the right-click menu, and the editor's keys reaching the app.


## 0.168.0: World maps, part 3, the globe (suite 0.257.0, 7 Dec 2026)

`studio/globe.hpp` (core, pixel work, tested without a window): `composeTexture` lays the map's `drawList` onto a 2:1 world picture (the box of the pictures not placed one by one fills it when it is 2:1 or `fit` is "stretch", else keeps its shape centred; `coverage`/`centreLon`/`centreLat` put them on part of the world; a base texture goes first), `render` wraps it on a sphere (orthographic; `sample` maps a disc point to texture u,v through north roll, tilt and the turned-to lon/lat; bilinear, alpha-weighted; the base colour shows through clear parts; edge shading), `patchOf`/`pieceAtLonLat`/`lonLatAt` for the mouse. `Piece` gains `globeWidth/Lon/Lat` (jigsaw placement; 0 width = unplaced, takes the layout) and `attach` (a layer's picture: carried by `moveSnapped`, set by `attachByPosition`, and on the globe the layer lands at the same fraction of its picture's patch). `Map` gains `shape` "sphere", `baseColour`, `baseTexture`, `globeSize`, `north`, `tilt`, `fit`, `coverage`, `centreLon`, `centreLat`. UI: `wmDrawGlobe` (texture made again only when the map, view, zoom or a piece changes; the sphere re-rendered when the turn changes and drawn with `drawPixels`), drag turns (drag 3), Arrange mode drags a picture over the sphere (drag 4, grabbed point kept) and the wheel scales it, `wmGlobeMenu` for the numbers. The web-view (WebGL) option was set aside for now: it shares its code with the website's turnable globe in part 4. Tested in `testGlobe168`. **Not run on Windows.**

## 0.167.0: World maps, part 2 (suite 0.256.0, 7 Dec 2026)

`Piece` gains `layer`, `submap`, `visible`, `locked`, `opacity`, `fadeIn`. `shown` is the map's own pictures (they set its `bounds`); `layersShown` its visible layers in a view; `layerAlpha(layer, zoom)` is the opacity times a fade from 0.7 to 1 of `fadeIn`. `drawList(maps, map, view, zoom)` flattens everything into `DrawItem{pieceId, blob, rect, alpha}` in the root's units: a sub-map layer maps the sub-map's bounds onto the layer's rectangle (alpha multiplies, to 4 levels, a map already in the chain is skipped); `wouldCycle` stops a placement that would make a map hold itself. UI (studio_maps.cpp): the board draws `drawList` (wrapped copies shifted by the map's width, `drawImage` with the alpha), hit-tests the same list (hidden and locked layers pass through), a layer moves freely while a base picture snaps; a Layers list over the board (show, lock, select); actions for fade, fade in on zoom, Larger/Smaller (about the centre), Open that map; `Map::realm` set from a Realm menu, and the map chooser offers a map for each realm without one. Tested in `testWorldMapLayers167`. **Not run on Windows.**

## 0.166.0: World maps, part 1 (suite 0.255.0, 7 Dec 2026)

Request of 7 Dec (world maps on a plane or sphere), in four releases: (1) pictures and views, (2) sub-map layers and one map per realm, (3) the globe (drawn by the app and in the web view, both as options), (4) Markdown, ZIP, website, PDF, Show as of, Edit in Drawing. A Maps page per world; existing place and realm maps stay. `studio/worldmaps.hpp` (core): `Map{id,name,shape,wrap,realm,pieces,views}`, `Piece{blob,x,y,w,h,view}`, kept as setting `worldmaps:<world id | book:<id>>`. `shown` (a view's pieces; "" view = every view), `bounds`, `placeBeside` (new pictures go to the right), `moveSnapped` (edges snap within a distance), `removeView`. Pictures are Artwork blobs, so the ZIP's hash scan carries them. UI (`studio_maps.cpp`): `wm_` state, `drawWorldMaps`, mouse and wheel handlers wired in `onMouseDown/Move/Up`, `ownZoomAt`; wrap draws copies either side; drawing uses `gfx_.drawImage`, which loads premultiplied BGRA, so transparency is kept. Tested in `testWorldMaps166`. **The page wasn't run on Windows.** Not yet: sphere, layers, realms' maps, export carrying.

## 0.165.0: Your own bible quotes (suite 0.254.0, 7 Dec 2026)

`studio/quotes.hpp` (core): a quote is {id, node, text, trimStart, trimEnd}; an entry's set and mode live in setting `quotes:<entry>` (an empty set removes it). `resolve(quotable, quote)` finds the words in the chapter's `bible::quotableText` (single-spaced): exact is Ok; otherwise the first and last k words (k from 4 down to 2, the head unique) are found and what lies between is taken (Moved); else Gone. Trims are in words. `add` refuses words that aren't all quotable text (headings, date lines, scene breaks). `bible::excerptsOf` now: the chosen quotes (books shown only, Gone skipped, `Excerpt::chosen`), then the automatic pick per the mode (`chosen-else-auto` default, `fill`, `auto`, `chosen`; the entry's mode, else `Options::quoteMode`), capped at `Options::excerptLimit` (1 to 20, default 3) a book. The automatic pick finds a character by first name alone (a copy of the entry with no aliases and name cut at the first space). Share settings gain `excerptLimit` and `quoteMode`. UI: the editor's right-click "Use as a quote for…" (`chooseQuoteFor`, a `reviewBox` with the named characters first) and the Quotes part of an entry page (studio_world.cpp; resolved rows cached for 3 s or until the setting changes). Tested in `testQuotes165` and the updated excerpt test (Night, naming her by surname only, no longer joins). **Release 2 still to do:** Markdown carrying chosen quotes, and the Planning scene card's "Quote for this character". **The right-click, dialog and page weren't run on Windows.**

## 0.164.0: Several language files at once (suite 0.253.0, 7 Dec 2026)

`StudioApp::importLanguages` opens the file dialog with `FOS_ALLOWMULTISELECT` and reads each file with `conlang::importFile`; the languages from all of them go into the one existing preview (`got`), so the review, rename detection and the single Undo are unchanged. A file that fails, or is over 32 MB, is listed after the others; a language whose name (`merge::nameKey`) is already in an earlier file is left out and listed. The export date used for "edited since" is the oldest of the files', or none if any file has no date. Only the dialog and the reading changed, so there's no new core test. **Not run on Windows.**

## 0.163.0: Apostrophes in read aloud (suite 0.252.0, 7 Dec 2026)

`readaloud::key` lowers ASCII capitals and turns every apostrophe-like mark (' ’ ‘ ʼ ʻ ʹ ` ´) into a plain one; language words are stored under it and text tokens looked up under it. A word with a mark at its start or end ('ael, doro') is found by trying the token with the mark just before or after it. A word with a mark inside was already one token; the mismatch (curly in the text, straight in the language) was the fault. Tested in `testReadAloud160`.

## 0.162.0: Read aloud speaks the text (suite 0.251.0, 7 Dec 2026)

The 0.160 voice went through MinGW's `sapi.h` vtable, and the spoken stretches were skipped (only recordings played). `Voice` (studio_languages.cpp) now drives `SAPI.SpVoice` by late binding (`IDispatch`: Speak with async and not-XML flags, WaitUntilDone, purge to stop), checked before the thread starts and again in it; failures are said through `readNote_` (drained by `onTimer`). Tried only to compile: Wine can't run it here. **Not run on Windows.**

## 0.161.0: The microphone (suite 0.250.0, 7 Dec 2026)

Word recording uses `cjui::MicRecorder` (see Conlang's ARCHITECTURE 0.1.4), with a level bar in the word's panel; play, Play all and read aloud open sounds through `mciOpenSound` and use one temp file per recording. The earlier fixed temp name could replay a previous word's sound. cjui now links winmm. **Not run on Windows.**

## 0.160.0: Read aloud (suite 0.249.0, 7 Dec 2026)

`StudioApp::readAloud` (studio_languages.cpp) takes the chapter's plain text and `studio/readaloud.hpp`'s `split` (core, tested in `testReadAloud160`) cuts it into stretches: text for the voice and words of the book's (and its world's) languages, which play from their recordings or, with none, are left out. A thread speaks each stretch with SAPI's `ISpVoice` (`SPF_ASYNC`, polled with `WaitUntilDone`; Stop purges it) and plays recordings through MCI (alias `nrread`). The GUIDs are written out in the code, so nothing needs `sapi.lib`. Tool id `readaloud` in the Check group (Icon::Speech). Language words are matched ignoring ASCII case; a conlang word that is also an ordinary word of the writing's language is taken as the language's. Also: ♪ on word rows, Play all (a thread, alias `nrall`) and Next without a recording on the Languages page. **Voice and playback haven't run on Windows.**

## 0.159.0: Recordings of words (suite 0.248.0, 7 Dec 2026)

See `apps/conlang/docs/ARCHITECTURE.md` (0.1.2). Core: `conlang::Word::recording` and file-only `recordingData` (`languageFrom`, `languageJson`, `fileExtras`); an update from a file keeps a word's recording. Studio: the word panel's Record, Choose a file, Play, Remove (`recordWord`, `chooseWordRecording`, `playWordRecording`, `setWordRecording`; winmm now linked); .nrlang export fills each word's `recordingData`, import stores it. The world ZIP carries them unchanged (blobs named in settings). Test: `testWordRecordings158`.

## 0.158.0: General bug-fix run (suite 0.247.0, 7 Dec 2026)

Checked: `ctest` (7 of 7), the editor's `npm test` (50) and the five Chromium checks in `tools/editor-*-check.cjs`, all passing before any change. Review of the script-version, plan-reset and world-ZIP code found one fault: `Library::exportJson` left out `adaptation_of`, so an exported script version read as a separate book. It now writes `adaptationOf` (test in `testAdaptations154`). The sync and world ZIP were already right: they write the whole `books` row. Not checked: anything needing Windows (file dialogs, popups).

## 0.157.0: A whole world as a ZIP (suite 0.246.0, 7 Dec 2026)

- The ZIP reuses the sync's world-as-files (`Library::worldFiles`, `applyWorldFiles`), so everything the sync carries travels: books, chapters, editions, snapshots, comments, series and memberships, entries and links, artworks, pictures (`objects/`), fonts and the settings that name the world or its books. Added: `northray-world.json` (format, app version, counts). Left out: `node_versions` history.
- miniz is built without file code (`MINIZ_NO_STDIO`), so reading and writing go through read/write callbacks on a `FILE*` (UTF-8 paths on Windows through `_wfopen`); writing goes to `<name>.part` and is renamed. Limits on reading: file count, size per file and in all; names must pass `sync::validPath`.
- Import: `inspect` first (name, counts, whether the id is already here). As a copy, ids are swapped textually (they are UUIDs); the name gets " (copy)". As an update, `applyWorldFiles` upserts by id and the chapters whose text differs pass `keepVersions`.
- Tested in the core (`testWorldZip157`: export, import into an empty library, update with a kept version, copy with new ids, a file that isn't a ZIP). The dialogs and the toolbar items have not been run on Windows.

## 0.156.0: Guidance for changing prose into script (suite 0.245.0, 4 Dec 2026)

- `formatHelp` (`studio_pages.cpp`) gives one note per format under the Format choice (book page and side panel) saying how to reach it from prose (New script version, or Format), what styles and keys it has, and that changing format never changes the text. The Format popups carry short descriptions. Checked in Wine (the note shows on Book settings); not on Windows.

## 0.155.0: TV script, stage play and audio drama (suite 0.244.0, 4 Dec 2026)

- One mechanism, four kinds: `format:<book>` is "screenplay", "tv", "stage" or "audio" (comic is separate). The editor gets the kind in the view message's `screen` field and shows only that kind's styles (`SCRIPT_SETS`); `NEXT_BY_KIND` overrides what Enter gives next. New styles are in the shared list in `document.cpp`, so every kind survives Word export and import.
- Typesetting: the three presets reuse the screenplay design (`Design::screenplay`) and `screenplayBlocks` lays out the new styles: acts centred, underlined and starting a page, stage directions and settings in italics, sound and music cues in bold capitals, narration set in.
- Checked by the core tests (all four presets typeset, acts on separate pages) and `tools/editor-screenplay-check.cjs` (Enter and Alt flows for each kind). Not looked at on a Windows PC. Decision: released as one 0.155 instead of 0.155 and 0.156, because the audio formats came with the same mechanism.

## 0.154.0: Script versions, screenplays, start the plan again (suite 0.243.0, 4 Dec 2026)

- **Script versions** are hidden `Book` rows (`adaptation_of` column, added by the existing column-upgrade list) in the base book's world. Everything that lists books (`liveBooks`, `standaloneBooksIn`, series) skips them; `bookVisible` is false when the base book is gone or in the Trash. They appear in the base book's Editions tab, with Write and Settings. The bible, calendar and world settings are shared because they belong to the world; the plan's own settings (threads, timeline) are per book and are not copied. Decision: separate text, not separate books (director, 3 Dec 22:15).
- **Formats** are one setting, `format:<book>`: novel, comic or screenplay. A book can be a screenplay on its own (stand-alone script project) or as a version.
- **Screenplay**: six paragraph styles in `document.cpp`; `typeset.cpp` `screenplayBlocks` lays them out (character 2.2 in, speech 1 in in and 2.5 in wide, parenthetical 1.6 in, transition right-aligned) on the "screenplay" preset; scene headings and characters print in capitals. Checked by `tools/editor-screenplay-check.cjs` (Chromium) and the core tests; the printed pages have not been looked at on a Windows PC.
- **resetPlan** keeps the parts, chapters and scenes with writing in them or beneath them; others go to the Trash. Settings cleared: `threads:`, `structure:`, `nodeplaces:`, `nodenotes:`, `nodecast:` and the timeline's `nodes`/`events`. One Undo through `planState`.
- **Template export** writes a blank Markdown page of a kind from the sections in the template editor.

## 0.153.0: Planning in calendar dates by default (suite 0.242.0, 3 Dec 2026)

The director: "planning should work in calendar dates"; his answer was dates on by default when the world has a calendar. `cal::storySpan` now treats a timeline with no `calendar` and no `unit` key as in dates when `calendarOfBook` isn't empty, with `cal::defaultStoryStart` (shared with the Calendar dates choice); `StudioApp::setStoryTime` writes `start` on the first placement; `continuity.cpp` reads `storySpan` rather than the raw key. Choosing Days, Weeks, Months or Years sets `unit`, so it stays. Not changed (the director could still want them): other day numbers in Planning that don't go through the timeline. Tested in `studiocore_tests` (3,489) and looked at under Wine with a calendar added.

## 0.152.0: name clash finder (suite 0.241.0, 1 Dec 2026)

First of the director's remaining suite features. The request file wasn't in the session, so the rules follow the one-line summary ("name clash finder") and are deliberately simple and listed in the manual. `review::nameClashes` (see the manual). UI in `studio_review.cpp` under the Names section. Tested in `studiocore_tests` (3,488 checks) and looked at under Wine. If the director's file asks for more (sound-alikes, clashes with the manuscript's words, across a series), extend the same function.

## 0.151.0: palettes shared with NorthRay Drawing (suite 0.240.0, 1 Dec 2026)

The Writing Studio half of the director's Drawing suggestions 15–18: a page's Palette section has Draw with it… (`openInDrawing("--page", id)`), which starts Drawing with the page linked. Nothing else changes here: the palette was already `Entry::palette`, which Drawing now reads and writes (`Library::reload` on its side, `changedElsewhere` on ours). See `apps/drawing/docs/ARCHITECTURE.md`, "Bible palettes". Not run on Windows.

## 0.150.0: relationships that read correctly from the other page (suite 0.239.0, 30 Nov 2026)

The director's request "two-way relationship labels (bug and request)", from a bible PDF where a link written from A showed on B in the same words. Answers: an arrow line as the fallback, and ask for new labels with a guess filled in (`claude/studio-relationship-reverses-answers-2026-11-30.md`).

- **Cause:** `reverseRelation`, `guessReverseRelation` and `relationReverse` returned the label itself for anything unknown, and nothing checked whether the other page already said it.
- **Core:** more built-in pairs; unknown is now "" (`CustomRelation::same` marks kinds that read the same both ways; `looksSymmetric` decides for old and new ones; kinds stored before with reverse == label become unknown, or same if their words say so). `Library::readLinks` gives an entry's links as read from it, each once, with `arrow` for an unknown other side; `linkCovered` finds a line already said from either side.
- **Display:** `relationsOf` (website, PDF, PowerPoint) and the page's list use `readLinks`; an arrow line reads "Lantern → Made from → this page".
- **App:** `askRelationWords` ("On the other page, this reads as…": Use this, Reads the same both ways, Not sure yet) when a new kind is made or first typed; `cjui::askTextChoice`. Import many pages and pasted pages list new kinds with their guessed reverse and note lines already covered.
- **Tests:** core 3,486 checks (3,448 before). Checked under Wine: the Relationships page with the new built-in pairs. The new box wasn't driven through a real Windows file or key session.

## 0.149.0: colour palettes on bible pages (suite 0.238.0, 30 Nov 2026)

The director's outstanding list, item 5 ("NorthRay - request - colour palettes in the bible.md" was summarised there; the full file wasn't in this session's uploads, so this follows the summary and the Drawing suggestions 15–22). This release is the Writing Studio side; two-way sync with NorthRay Drawing comes next.

- **Data:** `Entry::palette`, a list of `Entry::Swatch {name, hex}` in the writer's order, beside the single `colour`. Page JSON `"palette": [["Hair", "#6B3A2A"], …]`, written only when there are colours; bad hex values are dropped on reading. `mergeEntries` adds the other page's colours it lacks by name (`palette::mergeInto`; a nameless colour is a duplicate when its hex is there).
- **`studio/palette.hpp`:** `normHex` (#rgb, rrggbb, any case → #RRGGBB), the line (`Hair | #6B3A2A`; also read: `Hair #6B3A2A`, `Hair: #6B3A2A`, `#6B3A2A Hair`, `Stone 8A8F96`), `parseList` for `;`/`,` lists, `rgbWords`/`cmykWords` (CMYK is the naive formula, labelled as a rough guide), GIMP `.gpl` and Adobe `.ase` 1.0 (a group, RGB global colours, UTF-16BE names; reads RGB, CMYK and Gray) both ways, `loadPicture` (stb), `colourAt` (a 5×5 average) and `mainColours` (4-bit buckets of a ≤250-px sampling, merged within 44 RGB units, biggest first).
- **Text forms:** the Markdown export writes `Palette colour: Name | #HEX` after `Colour:`; reading replaces the page's palette as exactly as the other parts (the preview counts it as a change, `unchanged` compares it). `paste::parse` takes `Palette colour:`/`Palette color:`/`Swatch:` one a line and `Palette:` as a list, never as a detail; `Report::palette` counts them.
- **Artist sheet:** `cover::artistSheet` reuses the cover's canvas, font writer and picture drawing. A4 or Letter (the user's measurement setting) at 150 dpi; the title, kind and world, the picture whole at the right when there is one, swatches with name, hex, RGB and CMYK, two columns when there's room, more pages for many colours (up to 40), one PDF.
- **App (`studio_palette.cpp`):** a Palette part on every page, after the family and map parts and before Pictures, in On this page. Swatch tiles; click or right-click for Change the colour (the colour wheel with the page's colours as swatches), Rename, Copy #hex, Move earlier/later, Remove, each with Undo. "+ Add a colour…" asks for the colour, then its name. "Take one from its picture" shows the picture in the part; a click takes the colour (`mouseX/mouseY` over the picture) and asks its name; Stop ends it, and opening another page turns it off. The panel's How it looks › Palette menu has those, Suggest colours from its picture (main colours not already in the palette), palette files in and out, and the artist sheet.
- **Tested:** core 3,448 checks (`testPalettes`: the line forms, both files round-tripped with an accented name, main colours and colourAt on made pixels, merging, the page reopened, Markdown out and back with a changed and an added colour and then unchanged, a pasted page, two pages merged, the sheet's page count). The sheet was looked at as a picture with and without a portrait. In Wine on Isla Merrow's page with a test portrait: the swatches, the panel's Palette menu, taking the coat's colour from the picture (#C9A227, exact), the swatch menu, and the suggestions menu. Not tried in Wine: the file dialogs (export/import/sheet save), which are the standard Windows ones.

## 0.148.0: eras that count from year 0 (suite 0.237.0, 30 Nov 2026)

The director's outstanding list, item 2, answered "each era": a choice per era, not one for the whole calendar.

- `cal::Era` gains `bool fromZero` (default false, so every saved calendar reads as before). `eraYear` and `plainYear` use a base of 0 or 1: counting up, an era starting at plain year S calls S "year 0" instead of "year 1"; counting down, the era's last year (the one before the next era) is "0" instead of "1". The two functions stay exact inverses (`testErasFromZero` round-trips every year from 1 to 1,020 through three calendars: up from 0, down to 0 beside up from 1, and up from 1).
- JSON: `"fromZero": true`, written only when set. Text file: `Era: Second Lamp (SL) from year 500, counting from 0` and `…, counting down to 0`. The reader also accepts `counts from 0`, `from 0` and ` to 0`, and strips them before the existing counting-down check.
- UI: the era's count chooser (`studio_calendar.cpp`) has four choices, "Up from 1/0", "Down to 1/0", and the note under the era names its first or last year. "Before the first era" now says "the year before the first era begins", which is true for both counts.
- Tested: core tests 3,412 pass. In Wine: Make the calendar › Add an era, opened the chooser (four choices shown), picked "Up from 0", and the note read "Its years count from 0: year 1 is 0 New era". Nothing here needs Windows beyond the usual.

## 0.147.0: book versions numbered by series (suite 0.236.0, 30 Nov 2026)

The director's request of 30 Nov, 21:58: numbers counted through the whole world mean nothing to a writer, and change
when a book is added to another series.
- **`asof::Shelf`** replaces the plain book list:
  - It holds the reading order; for each book, its series group, the series name and its number there (the
    membership's own number, else its place); and `seriesLabel`.
  - A book in two series counts in the first.
  - Books in no series form one group of their own, in reading order, so a world with no series behaves as before.
  - A `std::vector<Id>` still converts implicitly to a one-group Shelf, so old callers and the 0.136/0.142 tests keep
    world numbering.
- **"From then on":** `partIn` applies a from-version only within the book's group.
- **Spoilers ("revealed in a later book"):** these still go by the whole world's reading order. That wasn't part of
  the request.
- **Labels:**
  - "In <series> <n>: <title>" and "From <series> <n> on: <title>".
  - Runs join only within a series: "In <series> 1 and 2".
  - A book in no series reads "In <title>" or "From <title> on". A run of them is named by title: "In A and B".
- **Markdown:**
  - Written: `#### Only in <series> book <n>: <title>`, `#### From <series> book <n>: <title>` and `#### Only in:
    <title>` / `#### From: <title>`.
  - `readPage` still reads `#### [Only in |From ]book N: <title>` too.
  - The title decides first. With no title, `bookBySeries` (series by name, ignoring capitals, then its number or
    place) or the old world number decides.
  - `VersionBook` carries `seriesName`/`seriesNumber`, so the import's questions name the series form.
- **App:**
  - `worldShelf()` is cached by world, book and `changesMade()`.
  - `bookPlaceLabel()` gives "<series> <n>: <title>". It's used by Show as of, A version for a book, the version
    headings on a page, the Through the books cards, Share the bible's Book versions, the Markdown export's menu and
    the import's book menu.
  - A version heading too long to sit beside its chips goes on a line of its own.
- **Not done:** carrying a version across series when the writer chooses to (the request's "unless the writer chooses").
  It's left until asked for, as it needs a choice per version.
- **Tested:**
  - `testVersionsBySeries`: two series and a book in none, shelf labels, from-on staying in its series, the series
    labels and a joined run, the Markdown series form out and back with every version kept, and a series-and-number
    heading with no title, beside an old world-numbered one. 3,396 checks.
  - In Wine: the version headings, Show as of's list and the Through the books cards on the demo world's series.

## 0.146.0: inner text converted as it's pasted (suite 0.235.0, 30 Nov 2026)

The leftover from the inner-text request (the director's list of 30 Nov, item 8).
- **Editor:**
  - `innerpaste.js` turns the book's draft marking into the inner mark (or the draft mark, for notes) inside
    `transformPasted`, after the usual tidying. It's one Transform on the pasted slice, so Ctrl+Z takes back the
    whole paste.
  - Text pasted inline is wrapped in a paragraph to work on, then unwrapped.
  - **Sure cases only:**
    - The marks sit at word edges, with no doubled marks (`**bold**`).
    - Nothing inside speech: curly or paired straight double quotes, and single quotes when the book's dialogue uses
      them (then single-quoted thoughts aren't looked for at all).
    - Single quotes skip apostrophes.
    - Italics count only as runs of three words or more.
  - Everything else is left for Review › Inner text. A notice says how many places were converted.
- **App:** Typesetting › Inner text › When pasting into Writing chooses the marking and the style. Notes to self use the
  note marks from Settings, or the book's own. `sendView` sends `paste` with the `inner` message.
- **Store listing:** `shared/metadata/apps/writing-studio.json` was brought up to date (its description was 0.61's).
- **Tested:**
  - Node: `test/innerpaste.test.mjs`, 6 tests: asterisks, dialogue, doubled marks, snake_case, apostrophes, singles as
    dialogue, inline paste, notes, italics runs. The editor suite now has 50 tests.
  - Chromium: `tools/editor-inner-check.cjs`, 13 checks. A real paste through `pasteText` turned `*not again,*` into a
    thought, left `*please*` inside dialogue, and showed the notice.
  - Wine: the Typesetting chooser and its menu.

## 0.145.0: book versions on import, and the deck on Share (suite 0.234.0, 30 Nov 2026)

The director's report of 30 Nov, 21:31: an imported `#### Only in book 7: [title]`, whose title was in no book of the
world, landed on another book by its number, and nothing said so.
- **Cause:** `importExact` fell back to `booksInOrder[number - 1]` whenever the title wasn't found.
- **Fix:**
  - A version goes to the book of its title. With no title in the heading, it goes by its number.
  - An unfound title goes where the writer chose (`versionBooks` map), else it's left out and listed in `unread`.
  - `paste::versionBooks` gives the preview its list: each book named, how many versions, the pages they're on, the
    book found by title, and the book at that number (offered as a suggestion only).
  - **The app:**
    - The review box's summary has a "Book versions:" line, with "(a book not in this world: you'll be asked)" where
      the title isn't found.
    - After the review, each unfound title gets a choiceBox naming the book at that number here, with three answers:
      Put them on a book… (a menu of the world's books, in order), Make the book (in the world; not when the bible is
      an independent book's), or Leave them out (the default).
    - A book made this way isn't taken back by the import's Ctrl+Z.
- **Numbering, written down:** "Book N" is the book's place in `bible::booksInOrder`: each series in its reading
  order, then the books in no series, through the whole world. The export and import count the same way.
- **Share the bible › MAKE:** a third choice, A PowerPoint deck, made with the same `bible::Options` as the PDF (who
  it's for, book versions) through `publish::biblePptx`. The bible's Tools › Export as PowerPoint… stays.
- **cjui `choiceBox`:** the box widens (up to 860) to fit all its buttons in a row. Three long choices and Cancel had
  pushed the first off the left edge, as Wine showed.
- **Tested:**
  - `testBookVersions` (3,380 checks) covers: an unfound title left out and said; `versionBooks` reporting it, with
    the book at its number as a suggestion; a choice attaching it to another book; a choice leaving it out; and a
    heading with no title going by number. It replaces 0.136's check, which expected the number fallback.
  - In Wine, a pasted export with two versions for "The Second Siege": the preview's line, the question with all four
    buttons, Leave them out (said in the result), and Put them on a book… › book 1. The library then held both versions
    on book 1.

## 0.144.0: animations and speed (suite 0.233.0, 30 Nov 2026)

The director's request of 30 Nov, 19:49 (part 3): animations throughout, and a better frame rate. He chose all four:
smoother scrolling, page changes, panels and menus, hover and press.

- **Frame rate (cjui, every app):** the cause was in `AppWindow::paint`.
  - The cause: while anything animated, the next frame came from `SetTimer(15 ms)`. Windows' timers tick at about
    15.6 ms and `EndDraw` already waits for the display's refresh, so each frame missed a refresh and animations ran
    at about 30 fps on a 60 Hz screen, worse on faster ones.
  - The fix: the next frame is asked for at once, with `InvalidateRect`, so presenting paces it at the display's rate.
    Frames that come faster than 240 a second (no refresh wait: a covered window, a remote session), or a hidden or
    minimised window, fall back to a 10 ms timer, so nothing spins.
  - Smooth scrolling (the eased `scrollTarget_`) and every `anim` benefit with no other change.
- **Page changes:** `AppWindow::pageChanged()` restarts the fade and rise without moving the scroll. Writing Studio's
  `drawFrame` calls it when `placeNow()` changes: a tab, an entry, a chapter, a workspace, or the Library's view.
- **Panels:** the outline's width (`#sideW`) and the right card's presence (`#cardIn`) ease towards their targets.
  - The outline is drawn at its full width and slid out from under the rail; the zoom area's clip hides the rest.
  - The card slides in from the right edge as the page narrows.
  - When a panel is hidden it isn't drawn, so the page simply widens.
- **Menus and dialogs:** `cjui::showFadingIn` fades in menus, submenus, message boxes and `askText` over 110 ms
  (layered alpha, eased), then removes `WS_EX_LAYERED`. Menus are painted before they're shown.
- **Press:**
  - `drawPressFeedback` gives every pressed hit area a soft shade (6–7 %), at once on the press and fading over about
    200 ms after.
  - It's drawn over the area's own drawing, in the zoom area's space (`Hit::inArea`) or the window's.
  - It's left out where the drawing asked `pressed(id)`; the calm buttons, segmented controls and caption buttons
    have their own press look.
  - Areas larger than 900×700 (a whole page) are skipped.
- **Windows' animation effects off:** `anim`, `pageProgress` and `showFadingIn` jump straight to their ends, as before.
- **Tested in Wine:**
  - Writing with F3 off and on, Typesetting's Contents menu, and Glyph's Scale… box all end in their usual state, and
    nothing crashes.
  - Wine draws no refresh-paced frames, so the timer fallback is what ran there.
  - Native core tests pass (3,373).
- **Needs a real Windows PC:**
  - The frame rate itself (`NORTHRAY_FRAME_LOG` records each frame's time).
  - The fades on layered windows.
  - How the slide and the press feel.

## 0.143.0: book versions in the PowerPoint deck (suite 0.232.0, 30 Nov 2026)

The director said yes to versions in the bible's PowerPoint, too.
- **What it does:** `publish::biblePptx` follows the view's options as the PDF does. With no `asOf`, the summary's and
  details' `labelledVersions` go under them, in the muted 14 pt. Each one is on a single line, with new lines turned to
  semicolons, cut at about 220 characters. Sections aren't on the slides, so neither are their versions.
- **Tested:** `testBookVersions` unzips the deck's slides and finds both labelled lines. 3,373 checks.

## 0.142.0: book versions in the shared bible (suite 0.231.0, 30 Nov 2026)

The director's request of 30 Nov, 21:01: an all-books bible's PDF and website showed only the general text, so book
versions dropped out silently.
- **Core:**
  - `asof::labelledVersions(lib, e, part, order)`:
    - Labels: "In book N: Title (adds)" for one book, "From book N on: Title (replaces)" for one that carries on.
    - Book-only versions with the same words in consecutive books become one: "In books 1 and 2 (adds)". Within a
      book, the book-only versions are sorted first so they can join.
    - Versions whose book is gone are left out.
  - `bible::Options::versions` (default on) prints them when there's no `asOf` and it isn't a reader's guide up to a
    book.
  - **Website:** `.ver` blocks under the summary and each section; the details' versions as `tr.ver` rows in the box.
    They're set in, with a rule and the muted colour.
  - **PDF:** each version is a blockquote, with its label in italics and the details as labelled lines.
  - A section that is empty in general but has versions now gets its heading.
- **App:** Share the bible › Book versions (own bible, two or more books) offers all books labelled, as it stands in
  book N, or the general text only. It's kept in the share setting (`versions`, `versionsBook`). Share no longer
  follows `wb_.asOf` silently.
- **Markdown:** unchanged. An all-books export already wrote `####` versions, which the import reads back (tested since
  0.136).
- **Tested:**
  - `testBookVersions` gained 0.142 checks: labels, the joined run, the PDF source and website HTML containing the
    labelled versions, none with general text only, and as of book 2 with no labels and nothing from book 3.
    3,371 checks.
  - A demo-world PDF and website were made natively with two versions on Harrow Point and looked at.
  - In Wine: Share the bible's Book versions row and its menu.

## 0.141.0: the name card's badge (suite 0.230.0, 30 Nov 2026)

The director's screenshot after 0.140: on a character with a picture, the Glyph symbol's badge showed only a dot.
- **Cause:** `.nc-pic .nr-icon` sets `--s: 100%`. The badge's `font-size: calc(var(--s) * .22)` and its symbol's
  `calc(var(--s) * .26)` became percentages of percentages: about 1.3 px. 0.140 fixed only the symbol without a
  picture.
- **Fix:** in the name card the badge is 11px and its symbol 1.55em (9px on the small card).
- **Tested:** `editor-symbol-card-check.cjs` now also hovers a name with a picture. The badge's symbol is in Glyph's
  font at 17 px in a 27 px badge, and the screenshot shows the star.

## 0.140.0: Glyph symbols on name cards (suite 0.228.0, 30 Nov 2026)

The director's report of 30 Nov, 20:10: custom Glyph symbols weren't showing on the character card in Writing.
- **Cause:** the editor page's Content Security Policy allowed fonts only from `'self'`, `worldfonts.` and `fonts.`. Since
  0.109, `setSymbolFonts` has loaded Glyph's fonts from `https://symbols.nrstudio.localhost/`, and Chromium blocked
  every load. A Glyph symbol (a private-use character) had no font, so the name card, the viewpoint chip and the text
  showed nothing or a box. Preview's ebook page had the same gap. Earlier checks only ever tested inserting symbols,
  never drawing them.
- **Fix:** `symbols.nrstudio.localhost` is added to `font-src` in `editor.html` and `ebook.html`. `--symbol-first` puts
  Glyph's families in front of the emoji fonts on `.nr-icon .mark.sym`, and the name card's symbol is drawn at 1.6em.
- **Tested:** `tools/editor-symbol-card-check.cjs` loads a real glyphcore font (`editor/test/fixtures/lantern-marks.ttf`,
  a star at U+E000) through the symbols host. It checks the font loads, that the policy allows it, and that the chip
  and the name card set the symbol in it (screenshot shows the star). Against 0.139's page the same check fails with
  the CSP error. Editor tests: 44 pass. Needs a real Windows PC: the director's own symbols on his entries.

## 0.139.0: inner-text styles (suite 0.227.0, 30 Nov 2026)

The director's request of 30 Nov, 19:49 (`claude/studio-inner-text-colour-animations-answers-2026-11-30.md`), part 2:
inner text, everything at once.
- **Core: `studio/innertext.hpp`**, portable and tested.
  - Six built-in styles (thought T, telepathy P, signed S, remembered R, written W, foreign F) and a book's own.
  - A book's settings are kept in setting `innertext:<book>`: each style's look, plus how dialogue is quoted and the
    note-to-self marks (empty means use Settings).
  - **One mark:** the editor's `inner` mark, by style id. `document.cpp` sanitises it, and `wordCount` now leaves out
    notes to self.
  - **Printing:** `forPrint` turns each mark into its style's look: italic flips, and it can add bold, small capitals,
    a font and quote nodes round the run. `typeset::snapshot` calls it, so Preview, the PDF, the ebook, DOCX and the
    manuscript for agents all agree.
  - **The converter:** `findIn` finds what a draft marked by hand. It skips dialogue with a speech mask that follows
    continued speech, applies apostrophe rules, and flags anything unsure with a reason. `apply` converts a chosen
    subset; its markers are removed or kept, and a tag after the text can be taken out. `thoughtTags` and `removeTags`
    handle the tags, and `notesIn` lists notes to self.
- **Editor:**
  - The `inner` mark comes first in the schema, so a style's quotation marks go round the whole run.
  - The `markInner(id)` command marks the selection, or takes the mark off when it's the same style or "".
  - The `innerKeys` plugin handles Alt+Shift+letter, using `KeyboardEvent.code` so it works on any keyboard layout.
  - `{type:"inner", styles, css}` replaces a constructed stylesheet. The page's CSP has `style-src 'self'`, so an
    inline `<style>` is blocked; the first try did that and the Chromium check caught it.
- **App:**
  - The right-click menu gets a Mark as submenu. `WebPane` turns items named `"group\x1Flabel"` into a WebView2
    `SUBMENU` item with children, which other menus can use too.
  - Typesetting gets an Inner text section: Look menus per style, Add a style of your own, and how this book's
    dialogue is quoted.
  - Settings › Writing gets dialogue quotes and the note marks.
  - Review gets section 11, Inner text: Convert marked text with ticks (unsure matches are left unticked), a check that
    the chapter hasn't changed since the matches were found, and one Undo through `restoreNodeText`. It also has the
    thought-tag list and Notes to self.
  - Chapter tools gain Convert marked text…, and the shortcuts sheet lists the Alt+Shift letters.
- **Markdown:** `documentMarkdown` writes `*words*{.id}`, and `markdownRuns` reads it back. The import's joining of a
  short title line onto "Chapter N" now looks past closing Markdown marks.
- **Tested:**
  - `studiocore_tests` 3,359 checks pass. They cover the converter, the snapshot's look, the thought-tag dedupe and the
    Markdown round trip.
  - Editor tests: 44 pass.
  - `tools/editor-inner-check.cjs` runs the real editor in Chromium (9 checks): the look, Mark as, Not inner text,
    Alt+Shift+P on and off, and an unused letter.
  - In Wine at 1366×900:
    - Typesetting › Inner text and a Look menu.
    - Settings › Writing.
    - Review › Inner text, converting asterisks and a [bracketed] note into a note to self, with Undo shown.
    - The tool in Chapter tools.
    - A crash found there and fixed: the menu's labels referred to locals of the frame that drew it.
  - Needs a real Windows PC: the right-click submenu, and the shortcuts in WebView2.
- **Not yet:**
  - Paste tidy converting a book's draft marking as you paste. The settings fields exist, but nothing uses them yet.
  - A per-book note-marks control.
  - A Word import that maps a draft's italics, beyond running Convert marked text with Italics.

## 0.138.0: the colour wheel; World on the rail (suite 0.226.0, 30 Nov 2026)

The director's request of 30 Nov, 19:49 (`claude/studio-inner-text-colour-animations-answers-2026-11-30.md`), part 1.
- **`cjui::colourBox`** (shared, so other apps can use it):
  - A colour mode of the cjui dialog. The hue and saturation wheel is drawn as pixels (`Gfx::drawPixels`, keyed by
    brightness) with a soft rim and a ring marking the choice.
  - A brightness slider is drawn as 64 steps of the chosen hue.
  - Swatches are real colours, ringed when they're the current one. A #RRGGBB box takes typed hex (WM_CHAR,
    Backspace).
  - The buttons are "Use this colour", an optional automatic button, and Cancel.
  - `ColourChoice` holds "#RRGGBB" strings, so `dialog.hpp` needs no `gfx.hpp`.
  - The director's screenshot showed the old menu's "●" swatches drawn in white. That menu is gone.
- **World on the rail:** `openTab` resets `wb_` (keeping the world, book and `asOf`) before `openWorldbuilding`, so
  it opens the cards of Everything every time.
- **Tested in Wine at 1366×768:**
  - The wheel opened from Isla Merrow's panel, and a click on the wheel's red edge gave #D61F02 in the preview and
    the slider.
  - World on the rail from an entry page went back to the cards.
  - **Needs Windows:** dragging on the wheel and the slider, and typing a hex.

## 0.137.0: the bible as PowerPoint (suite 0.225.0, 30 Nov 2026)

The director chose "Kinds and entries" (`claude/studio-book-sections-signs-pptx-answers-2026-11-30.md`).
- **`publish::biblePptx(lib, view, subtitle)`** writes a .pptx with no template:
  - **The package:** `[Content_Types].xml`, the root rels, `docProps/core.xml`, `ppt/presentation.xml` (16:9,
    12192000×6858000 EMU), one slide master, one blank layout, a theme with the NorthRay colours (Georgia / Segoe
    UI), then one slide and its rels per page, with pictures in `ppt/media` (PNG and JPEG, by their headers through
    `imageInfo`). It's zipped by the publish `Zip`.
  - **The slides:**
    - A title slide on the night colour.
    - A divider for each kind with entries, with a band in the kind's colour.
    - An entry slide: a top band in the entry's colour (else its kind's), the picture fitted into 4.6×5.8 in (or
      the initials on a disc), then kind, name, how it's said, other names, the summary (cut at about 420
      characters) and up to seven details as bullets.
- **Follows Show as of:** the entries come from `bible::View`, so the deck is as of the shown book and leaves out
  anything revealed later.
- **App:** "Export as PowerPoint…" in the bible's panel (Import & export group), `exportBiblePptx` in
  `studio_paste.cpp`.
- **Tested:**
  - `testBiblePptx` checks the slide count and the zip.
  - The deck reads in python-pptx (shapes and pictures) and converts in LibreOffice Impress.
  - In Wine, the demo bible was exported from the panel and the file was converted and looked at (12 slides).
  - **Needs:** opening in PowerPoint itself on Windows.

## 0.136.0: book versions of bible pages (suite 0.224.0, 30 Nov 2026)

The director's request of 30 Nov, 19:03 (`claude/studio-book-sections-signs-pptx-answers-2026-11-30.md`): both kinds
of version (from a book on, only in a book), plus all three extras (Details lines, a page's timeline, export as of a
book).

- **Model.** `Entry::Version {part, book, only, replaces, text}` is kept in the entry's page JSON (`versions`).
  `mergeEntries` keeps both entries' versions, and `clearEntryText` clears them.
- **`studio/asof.hpp`.**
  - **`partIn`** applies the versions in reading order: at one book, "from" comes before "only". Replaces swaps the
    text, and Adds appends a paragraph. Details merge by label (`merge::nameKey`): Replaces sets the line's value,
    Adds appends "; value", and a new label is added at the end.
  - **`entryIn`** resolves the summary, details and sections (including sections that exist only as versions). It
    drops facts revealed in a later book (`revealed` keys) and book notes for later books, and clears `versions`.
  - **`timeline`** gives each book's text and whether it changed there.
- **Bible view.** `bible::Options::asOf` (or a reader's guide's `upTo`) makes `View` hold resolved copies in a deque
  (`View` is now non-copyable). The website, PDF and other uses of `View::entries()` see the page as of that book.
- **Markdown.** Versions are written after their part's text as `#### Book N: Title` or `#### Only in book N:
  Title`, with `Adds:` or `Replaces:` first (on its own line for details, or for text of more than one line).
  - `readPage` reads a `####` under Summary, Details or a Section as a version when it matches `[only in |from ]book
    N[: title]`. Any other `####` is a book note, as before.
  - `importExact` finds the book by title, else by number. A book that isn't there is reported as unread.
  - `MarkdownOptions::asOf` writes the bible as of a book (resolved, no versions, no entries revealed later).
- **App.**
  - `wb_.asOf` is set by `asOfChoice()`, in the bible's panel and the entry panel's "Book by book" group.
  - When as of a book, the entry page draws `entryIn`'s copy with a band at the top. `editable` draws without its hit
    area, so the page is read only.
  - In All books, `versionsUnder(part)` draws each version under its part: its book, From then on / Only that book,
    Adds / Replaces, Remove, and its text (field `FVersion`, inline key `ver:<i>`, `wb_.version`).
  - "A version for a book" (a part, then a book) adds an empty version and starts writing it.
  - **Through the books** (`wb_.timelineOf`) draws a row of book cards per part, marking the books where it changes.
  - Cards show `summaryShown`. Writing's name cards (`sendView`) use `entryIn` with the book being written.
  - Export as Markdown asks for all books or one book when the world has two or more. Share the bible follows
    `wb_.asOf` unless it's a reader's guide.
- **Not done.** Ordinary pasted pages (not the export format) don't read version headings yet.
- **Tested:**
  - `studiocore_tests` now has 3,319 checks (`testBookVersions`). They cover from and only, adds and replaces, details
    merging, later spoilers, the timeline, the bible view as of a book, the Markdown round trip, a hand-written
    version found by number, and an export as of book 1.
  - In Wine, a page with versions was imported on the demo bible. The page showed each version under its part,
    "Show as of" Book 2 showed it as it stands there (read only), and "Through the books" drew the cards.
  - **Needs Windows:** typing in a version's text, and name cards in Writing.

## 0.135.0: less text on the page (suite 0.223.0, 30 Nov 2026)

Release 4 of the five from the director's request of 30 Nov (`claude/studio-panel-visual-import-answers-2026-11-30.md`).
- **`StudioApp::helpText(id, full, rect, font)`** draws a help paragraph's first sentence (up to ". ", "? " or "! ")
  and a 16 px "?" disc after it. The disc's tooltip holds the whole text, and clicking it (or Enter) toggles the
  whole text in place, kept per id in `helpOpen_`. A paragraph of one sentence is drawn as it is.
  - All 26 `gfx_.text` calls drawing a literal help paragraph over 110 characters in `Font::Small`/`inkMuted` were
    converted. Their ids are `<file><line>`.
  - Composed help strings are left as they were.
- **`pageTabs`:** a tab with no dot draws an icon, either its own or one looked up by name (`tabIcon`, a table of the
  Library, book page, Planning, Review, calendar and bible tabs, falling back to `cjui::iconFor`). The chosen tab's
  icon is in the accent.
- **Empty pages:** `emptyState` with no button (an empty label) is used for fonts, relationships, board pictures,
  language words, Review's snapshots and comments.
- **`chipFlow(items, x, y, w)`:** words as wrapped chips, used for the built-in relationships (each pair "X / Y") and
  fonts.
- **Not done in this release:** pictures in place of the remaining lists (the Library's lists, Review's tables).
  These are candidates for later passes.
- **Tested in Wine** at 1366×768 (light) and 1920×1080 (dark, interface size 150%) on the book page, Planning,
  Fonts, Relationships and Review (Snapshots, Comments, Revision).
  - Wine's fonts show some arrows as boxes, so the chips use " / ".
  - **Needs Windows:** the ? disc's look with Segoe UI, and keyboard focus on it.

## 0.134.0: the one import for plans (suite 0.222.0, 30 Nov 2026)

The last of the four kinds the director named for this round (bible pages 0.132; languages and calendars 0.133).

- **`plan::PlanMerge`** (`on`, `keep`, `into`), passed through `importPlanning` to `importOutline`. When `on`:
  - **Fields.** A field the item gives replaces the node's; a blank synopsis, viewpoint, target, place, cast, notes,
    threads, beats or when/time stays. Threads and beats are reset only on nodes whose item lists them.
  - **Nothing moved or removed.** There's no reordering, no trashing of what the plan lacks, no removal of unlisted
    threads, and no clearing of the book's structure when there's no `Book structure:` line.
  - **New nodes.** A new part, chapter or scene goes after the plan's previous one of its kind
    (`createNode(..., afterId)`), in that one's parent when the plan names none. A plan of bare chapters for a book in
    parts therefore puts new chapters in the right part.
  - **`keep[i] == false`.** A match stays as it is but still holds the scenes after it. A new item is left out with
    everything ranked below it.
  - **`into[i]`.** The item goes onto that node, which takes the plan's title (a rename).
- **`plan::reviewPlan`** runs the same `PlanMatcher` dry, in item order, giving each item an action: New, InNew (a
  scene of a new chapter), Replace, InText, NoRoom or Rename. Renames are New parts or chapters whose synopsis has at
  least six words and a `merge::similarity` of 0.5 or more with an unmatched node's synopsis. Edited since compares
  `ManuscriptNode::modified` (which writing changes too) with the export date.
- **`plan::splitPlan`** is the outline / structures / threads / set-ups split, taken out of `importPlanning` so the
  review reads the same outline.
- **App** (`studio_plot.cpp` `importPlanText`):
  - The review comes first, and the goal, checklist and set-ups question is appended to its summary.
  - **Import** passes `pm`, and its result note says nothing was reordered or trashed and lists the renames.
  - **Advanced…** runs the old question and the old replace-the-plan import.
  - **Export** prepends `Exported: <date> UTC` (`parseOutline` ignores text before the first part or chapter).
- **Tested:**
  - `studiocore_tests` now has 3,294 checks (`testImportReviewPlans`): replace, new, scene of a new chapter, rename,
    an unticked new chapter, no trash, threads kept, and a new chapter going into its part.
  - In Wine at 1366×768, a three-chapter plan was pasted into the demo book. The review showed Replaces, New and
    Renamed? (100%).
  - After Import:
    - "A Light at Sea" became chapter 3 in Part One.
    - "The Ferry to Saltmarket" was renamed "The Ferry Out".
    - Nothing was trashed, and the board went from 7 chapters to 8.

## 0.133.0: the one import for languages and calendars (suite 0.221.0, 30 Nov 2026)

The same import as 0.132's bible pages, for languages and a world's calendar. Plans come next.

- **Languages** (`studio_languages.cpp` `importLanguages`, studiocore `conlang`):
  - **Matching.** Each language in the file is matched to one of the bible's by name (`merge::nameKey`). If none
    matches, it's matched to the untaken language whose spellings overlap most, at a `wordLikeness` of 0.5 or more,
    and offered as a rename.
  - **Replacing.** `replaceParts` keeps the id, name and parent, and replaces only the parts the file has. Words are
    replaced by spelling, ignoring case. New words are added, and nothing is removed.
  - **Review.** A `reviewBox` row per language: New, Replaces (new and changed word counts, and the first other change
    from `differences`), or Renamed? (ticked: rename; unticked: add as new).
  - **Edited since.** `Language::modified` is written to the library's JSON. `saveConlangs` stamps a language whenever
    it differs from what was stored. A language marks as edited when it was modified more than a minute after the
    export date, or the file has no date.
  - **Advanced…** is the older add-to or replace choice.
  - **Export dates.** `.nrlang` files get `"exported"`, and Markdown gets an `Exported:` line in its head, which the
    reader ignores. CSV has no date.
- **Calendars** (`studio_calendar.cpp` `importCalendarText`, studiocore `calendar`):
  - **Parts.** `parts(before, after, withStructure, defaults)` lists whole parts (months and leap years, the week, how
    dates are written, hours, the name) only when the file has its own months. Named things (eras, moons, seasons,
    holidays, times of day) are compared by their text form in their own calendar's months, matched by name and by
    which of that name.
  - **Applying.** `applyParts` puts the ticked parts into the world's calendar, remapping months by name (holidays,
    seasons, and moons' anchors, pauses and eclipses). Anything in a month the calendar lacks is skipped and listed.
  - **Files without months.** These are read after the world's own `Months:` block. `defaults` (that block read alone)
    hides the things the reader fills in by itself, such as its standard times of day.
  - **Edited since.** `saveScopeCalendar` writes `<key>.modified` when the calendar changes. Export writes
    `toTextDated`, and the reader skips an `Exported:` line.
  - **Advanced…** still replaces the whole calendar, and is offered only for a file with months.
- `tools/wine-survey.py --steps`: clicks, typing, keys, waits and mid-way screenshots (`shot:name`), split by `|`.
  That's how the file dialogs were driven.
- **Tested:**
  - `studiocore_tests` now has 3,278 checks (`testImportReviewLanguagesCalendars`).
  - **Wine, calendar:** Gregorian started, then a file with only two holidays imported. The review listed just the
    two as New.
  - **Wine, languages:**
    - A CSV word list imported as a New language.
    - A Markdown file dated 2020 with three of its four words in common was then offered as "Rename tongue to Sea
      Tongue", marked as edited since.
    - After import: `aru` became tide, `dun` stayed, `eno` was added, and the panel showed the new name.
  - **In Wine, a click on the main window right after a cjui box closes only activates the window.** Check this on
    Windows.

## 0.132.0: one import for bible pages that adds or replaces (suite 0.220.0, 30 Nov 2026)

The director's request of 30 Nov ("One import that adds or replaces") and answers: `claude/studio-sounds-import-answers-2026-11-30.md`.
Bible pages are done in this release; plans, calendars and languages follow.

- **`studio/importmerge.hpp`** (new, studiocore): `stamp`, `exportedLine` and `exportedAt` (the date written into an
  export and read back from its first 40 lines, "Exported: 2026-11-30 17:42 UTC" or "exported 2026-11-30"),
  `similarity` (shared words of three letters or more over all of them, case ignored), `wordCount` and `nameKey`
  (the comparison `Library::findEntryNamed` already used, now public).
- **`paste::reviewPages`**: one `PageReview` per page: New, Replace, Rename or Heading. It matches by the page's name on
  an entry's name, then on an entry's other names, then the page's own other names and Formerly lines. The page's
  kind comes first, and a name two entries share isn't a match. Each entry is matched once. Edited since means
  `Entry::modified` is more than a minute after the export date, or the file has no date. Rename candidates are New
  pages with six or more words, paired with an untaken entry of their kind at a likeness of at least 0.5, best pairs
  first.
- **`paste::applyReview`**: drops unticked pages and kind headings, and sets `Batch::into` on replaces and ticked
  renames (an unticked rename is added as new). `keepName` is set on replaces, so an entry found by another name or in
  other capitals keeps its name, and the page's name joins its other names. Both `importExact` and the ordinary page
  import honour `into` and `keepName`. Renames are listed in `Import::renamed`; capitals-only matches aren't.
- **`cjui::reviewBox`** (shared): the cjui dialog's rows mode. Each row has a tick, a tag, a label, a detail line and a
  warning colour, and says what ticked and unticked mean. Click or Space toggles, and Up and Down move.
- **`StudioApp::importPagesText`**: the review first, with Import, Advanced… and Cancel. Advanced… is the old flow
  unchanged (Update, Replace all their text, and the loss list from `previewImport`). Pages asking to remove or merge
  are shown unticked and are left out unless ticked. The same backup, `wb_.importUndo` and summary as before.
- **Bible Markdown export**: the header line now ends "format 1, Exported: <date> UTC." (`MarkdownOptions::exportedAt`, 0 =
  now). `isMarkdownExport` only compares the start, so older files still read.
- `tools/wine-survey.py`: `--clip <file>` puts a file on the clipboard (xclip) before the app opens, and `--keys`
  presses keys after the clicks. That's how the review was checked: paste on the cards, then Enter.
- Tested: `studiocore_tests` has 3,258 checks (`testImportReview0132`: dates, likeness, matching by another name
  and capitals, renames, no date, an old date, partial pages, unticked renames added as new, and an export round trip
  with a renamed entry). In Wine at 1366×768, four pages were pasted on the bible cards. The review showed Replaces
  ×2, Renamed? and New, and Import gave the expected cards (Harrow Point renamed Harrow Light, Saltmarket kept its
  summary and gained Population). Needs a real Windows PC: the review box's look with Segoe UI, and the symbols in
  the result box (Wine's fonts show boxes).

## 0.131.0: the side panel on every page; recorded typing sounds (suite 0.219.0, 30 Nov 2026)

The director's answers: `claude/studio-panel-visual-import-answers-2026-11-30.md` (release 3 of 5) and `claude/studio-sounds-import-answers-2026-11-30.md` (sounds).

**The panel everywhere.**
- Pages register their tools while drawing: `menuButton` with a label ending in "tools" stores the item builder in `pageToolGroups_` (and `pageTools_`) instead of drawing a button when `toolsInPanel()` (Settings › Show tools as › A side panel, the default; `toolsAsMenus` keeps the buttons); `workspaceHeader` does the same with its tools. `drawFrame` clears them first, draws the page, then the card.
- `toolsCard(r, key, ownLabel, drawOwn, extra)`: the page's own card and Tools as a segmented pair (`cardTab_[key]`), or the tools alone; the groups in order, each headed by its menu's name when there are several (a calendar's tools, then the bible's). Its scroll is `toolsScroll_`, taken by `onWheel` first while `toolsShown_`.
- Wired in: Library (every place but Settings and From GitHub; a world's, series' or picture's details as the own tab), Writing (`writingPanel`, default on; tabs Details | Tools mirror `writingDetails`; the cross folds it; F4 and Details bring it back), Planning (the plan's tools, with the selected card's tiles first; details as the own tab, switched to when they appear; the corkboard's pop-over stays), Worldbuilding (cards page; tool pages with the strip, their card as the own tab), Review (goal, snapshot), Typesetting (design), Preview (reader), Publishing (edition, submission; the cover designer keeps its own panel).
- `toolBarOn` is always false: the rows of tools (0.100) are gone, and `withBarItem` no longer adds Show the toolbar. Typesetting's Design and Preview's Reader's settings toggles show only with menus.

**Recorded typing sounds.**
- `tools/build-sounds.py <packs>` (numpy; ffmpeg for Ogg) cuts each recording into single presses by onset, takes off DC and rumble (a 70 Hz high-pass), trims the tail into the noise floor, fades out and levels each to −6 dB, then sorts a set's presses by spectral centroid, energy under 400 Hz and length: the deepest and longest to Space and Enter (pitched to 0.92–0.95), the sharpest to Backspace, the rest to ordinary keys. It writes `web/sounds/<set>/<kind>-NN.wav` (16-bit mono, 44.1 kHz) and `sounds.json`.
- Sources, each licence read in the files, not only on the page:
  - Soft: 32 presses from Keyboard Soundpack #1 (unicaegames, CC0).
  - Mechanical: 17 presses from eklee and qubodup's key presses (CC BY 3.0: the zip's name says cc0, its licence file says CC BY 3.0, which is followed) and looneybits' "Mechanical keyboard sound" (CC BY 3.0).
  - Typewriter: 16 strikes from Cassie-OrbitGames' "Typewriter sounds" (CC0).
  - About about 1 MB in all. Credits in Settings › About, `CREDITS.md` and `licenses/typing-sounds.txt`.
- `sounds.js`: `SETS` soft, mechanical and typewriter; `setName` maps the old made-in-code sets (keyboard → mechanical, laptop and pencil → soft). `prepare(set)` fetches and decodes a set's files as soon as it's chosen or the view is applied, so the first press plays at once. `play` picks a recording at random (Enter falls back to letters where a kind is missing), pitch ±4%, level ±15%. The typewriter's bell and carriage return stay made in code (`render`, `MADE`). Options: `soundBell`, `soundReturn` (without it, Enter is a strike) and `soundFocusOff` (Aa: Quiet in Focus mode). The keyboard, laptop and pencil synthesis is gone.
- Settings › Writing offers Off, Soft, Mechanical and Typewriter.

**Tested:**
- `npm test` 44 of 44. The sounds test reads every recorded file's WAV header and samples: mono 44.1 kHz, under 0.4 s, audible, unclipped, ending in silence, at least 8 letters and 2 of each other kind. The made-in-code bell and return are checked, and so is the mapping of old set names.
- `editor-sounds-check.cjs` in Chromium (a stand-in AudioContext that records each sound started): 10 checks (adds bell and return off, quiet in Focus mode, an old set playing the mechanical recordings).
- The Wine survey at 1366×768 and 1920×1080: every page with its panel (Library, book page, world card's two tabs, bible and its tool pages, Planning with the corkboard, Writing's Details | Tools, every Review section, Typesetting's Design | Tools, Preview, Publishing's Edition and Submission).
- Demo recordings of the three sets were rendered from the same files for the director. They haven't been heard through WebView2 on Windows; the latency is the browser's.

## 0.130.0: the side panel on bible pages (suite 0.218.0, 30 Nov 2026)

The director's answers: `claude/studio-panel-visual-import-answers-2026-11-30.md` (release 2 of 5).

- **ToolItem choices.** `kind 3` with `value`, `options`, `current`, `pick(i)`, and optional `optionIcons`, `optionColours` and a chip colour. `showTools` makes one a submenu ("Kind: Character" › each kind, the current ticked), so menus keep working. `withIcon` sets a tool's icon.
- **Turning an asking function into a choice.** Functions that built a list and called `popupAt` now call `choose(items, checked, pick)`. `choiceFrom(label, value, run)` runs one with `capture_` set: `choose` records the options and the current one and returns -1, so nothing changes, then the item's `pick(i)` runs it again with the index. `entryKindChoice`, `entryKindOfChoice` and `entryFacetChoice` work this way. Called with no pick (from the page's kind and facet chips), they still ask with a menu at the pointer.
- **drawInspector(r, id, title, items, scroll, content)** (`studio_inspector.cpp`): headings in small capitals; within each group, choices first (a row with the icon and name, the value as a chip at the right in the chip's colour, a chevron; click opens the options under it as wrapping chips with their icon or swatch, the current one filled; `inspectorOpen_` holds the open one), then actions as tiles, three across (two under 270 px), each an icon (the tool's, else `iconFor` its words) over up to three lines of its words; Move to Trash and Remove… in the warning colour. Menus (a ToolItem with `sub`) show as choices whose options are their items (the ticked one current). Scrolls with the wheel through `wb_.panelScroll`.
- **The entry page.** `drawFrame`'s Worldbuilding branch gives an open entry a `kPanelW + 10` card at the right (36% at most), or under the page below `kMinCardPageW`; the page loses its ⋯ and Add a section buttons. `entryTools` now: What it is (Kind with each kind's icon and colour, kind of creature, each facet); How it looks (its icon shows, scene break mark, Symbol, Colour, chapter header picture); On the page (Add a section from `addSectionTools()`, other names, how it's said, the picture, spoilers); Pages from elsewhere; Move to Trash. `openEntry` resets the panel's scroll and open chip.
- **Tested:** in Wine at 1366×768 and 1920×1080 dark: the panel beside a character and a place; Kind opened (each kind as a chip with its icon) and Creature picked, which changed the entry and its panel (A kind of, no gender rows). The survey can now click before its screenshot (`--click x,y;…`).

## 0.129.0: back to exactly where you were; the Wine survey (suite 0.217.0, 30 Nov 2026)

The director's answers: `claude/studio-panel-visual-import-answers-2026-11-30.md` (release 1 of 5).

- **The place.** `placeNow()` → JSON: `ws` (the Workspace number) and what's open in it. Writing: book, node. Planning: book, view, node, page. Review: book, section. Typesetting, Preview: book. Publishing: book, `submission`. Worldbuilding: world, book, kind, entry, and `page` (checks, glossary, languages, calendar, relations, fonts, share, names, family with `familyRoot`, map with `map`). Library: view, id. Kept as `settings.json` `lastPlace`, written by `rememberPlace()` on close and every 30 s from the tick timer when it changed. `lastBook` now keeps the last book worked on from any workspace (it was cleared when you left from a world's page).
- **Restoring.** `restorePlace()` goes through the same calls a click would (`openWriting`, `openPlanning` + `openPlanPage`, `openReview(book, section)`, `openSubmission`, `openWorldbuilding` + `openEntry` / `openCalendar` / `openFamilyTree`…), each checked against the library (a deleted book or entry falls back). Without a place: the chapter in Writing, else the last book's page.
- **The window.** `settings.json` `window` {x, y, w, h, maximized} from `GetWindowPlacement` on close; on start the normal rectangle is applied when it's on a monitor (`MonitorFromRect`), and a maximised window opens maximised.
- **Fixes from the survey.** Review's head lists all eleven sections as tabs (`pageTabs` puts the rest under More; before, six were reachable only through the search box). `viewerHead` keeps the title and note and `viewerHeadNote(right)` draws them once the head's buttons are placed, clipped to the room left of them (Preview's chapter line ran under Back and Next at 1366 px).
- **The survey.** `tools/wine-survey.py` makes a Wine prefix per display, the demo library, `settings.json` with a `lastPlace` per stop and the interface size in `interface.ini`, starts the app in a Wine virtual desktop (`explorer /desktop=…`, so maximising works as on Windows) on Xvfb, and saves a PNG per stop (39 stops: Library views, Settings, Writing, Planning's four views and a chapter page, the bible's cards, a character, a place and its pages, every Review section, Typesetting, Preview, Publishing, Submission). Wine runs with `env -i`: this container's malloc settings crash it on start. Run at 1366×768, 1920×1080, dark, and 1920×1080 at 150%. Wine shows Kishōtenketsu's ō as a box (its fonts), and WebView2 pages as their notes.
- **Tested:** studiocore 3,218 checks; the survey's four runs, each stop landing on the page asked for (which also checks the restoring).

## 0.128.0: typing sounds (suite 0.216.0, 30 Nov 2026)

The director's answers: `claude/studio-dictionary-names-sounds-answers-2026-11-30.md` (typing sounds 1–10).

- **Made in code.** `editor/src/sounds.js` `render(set, kind, take, rate)` builds each sound's samples from seeded noise (RBJ biquads) and decaying sines; nothing is recorded or generated by AI. Sets: `keyboard` (a switch click and a falling thock; Space and Enter deeper, with a stabiliser rattle), `typewriter` (a typebar's hard transient, a short inharmonic ring and a thud; Space a lighter step; Enter the return: nine ratchet clicks, the carriage's slide and the stop, 0.62 s; `bell`: 2.38 kHz with inharmonic partials over 1.6 s), `laptop` (low-passed, short), `pencil` (grainy band-passed noise with the stroke's wobble; Space a lift tick; Backspace an eraser's back-and-forth). Four takes per sound; each play varies pitch ±4% and level ±15%. A peak ceiling of 0.95 and a 4 ms fade end every sound.
- **Playing.** One lazily made `AudioContext` (`latencyHint: "interactive"`), buffers cached per take, a gain of volume² (closer to how loudness is heard). Any audio error is swallowed: typing never depends on it.
- **When.** ProseMirror's `keydown` on the writing page only. `kindOf(e)`: one character is a letter, Space, Enter, Backspace or Delete; nothing with Ctrl, Alt or Meta, and no arrows or other keys. No sound for `e.repeat`, composition, a read-only chapter, or when `document.hidden` or `!document.hasFocus()`. The typewriter's bell: after a letter, if the caret's right edge is within the last 8% of the text's width and that line hasn't rung yet (by its top); Enter resets it.
- **Settings.** `sound` (`off` by default, or a set) and `soundVolume` (0.6) in the writing view settings, kept by the app on this PC. Aa has a Typing sounds row (choosing a set plays a short sample) and a Volume slider (disabled while off). Settings gains a WRITING section with the same two controls, writing into `settings_.writingView` and sending the view to the editor.
- **Tested:** `npm test` 44 of 44 (new `sounds.test.mjs`: all 4 sets × 5 sounds × 4 takes are audible, unclipped, finite and end in silence; takes differ and are repeatable; the return and the bell are long; key mapping). `node tools/editor-sounds-check.cjs <folder>` in Chromium with a stand-in AudioContext: 7 checks (off silent; one sound per key; shortcuts and arrows silent; a held key once; the bell twice over 165 characters; Enter is the return; no bell for the laptop). Demo recordings of each set were rendered from the same code for the director to hear. Not heard through WebView2 on Windows yet; the Settings section is cross-compiled, not run.

## 0.127.0: bible names in colour (suite 0.215.0, 30 Nov 2026)

The director's answers: `claude/studio-dictionary-names-sounds-answers-2026-11-30.md` (bible names 1–10).

- **What shows.** Name decorations keep their `wl` class, `data-entry` and kind class (hover card, Ctrl+click), and add `wl-col wlc-<n>` (n = the entry's index in the names message). The dotted underline is gone; hovering tints the name's background.
- **Colours.** The app already sends `icon.colour` per entry (`iconJson`: the entry's colour, or its lane or kind colour when automatic). Without one, the kind's `--k` from editor.css is read through a hidden probe. `colour.js` `readableOn(rgb, bg)` returns the colour unchanged when it reaches 4.5:1 on the page's background (read from the computed style above `.ProseMirror`), else steps its HSL lightness towards black (light pages) or white (dark pages) until it does, keeping hue and saturation. The rules go in a constructed stylesheet (`document.adoptedStyleSheets`; CSSOM, so the page's CSP allows it), rewritten on names, theme and paper changes; the decorations don't change.
- **Shared names.** A name with several entries gets `wl-shared wl-col`: a neutral grey (also made readable) with a dotted underline. A surname alone shared only as a surname (`nameSurnames`: the last real word of each character's main name) isn't decorated at all. Only the main name is split into parts (`nameParts`); other names match whole.
- **Settings.** `nameColour` (default on) and `nameKindsOff` (kind labels) in the writing view settings, saved by the app as before. Aa gains "Colour bible names" and `#vm-kinds`, a switch per kind in this bible, greyed while colour or linking is off. `syncViewMenu` now only sets named checkboxes.
- **Hints.** Hint and spelling underlines are `text-decoration` on their own spans, so they still show on coloured names.
- **Also fixed:** Aa's spelling note said "Windows' own spelling dictionaries"; it now describes the Studio's own.
- **Tested:** `npm test` 41 of 41 (new `colour.test.mjs`: 8 colours on light and dark reach 4.5:1 with their hue kept; a readable colour is unchanged). `node tools/editor-names-check.cjs <folder>` runs the real editor in Chromium with demo-world entries: 19 checks (pale yellow darkened; first name and unshared surname coloured; shared surname plain; other names whole; kind colour when none is sent; shared name grey and dotted; no other underlines; 4.5:1 on light, dark and warm night paper; Places switched off; Aa's switches; colour off). Not run inside WebView2 on Windows.

## 0.126.0: a size-70 British-first dictionary (suite 0.214.0, 30 Nov 2026)

The director's answers: `claude/studio-dictionary-names-sounds-answers-2026-11-30.md` (dictionary 1–10).

- **Source.** `tools/build-dictionaries.py <ESDB checkout> [70]` reads the English Speller Database's data files as text (`data/scowl-pre.txt`, `basic`, `extra`, `signature`; lemmas in `exclude` are dropped, so calender and irregardless stay out). It doesn't run the database's own scripts. Built from en-wl/wordlist commit f7f278c (28 Nov 2026).
- **Rules.** A line's size is the smallest of its sizes that isn't for another region ("60 US [town]" counts only for American). British keeps spellings B, Z and unmarked; American A and unmarked; variant levels up to 5 (`~`). Derived forms marked `!` (nearly non-existent) or `~` (inapplicable) are left out, and possessives (the checker takes 's off itself), multi-word entries and abbreviations with dots too. `offensive-1/2` and `vulgar-1` words are accepted but never suggested (`/!`, the .aff's NOSUGGEST).
- **Output.** `web/dict/en-GB.dic` (153,996 SCOWL forms plus the lists, 154,174 lines) and `en-US.dic` (151,133), one word a line without affix flags; the .aff files and the ordinal-number lines are kept. nspell loads the British list in about 120 ms. `en-GB.alt.json` (1,357 American → British forms) and `en-US.alt.json` (4,354 British → American, including -ise forms), paired line by line within a group (color/colour, colors/colours). `en-common.txt`: 65,676 lower-case forms of size 50 or less.
- **NorthRay's lists** (`tools/dict-extra/`): `gb-*.txt` British only (Scots, British informal), `common-*.txt` both (archaic, fantasy and medieval, science fiction, historical and nautical, horror and mythology, names and places, modern). Whitespace-separated forms in full, `#` comments.
- **spell.js.** Loads the alt map and the common list with the dictionary. A word in the alt map isn't in this English's list, so it's misspelt; its card says it's the other English's spelling and names this one, which is the first suggestion (in the word's capitals). Suggestion scores take 0.5 off for everyday words and add 0.25 for capitalised ones (names), so "Skelington" gives Skeleton, not Sherrington.
- **Tested:** editor `npm test` 40 of 40, including a new test (Scots, genre, names, modern words, -ize and -ise, American spellings flagged with the British first, calender kept out). Not run inside WebView2 on Windows.
- **Licences:** `licenses/dictionary-en-GB-LICENSE.txt` and `-en-US-` now hold the ESDB notice in full (it covers the AU and affix notices too).

## 0.125.1: examples from the demo world (suite 0.213.0, 30 Nov 2026)

- **Rule (the director, 30 Nov):** examples in the user manual, this manual and the app's own hints, templates and placeholders come from the invented Lantern Coast world of `studio_seed_demo` (Isla Merrow, Tomas Reed, Harrow Point, Saltmarket, the Coast Reckoning calendar with Saltfrost and the eras FL and SL) or are generic. Never from a user's library.
- Changed user-facing strings: the "try 3 … 1204" flashes (`studio_app.cpp`, `studio_headers.cpp`), the era hint in `studio_calendar.cpp`, the timeline's fallback example in `studio_plot.cpp`, the two calendar import warnings in `calendar.cpp`, the pasted-page title example in `studio_paste.cpp`, and Capture's tag prompt.
- The user guide (Claude Doc): about forty examples swapped for the demo world, including the calendar, language, plan, bible-page and Markdown samples.
- Not changed: code comments and test data that use older example names. They aren't shown to anyone; replace them when the code around them is touched.
- Tested: `studiocore_tests` 3,218 checks pass, `ctest` 7 of 7, editor `npm test` 39; Writing Studio and Capture cross-compile. The strings were not looked at on Windows.

## 0.125.0: name ideas (suite 0.212.0, 30 Nov 2026)

- **`studio/namegen.hpp`** (`namegen.cpp`):
  - `fromLanguage` (the phono generator plus compounds and endings, interleaved: a compound every 4th for people and every 2nd for places), `fromNames` (an order-2 character Markov chain over the lower-cased single words of the names), `languageCanMakeNames`, and `capitalised` (ASCII, Latin-1 and Latin Extended-A).
  - A `Picker` drops anything taken, repeated or outside the start and end letters.
- **App** (`studio_world.cpp`):
  - `wb_.namesPage`, `openNames` (the first language that can make names), `drawNames` (source menu; People/Places; Short/Medium/Long; letters; More ideas bumps the seed; cards; KEPT FOR LATER).
  - `ideaMenu` makes a character or place, keeps or unkeeps a name, or copies it.
- **Testing:** `testNameIdeas125`. 3,218 checks pass. The Windows build compiles; not seen on Windows.

## 0.124.0: whole languages in and out (suite 0.211.0, 30 Nov 2026)

- **`conlang::Language::parentName` / `recordingData`** are file-only fields (never in settings). `exportJson` writes them via `fileExtras` (version 2 when present); `importFile` reads them (base64 via `sync::base64Decode`, up to 8 MB a recording) and keeps languages with sounds but no words.
- **`conlang_text.cpp`:** `exportMarkdown`, `isLanguageMarkdown` (the first line `# Language:`), `readLanguageMarkdown` (sniffed by `importFile` before the text-list readers) and `differences`. Escapes: `\|`, `\;`, `\\`, `\n`. Tables are written with Id, Part of speech, Rows, Columns and one line per row.
- **App** (`studio_languages.cpp`):
  - Import stores recordings as blobs, links parents by name, and offers Replace for the selected language (the preview from `differences`; Undo restores the setting).
  - Export offers .nrlang (with recordings), CSV and Markdown, and fills in the parent's name.
- **Testing:** `testLanguageFiles124` covers the Markdown round trip (equality of every field, with escapes), .nrlang with recordings and parent, sounds-only, and the differences. 3,169 checks pass. The Windows build compiles; not seen on Windows.

## 0.123.0: designs as files, calendar import preview (suite 0.210.0, 30 Nov 2026)

- **`studio/designtext.hpp`** (`designtext.cpp`): a table of fields, each with a label, a writer and a reader.
  - It covers trim (id or label, or A4), typeface (by family name or id), size, line spacing, margins ("top … in, bottom …"), indent, the yes/no flags, chapter openings, chapter sink, the scene break (quoted), viewpoint icons, chapter dates, and the `dates::Format` style, pattern, era, era place, era separator (quoted), time, the three part looks, alignment, position and scene dates.
  - `readDesignText` applies the lines it understands over a base, and computes `changes` by writing every field of the base and the result.
- **`cal::differences(before, after)`:** months (with lengths), weekdays, leap rule count, eras, moons, seasons, holidays, day length, times of day, else a catch-all from `toText`. Used by `importCalendarText` before `startCalendar` (which already offered Undo).
- **App:** `exportDesignText` and `importDesignText` (`studio_typeset.cpp`). Undo restores the `typeset:` and `dates:` settings and reloads Typesetting.
- **Testing:** `testDesignsCalendars123`. 3,161 checks pass. The Windows build compiles; not seen on Windows.

## 0.122.0: plan Undo, break marks in the bible, synopsis and comments as files (suite 0.209.0, 30 Nov 2026)

- **`Library::planState` / `restorePlanState`** (`planstate.cpp`):
  - A snapshot holds the book record, every node of the book with its content, the memberships of every series the book is in, every setting whose key contains the book's or one of its nodes' ids, and given keys (the structures scope).
  - Restoring leaves series joined since, deletes settings made since and nodes made since, writes the nodes back parents first, and puts back the content, book and memberships. It then calls `load()` and recounts the book's words.
  - The app takes one before every Import planning. Undo runs `plan::undoExtras` (the comments), then the restore.
- **Bible Markdown** (`bible_markdown.cpp`): `Scene break mark:` and `Scene break mark picture:` (an exported picture path) after `Symbol:`. On import a picture mark stays when the file names none. The preview's `other` change now also compares symbol, break mark and colour.
- **`submission::documentMarkdown` / `documentAsMarkdown` / `importDocument`:**
  - It reads `import::readDocx` or `readText` (Markdown unless .txt) and merges the sections. A first heading that only names the document is dropped.
  - It saves with `restoreNodeText` (the old text becomes a version) and returns `before` for Undo.
- **`review::commentsText` / `importCommentsText` / `undoCommentsImport`** (`comments_text.cpp`): chapters are matched with `wordreturn::titlesMatch`; plants are excluded; duplicates are found by squeezed body and quote.
- **`review::markWords`:** `markQuote`, then the same words found case-insensitively in the plain text. Plan set-ups and text comments use it.
- **App:**
  - `askOpenPath` and the imports in `studio_submission.cpp`.
  - Review tools entries; Submission page links (Import a file…, Save as Markdown…).
- **Testing:** `testPlanUndo122`, `testBreakMarkExport122` and `testTextIo122` (including a Word file of the synopsis read back as the query letter). 3,151 checks pass. The Windows build compiles; not seen on Windows.

## 0.121.0: goals, revision checklist and set-ups in the plan (suite 0.208.0, 30 Nov 2026)

- **`studio/planning.hpp`:**
  - `ExtrasImport` and `ExtrasUndo`.
  - `withoutSetups(text)`, which `planFit`, the app's outline check and `importPlanning`'s splitter (a new `Setups` part, whose `Chapter:` lines stay with it) all use.
  - `importExtras(lib, book, text, out, dryRun, undo)`:
    - reads the header (`Goal:`, `Finish by:`, `Revision checklist:`, up to the first part or chapter);
    - reads each chapter's `Revision done:` (now an `OutlineItem` field, so it isn't read as synopsis);
    - reads set-up blocks, placed with `review::markQuote` in the chapter matched by title, `plainPunctuation` or `matchKey`, and its scene pages.
  - Comment bodies follow 0.117: "Set-up: name" and "Pays off: name". Marks go to `plants:<book>`.
  - `undoExtras` removes the comments, restores the marked chapters' text and the settings (`plan:`, `revision:list:`, `revision:ticks:`, `plants:`).
  - `setupsText`; and `outlineText` writes the header lines (`extrasHeaderText`) and `Revision done:` (`revisionDoneLine`). The checklist line is written when the list is the book's own or any chapter has ticks.
  - `importPlanning` runs `importExtras` after the outline and threads, into `PlanningImport::extras` and `undo`.
- **App** (`studio_plot.cpp`):
  - The import question adds the dry run's changes, and asks even when the file has no outline.
  - The result lists them, and `flashUndo` (12 s) runs `undoExtras`.
- **Testing:** `testPlanExtras121` covers the dry run, the import, export in text and Markdown, a round trip into a copy of the book, a second import changing nothing, kept set-ups, and Undo. Studiocore has 3,115 checks. The Windows build compiles; not seen on Windows.
- **Not done:** the plan import's outline and threads still have no Undo.

## 0.120.0: the Word round trip (suite 0.207.0, 30 Nov 2026)

- **`studio/wordreturn.hpp`** (studiocore):
  - `importWord(lib, book, docxBytes)` reads `word/document.xml`, `comments.xml` and `styles.xml` with the import `Zip` and `markup::tokenize`. It splits paragraphs into segments (as they were, inserted, deleted; `w:ins`/`w:moveTo` and `w:del`/`w:moveFrom` outside `w:rPr`) and notes comment range starts and ends as (paragraph, offset in the original text).
  - Headings are styles with outline level 0, Heading 1, `MsHeading`, and the chapter-number lines (`MsChapter`, `ChapterNumber`, `ChapterNumeral`) paired with the title after them. A paragraph's own outline level 9 isn't a heading. They're matched with `titlesMatch`, chapters not yet matched first.
  - Comments are placed with `review::markQuote` in the chapter or its scene pages, with the body "Author: text".
  - Tracked changes become `Change{removed, added, before, after (40 bytes each side), author, date, paragraph}`. `paragraph` is 1 for an added paragraph (placed after the one ending in `before`) and 2 for a deleted one. They're appended to the setting `wordchanges:<book>` (`pending`/`setPending`).
  - `apply(docJson, change)` finds before+removed+after inside one text block (with fallbacks at the paragraph's edges and with one side only). It rewrites the text nodes, keeping the marks of the node the change starts in, drops hard breaks inside removed words, and removes emptied nodes.
  - `accept` tries the chapter and then its scene pages, saving with `restoreNodeText` (the text before becomes a version). `reject` takes the change off the list.
  - Test `testWordReturn120`: synthetic Word XML with a replacement, a comment, an added and a deleted paragraph, an untitled chapter by its number line, and an unmatched heading. The Studio's own book and manuscript Word files come back matched with no changes.
- **App:**
  - `importEditorWord()` (`studio_comments.cpp`) is in Review tools.
  - Review section 10, Editor's changes (`studio_review.cpp`): cached by the setting's text in `rv_.wrKey`/`wrList`; word-flow drawing of each change; Accept, Reject, Show it; per chapter and all at once.
- **Testing:** studiocore 3,086 checks pass and the Windows build compiles. It hasn't been tried with a file edited in Word itself, or on Windows.

## 0.119.0: manuscript format, query letter and synopsis (suite 0.206.0, 30 Nov 2026)

- **`studio/submission.hpp`** (studiocore): `Contact` (name, address, email, phone, agent; JSON in the app's settings, never the library) and `contactLines`; `aboutWords`; `surnameOf`; `Format{paper, face, doubleSpaced}` (a book setting `manuscript:<book>`); `manuscriptDesign(format, cover)`; `wordFontName`; `manuscriptSource` (a snapshot without front and back matter except prologue, epilogue and interlude, with `Source::contact`, `surname` and `wordsAbout` filled in); `documentSource` (one submission document on its own); `documentsOf`, `isSubmissionDocument`, `ensureDocument`; `queryLetterTemplate`, `synopsisTemplate` (advice as draft notes). Test `testSubmission119`, which also checks the files by text and dumps them when `NR_DUMP_MANUSCRIPT` is set.
- **Submission documents are chapters outside the book.** In memory their `parentId` is `submission::kParent` ("submission"), so `childrenOf(book, "")` and `manuscriptOf` never reach them. The `nodes.parent_id` foreign key wants a real node, so `saveNode` stores them with no parent and `matter = 3`, and the loader turns that back into the marker parent. `createNode` accepts the marker for chapters only. Older builds clamp matter to 2 and show them as back matter.
- **`typeset::Design::manuscript`** (never saved with a book's design):
  - Typesetter: the cover page (contact lines with the word count on the first line's right, then the title and "by" the author at half the text height); manuscript chapter headings (plain, the size of the text); no header art or viewpoint icons; THE END; "Surname / Title / folio" set right at the top of every non-title page with the foot folio cleared. The cover and THE END only with `titlePage`.
  - Word (`buildDocx`): the font asked for is Times New Roman or Courier New, with manuscript styles `MsCover` (a right tab for the word count), `MsCentred`, `MsChapter` and `MsHeading`. The chapter sink is blank paragraphs, because LibreOffice drops space-before after a page break. `header1.xml` holds the running head with a PAGE field, and the cover (`titlePg`) has no header. No mirrored margins.
- **Fonts:** `apps/studio/fonts/liberation-serif` (Liberation Serif 2.1, SIL OFL 1.1) is metric-compatible with Times New Roman. `trimSize("a4")` is recognised without being offered as a book trim.
- **App** (`studio_submission.cpp`):
  - The Submission page: `pb_.submission` and its tab. The page shows paper and typeface (`segmented`), Save as Word and Save as PDF, your details, and the query letter and synopsis cards. The PDF is set on a thread and finished through the new `WM_APP_CALL` message, which deletes the `std::function` after running it.
  - `editContactDetails` asks for each detail with `askText`.
  - The Writing outline lists the submission documents under SUBMISSION. Add chapter from one of them adds at the book's end.
  - Book tools › Submission for agents….
- **Testing:** studiocore 3,058 checks pass; ctest passes. The PDF was rendered with pdftoppm and the Word file converted with LibreOffice and looked at. The Windows build compiles, but the page and the Word file in Word haven't been seen on Windows yet.

## 0.118.0: find and replace across a series, charts (suite 0.205.0, 29 Nov 2026)

- **`studio/findreplace.hpp`** (studiocore): `findreplace::Options{matchCase, wholeWords}`, `findIn` / `replaceIn` over one ProseMirror JSON document (text nodes only, so marks and comments stay; a word split across two differently formatted runs is not matched), `find(lib, books, what, o)` giving a `Hit{bookId, nodeId, count, snippet, at, len}` per chapter or scene, and `replace(lib, nodes, what, with, o, before*)`, which saves through `restoreNodeText` (so the text before is kept as a version) and fills `before` for one Undo. `charts::sentenceLengths(plain)` (abbreviations, closing quotes, ellipses, blank-line paragraph ends), `histogram(lengths, 5, 8)` and `countWholeWord` (case-sensitive). Test `testFindReplace118`.
- **Review section 8, Find and replace** (`studio_review.cpp`): `ReviewState::frFind/frWith/frCase/frWhole/frSeries`; the hits are found again when `frKey` (text, options, books, `changesMade()`) changes; `frOff` holds the unticked chapters; `frUndo` maps node to its JSON before, restored by Undo the replace. The series scope uses `seriesOfBook` / `booksInSeries`. The open chapter is reloaded with `sendLoad()` when it changed, and the editor is flushed when the section opens.
- **Review section 9, Charts:** cached by `chKey` (book and `changesMade()`): `chPov` rows by each node's `povId` with `povColour`, `chHist` (buckets 1–5 … 36+), `chAvg`, `chSentences`, `chLongest`, and `chNames` (top 15 bible entries of the book's world, name plus aliases, whole-word and case-sensitive).
- **Sidebar order:** Changes, Snapshots, Names, Quotes, Find and replace, Revision, Set-ups, Charts, Comments, Goals.
- **Testing:** studiocore unit tests and ctest pass; the Windows build compiles. The two pages haven't been seen on Windows yet (Wine is unavailable here).

## 0.117.0: set-ups and pay-offs, two characters side by side (suite 0.204.0, 29 Nov 2026)

The second of the five releases (see 0.116.0).

**Set-ups and pay-offs are comments.** The comment mark already holds a place in the text, survives editing, is never printed or exported, and has Show it, Review › Comments, resolving and deleting. A new editor mark would have meant touching the document model, the typesetter and every export. What's new:
- The editor's `addComment` takes a purpose: commands `setup` and `payoff`, sending `{type:"comment", …, purpose}`. Writing's right-click menu offers Mark as a set-up… and Mark as a pay-off… when words are selected.
- `commentMessage` adds the comment, then a timer (`kPlantTimer`) runs `finishPlant` outside the editor's call:
  - a set-up asks for a short name (the selection to start); the comment's words become "Set-up: <name>";
  - a pay-off shows a menu of the book's set-ups (never paid off marked, with their chapter); the comment becomes "Pays off: <name>".
  - Cancelling takes the comment back (`deleteCommentSilently`). A pay-off in a book with no set-ups is refused with a hint.
- Which comment is which is the library setting `plants:<book>`: comment id → role, name, and `of` for a pay-off.
- `studio/plants` (`testPlants117`): `threads(marks, places)` gives each set-up with its pay-offs in book order. The order is never paid off, then paid off early (a pay-off before its set-up), then the rest. Pay-offs whose set-up's comment is gone come last; comments no longer in the book are left out. `places` comes from `commentsInBook` order.
- Review › Set-ups (section 7) lists them with Show it for each part.

**Compare two characters** (the bible's tools, under The world):
- It opens with the character open (if any) and the next character; Choose another… picks either side.
- **In a line:** the summary, plus other names when either has some.
- **Details:** `studio/compare` lines up "Label: value" lines by label, case- and space-folded, first one's order first (`testCompare117`). Rows that disagree are shaded and agreeing ones say "same".
- **Relationships:** each one's links, read from their side, plus who both are linked to (and "each other").
- **In the books:** chapters and scenes through their eyes (`povId`) with their words, how often each is named (`mentionsOf`, cached per entry until the library changes), and the chapters naming both, with the first.

**Tested:** studiocore (2,999 checks); editor `npm test` (39) and rebuilt; cross-compiled. **Not run on Windows:** the right-click items, the naming and choosing, Review › Set-ups, the comparison page.

## 0.116.0: a deadline, the heatmap, a revision checklist (suite 0.203.0, 29 Nov 2026)

The first of five releases for the features the director said yes to on 18 Nov and chose on 29 Nov. The order:
1. this release;
2. set-ups and pay-offs, and comparing two characters;
3. series-wide find and replace, and charts;
4. manuscript format, query letter and synopsis;
5. the Word round trip.

**Core** (`studio/goals`), tested in `testGoals116`.
- **Days:** `addDays`, `daysBetween`, `weekday` (civil-day sums) and `parseDay`. `parseDay` reads ISO, day/month/year, "31 March 2027", "March 31, 2027" and "31 Mar"; with no year it takes the next one that hasn't passed.
- **`plan(words, target, today, by, written)`:**
  - the words left and the days left (today counts);
  - the words a day needed (rounded up);
  - the last 14 days' average, whether that meets the need, and the day it projects;
  - flags for done and passed.
- **`heat(written, today, 53)`:**
  - whole weeks, Monday first, ending this week; future days are flagged;
  - shades 1 to 4 by quartiles of the days written, so a few huge days don't flatten the rest;
  - the best day, the longest run in the window and the current run.
- **The checklist:** `suggestedList` (8 items), list and tick JSON, `newItemId` and `ticked`. Ticks for items no longer on the list don't count.

**Storage** (library settings):
- `plan:<book>`: `targetWords` (as before, the same as Planning's target) and `deadline` (`YYYY-MM-DD`);
- `revision:list:<book>`: the book's list, empty meaning the suggested one;
- `revision:ticks:<node>`: one chapter's ticks.

**App** (`studio_review.cpp`):
- **Goals:** "Finishing this book" (the figure in the warning colour when behind or passed, the pace line, a progress bar) and "The last year" (a heatmap with month names, Mon, Wed and Fri, a tooltip per day, Less to More, and the facts).
- **The Goal details card:** "This book" adds Its length (`FNumber`) and Finish by (`FWhen`). A date it can't read is said there and not saved.
- **Revision (section 6, sidebar between Quotes and Comments):** the numbered list, then a row per chapter with a tick box per item, its count and the book's percentage. The details card rewords, removes and adds items, and can put the suggested list back.

**Tested:** studiocore (2,985 checks); cross-compiled. **Not run on Windows:** the pages, the card, the tick boxes.

## 0.115.0: working with NorthRay Drawing (suite 0.194.0, 29 Nov 2026)

- `Library::changedElsewhere()` reads `PRAGMA data_version`, which changes only for other connections' commits. The 2-second tick calls `commitFields()` then `lib_->reload()` when it's true, so pictures, maps, pins and languages written by Drawing or Conlang appear without a restart. Test: `testChangedElsewhere`.
- `openInDrawing(what, id)` runs `NorthRayDrawing.exe --library "<folder>" --artwork <id>` or `--map <entry id>`. The buttons are on a picture's panel in Artwork (Edit in NorthRay Drawing) and on a place's or realm's map section (Edit in NorthRay Drawing; Draw one in NorthRay Drawing).

## 0.114.0: working with NorthRay Conlang (suite 0.192.0, 29 Nov 2026)

- `studio/conlang` gains the fields NorthRay Conlang edits: consonants and vowels (`Phoneme`), spelling systems, classes, syllable shapes, stress, paradigms, parent, sound changes and recordings, and on `Word`: forms, from and history. They're round-tripped by `fromJson` / `toJson`, so Writing Studio's own edits keep them. The new `studio/phono` holds the IPA chart and the rules (see `apps/conlang/docs/ARCHITECTURE.md`). Test: `testConlang01`.
- `refreshConlangs()` runs on the 2-second tick. When the stored languages of the writing book's world (or book) differ from what `sendView` last sent (`sentConlangs_`), the view is sent again, so the spell checker has the new words, and the window redraws.
- `openInConlang(id)`: the language panel's **Open in NorthRay Conlang** runs `NorthRayConlang.exe --library "<folder>" --open <setting key> <language id>`. Conlang is found through the Launcher's install record, as Glyph is.

## 0.113.0: books' copies of Glyph's sets, short codes, the chooser by world (suite 0.190.0, 29 Nov 2026)

With NorthRay Glyph 0.3 (the director's points 10–14). The design and the shared files are in `apps/glyph/docs/ARCHITECTURE.md` (0.3.0). Here:

- **`studio/glyphlink`** (core, tested by `testGlyphLink113`): `usedIn`, the `glyph:<book>` copies with their fonts in the file store, `sync` (requests, copies following or kept, missing sets, unused copies let go, usage rows), `symbolsFor`, `setsFor`, `shortName`.
- **Typesetting and ebooks:** `snapshot` fills `Source::symbolFonts` and `symbolChars` from the book's copies; `Fonts::setBookSymbols` puts them before the other fallbacks; `ebook::buildWith` and `buildEpub` lay `symbolChars` over the shared map.
- **App (`studio_glyph.cpp`):** `syncGlyph` (stamp, requests or every 30 s; writes `usage.json`; one flash per missing set), `pickGlyphSymbol(title, world)` with Edit in NorthRay Glyph, `openInGlyph`, `insertGlyphSymbol`, `sendSymbols` (fonts and short codes). Typesetting › Symbols from NorthRay Glyph.
- **Editor:** `shortcodes.js` (`codeBefore`, `wholeCode`, `matching`), the `codes` plugin ahead of the input rules, `#codelist`, and the `insertText` message.
- **Tested:** core 2,866; editor 39 (`shortcodes.test.mjs`); Chromium `codecheck.cjs` (the list, choosing, a whole code, times and prose colons left alone, Esc, Enter still a new paragraph, `insertText`). Not run on Windows.

## 0.112.0: Glyph's symbols in ebooks, with their spoken names (suite 0.189.0, 29 Nov 2026)

With NorthRay Glyph 0.2 (the director's point 9: a symbol's description as the ebook's alt text). While doing it: the EPUB had never carried Glyph's fonts, so Glyph symbols in ebooks showed as boxes.

- `typeset::SharedSymbol{font, name, description}`, `setSharedSymbolChars`/`sharedSymbolChars` (mutex-guarded), filled by `StudioApp::refreshSymbols` from Glyph's catalogue (first set wins a shared code, as in print).
- `ebook::withSymbolNames(html, chars, &fonts)`: outside tags, each Glyph character becomes `<span class="sym" role="img" aria-label="…">` (description, else name, else "symbol"); used at the end of `buildWith` (`Content::symbolFonts`). `ebook::symbolFontCss(fonts, url)`: an @font-face per font ("NR Symbols N") and `span.sym`.
- `publish::buildEpub`: the book's own scene-break mark is wrapped too; the fonts go in as `fonts/symbols/sN.ttf` when `fontMayBeEmbedded` (Glyph's are fsType 0); a note when they can't. Preview gets the same CSS from the symbols host.
- Tested: `testEbookSymbols111`. Not opened in an ebook reader yet.

## 0.111.0: viewpoint marks on Writing's scene breaks (suite 0.188.0, 29 Nov 2026)

The director reported (Windows) that breaks in Writing kept `* * *` with Each viewpoint's own mark on, while the scene names under them showed.

- **Cause:** the editor had a mark only for viewpoints with a typed symbol, a symbol picture or their own break mark (`breakMarkOf`). A character whose symbol is one of cjui's drawn icons (`icon:` symbols, screen-only by design, as in `headers::printableSymbol`) or who has none got the placeholder, with nothing saying why. Print fell back to the book's own mark; Writing showed `* * *` whatever the book's mark was. The editor only heard of a design change when the Writing bar was next drawn.
- **`typeset::editorBreakMarks(lib, node)`** (studiocore, tested by `testEditorMarks111`): `EditorMarks{print, book (the design's sceneBreak / sceneBreakBlob), chapter (icons::viewpointOf), people}`. People are the book's characters and creatures plus any entry the chapter, its scene pages or its breaks name as a viewpoint, each with `breakMarkOf` and `drawn` (an `icon:` symbol with no mark).
- **App:** `breakMarksJson` builds the head's `breakMarks` from it (`on`, `book: {t | blob}`, `chapter`, `marks: {id: {name, t | blob, drawn}}`). `designChanged()` calls `sendHead()` so Writing follows Typesetting at once.
- **Editor:** `showPovMarks(bm)`: `viewSettings.povMarks` true or false, else (default `"auto"`) `bm.on`. When shown, `BreakView.render` uses the viewpoint's mark, else the book's own, and its tooltip names whose eyes and, without a mark, why and where to choose one (`drawn` or none). Hidden: `*  *  *` as before. Aa has "Show viewpoint marks on scene breaks" (ticked as it shows now; ticking or clearing sets true or false; "Follow Typesetting again" sets `"auto"`). `setHead` re-syncs the Aa panel. The panel now has `max-height: calc(100vh - 56px)` and scrolls with the wheel, no scroll bar (it was about 1,010 px tall).
- **Tested:** core 2,821; editor 35; Chromium harness (`markcheck.cjs`): off, on via Typesetting while open, Aa off, Aa on while print is off, Follow again, the fallbacks and tooltips, the saved setting. Not run on Windows.

## 0.110.0: pasted quotes, bible import without the header, plan scenes in the text (suite 0.187.0, 29 Nov 2026)

These fix the director's outstanding requests of 29 Nov.

- **Pasting:**
  - **The bug:** a paste of words only (a chat window's or web page's `<span>`/`<strong>`) gives ProseMirror a slice of inline nodes with no paragraph round them. `tidyBlocks` passed text nodes through as leaves, untouched. It now tidies such a fragment with `tidyInline` (joining the text, with the character before). `typographic` leaves runs of three or more hyphens alone.
  - **Paste as plain text:** Ctrl+Shift+V (ProseMirror's shift-paste) and the right-click item, which reads `CF_UNICODETEXT` and sends `pastePlain` to `view.pasteText`.
  - **Tests:** `test/paste.test.mjs` (inline fragment, code untouched, a whole paragraph), and a Chromium run of span, strong, plain, list, two paragraphs and shift-paste in the middle of a paragraph.
- **Review › Quotes** (section 5):
  - `review::typographic` (the editor's rules in C++).
  - `fixQuotes(doc)` per textblock, carrying the character before across text nodes and leaving code marks alone.
  - `straightQuotes(lib, book)` → `QuoteIssue {node, title, count, snippet}`.
  - `fixStraightQuotes(lib, book, only)` returns the texts before, for Undo.
  - The app flushes the editor first and reloads the open chapter.
- **Bible import:**
  - **Kind headings:** the export wrote `plural(kind)` as "Realm or planes" and "Magic or power", which `kindNamed` didn't know. Without the header, the generic splitter took them for pages and swallowed the entries under them. The export now writes `entryKindPlural`, and `kindNamed` knows every kind's label and plural plus the old forms.
  - **Header-less exports:** `looksLikeExport(text)` (kind headings, `##` entries and known `###` parts, without the marker); the app asks, and `exportPages` reads it exactly.
  - **Kind headings never become entries:** `Batch::kindHeading` (the app's own kind names only, no Kind: line); `importPages` leaves them out (`Import::kindHeadings`), and the question names them.
  - **Links pointing at a replaced entry:** `clearEntryText` removes only the links the entry makes. The wrapper `importPages` captures `Import::allLinksBefore`. After an import, a relationship now there both ways (a page's "Parent of" beside the other entry's own "Child of") keeps the page's, for asymmetric relations only.
  - **The preview:** `Preview::linksElsewhere` (links other entries make that go, "Name: loses the link …", not counting a relationship kept the other way round) and `kindHeadings`.
  - **Undo:** `restoreLinks(lib, before)` sets every link back. `Library::allLinks()`.
- **Plan scenes in the text:**
  - **Parsing:** `OutlineItem::position` ("Position:").
  - **Exporting:** `outlineText` writes a chapter's in-text scenes (when it has no scene pages) as `Scene: <name or "Scene N">`, `Position: N`, and Viewpoint, When and Time from the break.
  - **Importing:** `importOutline` sends a scene of such a chapter to `sceneInText` (Position, name, "Scene N" title, next free). `dates::setScene(lib, node, n, SceneSet {name, pov, date})` sets it; scene 1 takes only its name. A scene with no room isn't added (`scenesNotAdded`). `scenesInText` and `scenesIntoWritten` are reported.
  - **The question:** `planFit` works the same lists out in advance, for the question.
- **Tested:**
  - studiocore 2,807, including straight quotes; a header-less export with the old and new kind headings; kept links, undo, kind headings left out, family both ways; plan scenes by name, position and order, export with positions, renaming by position, and the plan-fit lists.
  - Editor 35.
  - Cross-compiled. **Not run on Windows.**

## 0.109.0: viewpoint scene-break marks, named scenes, NorthRay Glyph's symbols (suite 0.186.0, 29 Nov 2026)

The director's picks (28 Nov): a viewpoint's symbol with an override on their page; a scene can set its own viewpoint on its break; symbols first in the new NorthRay Glyph, which syncs to the apps by itself. Then: scenes can be named, in Planning and Writing.

- **studiocore:**
  - `Entry::breakMark` (`breakMark` in the page JSON; merged like the header): "" their symbol, a mark, or `blob:<id>`.
  - `Design::povBreaks` (JSON `povBreaks`, off).
  - `typeset::BreakMark {text, blob, who}`; `breakMarkOf(entry)` gives their own mark, else their symbol picture, else their typed symbol, else nullopt.
  - `Source::Section::breakMarks` (per break, in document order: the break's `pov` attribute, else `icons::viewpointOf` the node) and `sceneMark` (a scene page's own viewpoint). Pictures go into `picturePaths`.
  - **Typesetter:** `addSceneBreak(where, own)` takes the own mark when `povBreaks`: a readable picture, else text the fonts cover, else the book's mark with one warning per character.
  - **Ebook:** `withBreakMarks` turns the n-th `<hr class="scene"/>` into `p.scenemark` (role separator, labelled "Scene break") or the picture's `div.scenepic`; a scene page's leading break likewise.
  - **Word:** `Docx::breakMark` hook; `sceneBreak(own)`.
- **Scene names:**
  - `scene_break` attribute `name` (up to 120 bytes, cut on a character's edge) and `pov` (an id), both kept by the sanitiser.
  - `dates::Scene::name`/`pov`; `firstSceneName`/`setSceneName(lib, node, number, name)`. Scene 1's name goes in the setting `scenes:<book>` → `{chapter: {first}}`; the others' go on their break, which is given an id if it has none.
- **Editor:**
  - `BreakView` draws the mark from `chapterHead.breakMarks {on, chapter, marks: {id: {t | blob, name}}}` (the break's `pov`, else the chapter's), with a tooltip saying whose eyes it is. It shows `.sname`, the name, which sends `breakName` when clicked.
  - Messages: `breakPov {sid, pov}` and `breakName {sid | scene, name}` (`setBreakAttr`; by the scene's number when the break has no id yet). `breakInfo` now carries `pov` and `name`.
  - `setSymbolFonts` (FontFace from the symbols host; `--symbol-fonts` after the text's fonts).
- **App:**
  - `chapterHeadJson` sends `breakMarks` (`breakMarksJson`).
  - The text's menu adds Name this scene… and Set this scene's viewpoint… (`chooseBreakViewpoint`; timers 15 and 14).
  - `nameSceneUi(chapter, number, sid, current)` sends a name to the editor when the chapter is open, else uses `setSceneName`.
  - The break card's Name field (`FName`).
  - Outline rows show the name; right-click a row to Name this scene… or Go to it.
  - Planning's chapter page has Scenes in the text cards (name, viewpoint colour and name, date when it differs; click to name).
  - A character's ⋯ has Scene break mark (`setBreakMark`, with Undo); Typesetting › Scene breaks has the switch and From NorthRay Glyph….
- **NorthRay Glyph's symbols:**
  - `refreshSymbols()` (the two-second tick and the editor's ready) compares `glyph::stamp`. When it changes, it calls `typeset::setSharedSymbols(files, stamp)` (the typesetter's fallback fonts after the book's `symbols` folder, keyed by the stamp) and `gfx_.setExtraFonts` (cjui: DirectWrite fallback for the sets' codes, process-wide), sends `symbols` to the editor (host `symbols.nrstudio.localhost` mapped to the folder), and sets an open Typesetting again.
  - `pickGlyphSymbol` is a menu of the sets and their symbols, used for a character's symbol (A symbol from NorthRay Glyph…), the Scene break mark and the book's scene break. Links `glyphcore`.
- **Tested:**
  - studiocore 2,747: viewpoint marks (own, the break's, none; the sanitiser; off and on in the book, the ebook (on and off) and Word's document.xml); a font the book can't set warned; scene names (scene 1 and a break, too many, too long, cleared); a Glyph set published and printed as a mark, with its font embedded.
  - glyphcore 64; editor 31, plus a Chromium run of marks, `breakPov`, naming by number and clicking a name.
  - Cross-compiled. **Not run on Windows.**

## 0.108.0: scene dates at their breaks, prose-only quotes, whole-window interface size (suite 0.185.0, 27 Nov 2026)

CJ's three outstanding requests (1.7, 2.1 and the scene-date set), done unattended overnight; the decisions below are mine, recorded in the handover.
- **Quotes (1.7)** (`bible_export.cpp`): `quotableText(doc, title)` skips, besides headings, scene breaks, pictures, draft notes and date lines, paragraphs that aren't story: only marks (no ASCII letters or digits, and nothing outside U+2000–2BFF, 2E00–2E7F, 3000–303F, a few Latin-1 signs and emoji: "* * *", "#", "⁂"), a repeat of the chapter's title, a short line with no sentence end starting Chapter/Prologue/Epilogue/Part/Book/Interlude/Act, a short all-capitals line, or a short line all in bold. A short line in Greek or Japanese still counts as words. `excerptsOf` passes the chapter's title.
- **Interface size, whole window (2.1)** (cjui): `AppWindow::setScaleWholeWindow(bool)`/`scalesWholeWindow()`, stored as `[WholeWindow] <class>=1` in `interface.ini`, beside the zoom, and as the window property `NorthRay.ScaleWholeWindow`. When on, `applyDpi()` gives gfx the display DPI × zoom (as 0.96 did), `contentZoom()` is 1 so `beginZoomArea` adds nothing, and `uiDpiOf(owner)` (menus, message boxes and askText) multiplies by the zoom. `zoomControl` draws the tick box; `setWholeWindowLabel` names an app's own bars (Studio: "Also scale the top bar, rail, menus and messages"). Hand-drawn "display × zoom" places now use `contentZoom()` (Capture's handles, Studio's typeset pages). Browser and Files have it in their Interface size menus. Off by default everywhere.
- **Scene dates (studiocore)**: a `scene_break` keeps `attrs {sid, day, time | part}` (the sanitiser keeps a lower-case id of up to 32 characters and a finite day, a time 0–1439 or a part of up to 60 characters). Days count from the timeline's start, as its nodes do. `dates::scenesOf(lib, node, content)` → `Scene {number, sid, dated, line, differs, day, time}` (scene 1 opens the text, n + 1 follows the n-th break in document order; empty without breaks); `breakLine(lib, node, attrsJson)` (the chapter's format); `breakLines` (the line after each break where it differs); `newBreakId`; `printsSceneDates`/`setPrintsSceneDates` (the book's format and every chapter's own); `askedSceneDates`/`setAskedSceneDates` (`askedSceneDates` in `dates:<book>`).
- **Typed scene dates**: `findTypedDates` also looks straight after each top-level break (`TypedDate::breakIndex`, `scene`; `current` the scene's date now). `convertTypedDates` puts those on the break (giving it an id) and takes the line out; it works through a chapter's lines from the last, so taking one out doesn't move the others, and `undoConverted` restores in reverse. `Converted::scenes` counts them.
- **Printing**: `Source::Section::breakDates` from `breakLines` in `snapshot`; the typesetter adds the date (`addDate`) after the n-th `Block::SceneBreak` when `look.sceneDates` and the design prints dates; the ebook inserts `dateHtml` after the n-th `<hr class="scene"/>` (`withBreakDates`); Word's `Docx::afterSceneBreak` hook adds `dateParas` after each of a section's own breaks.
- **Editor**: `scene_break` attrs; `BreakView` (node view: the mark and `.sdate`, the line from `chapterHead.sceneLines["day|time|part"]` in its parts' looks and alignment; clicking sends `breakWhen`); `breakIds` plugin (a duplicate id, from a paste, gets a new one; not in history); `breakInfo` gives a break an id when it's first used; right-click sends `contextBreak` (empty sid off a break); messages `breakDate {sid, attrs, key, line}` and `goToScene {scene}`.
- **App**: `chapterHeadJson` sends `sceneLines`; the text's menu has Set this scene's date… on a break (`contextBreak_`); `openBreakWhen` focuses the chapter with `contextSeries "break:<sid>"` and opens the details; `drawBreakPanel` ("SCENE 2 OF …", Date and Time of day, the chapter's date, whether it prints, No date of its own, The chapter's details); `loadBreakFields`/`commitBreakFields` (the chapter's parsing rules; sends `breakDate`); `askSceneDatesSoon` → `askSceneDates` (timer 13; Yes turns on `setPrintsSceneDates`; asked once per book either way). The outline's scene rows (`settings.outlineScenes`, default on; `sceneCache_` by the node's modified time and the timeline, dates and calendar settings; `pendingScene_` for a row in another chapter). A scene page's kicker is "Scene N of <chapter>" (`sceneNumberOf`). The typed-dates preview names scenes and asks once after converting scene dates.
- **Tested:** studiocore 2,711 (quotes: marks, headings, title, bold line, a short Greek line kept; scene dates: finding after breaks, converting, ids, which differ, `breakLines`, `breakLine`, the sanitiser, asking once, the setting reaching chapters' formats, the printed book, ebook and Word order, undo); editor 31 plus a Chromium run of the break's date line, its look, right-click and click messages, `breakDate`, clearing, ids saved and `goToScene`; ctest 5/5; all five apps cross-compiled. **Not run on Windows**: the menus, the details card, the outline rows, the ask-once box and whole-window scaling.

## 0.107.0: typed date lines into chapter dates (suite 0.184.0, 26 Nov 2026)

Phase 5c (5.4), the last of CJ's combined request. CJ's choice (26 Nov): a line that doesn't read as a date is listed and left in the text.
- **studiocore** (`chapter_dates`): `findTypedDates(lib, book, only)` → `TypedDate {chapter, title, index, text, readable, date, time, becomes, current, why}`: per chapter, the first paragraph with words in it at the start of the document, when `typeset::looksLikeDateLine`; read with `cal::parseDateTime` after dropping a leading weekday of the calendar's ("Tuesday, "); readable only with a calendar and a timeline counting in its dates. `convertTypedDates` sets the chapter's timeline node (day from the span's start, time or named part) and removes that paragraph (only if its text is still the same), returning `Converted {count, timelineBefore, contentBefore}`; `undoConverted` restores them. `saveNodeContent` keeps versions and word counts as usual.
- **App**: `convertTypedDatesUi(book, only)`: flushes the editor, finds, previews in a choiceBox (each line → what it becomes, "it was …" when it replaces a date; then those left as they are with why), converts, reloads the open chapter and the head, Undo. From Plan tools (Organise), Chapter tools, and Typesetting › Chapter dates' link (`typedDatesCount`, cached by the library's change count).
- **Tested:** studiocore 2,667 (no calendar: found, not readable; a date after an empty line; a weekday first and a time after; "Highcliff, Day 3" left alone; a sentence with a number not taken; one chapter only; converting puts the dates on the timeline and removes the lines; a second convert of stale finds does nothing; undo restores the text and the timeline); cross-compiled. **Not run on Windows.**

## 0.106.0: the date line's look and place, and scene dates (suite 0.183.0, 26 Nov 2026)

Phase 5b (5.3's styling and scenes).
- **studiocore**: `dates::PartLook {bold, italic, caps as/small/upper}`, `Look {date, era, time, align, position under/header/above, sceneDates}` in `Format` (its JSON, invalid values fall back); `format` now builds `Lines::dateSegs`/`timeSegs` (`Seg {text, part 0 date / 1 era / 2 time}`; the era's separator goes with the date; a pattern's {Era}/{EraName} are era parts) and carries the look; `applyCaps` (upper-casing Latin, Latin-1, Latin Extended-A, Greek and Cyrillic). `Source::Section::dates` holds the lines; a scene section gets its own only where it differs from its chapter's.
- **Typesetter**: `addDate(section)` sets each line from its parts (`Span` bold, italic, smallCaps, upper-cased text) with the alignment. Under: after the heading. Header: placed at the header's end (`headerEnd`: after a picture or ornament before the title, after a picture with the title over it, else at the heading's start), so before the title. Above: after the heading's space, just before the text. A scene's date after its scene break when `sceneDates`.
- **Ebook**: `dateHtml` (spans with font-style, font-weight, small-caps or uppercase; the paragraph's text-align); under in the heading, header before the heading inside `withHeader`, above after it; scene dates after `hr.scene`. **Word**: `dateParas` (runs with b, i, smallCaps or caps; jc); the same places; scene dates after the break.
- **Writing**: `chapterHeadJson` sends `dateParts`/`timeParts` ({t, b, i, c}), `dateAlign`, `datePlace`; the editor draws the parts as spans, aligns `#cdate` and orders it by `date-under/header/above`.
- **App**: Typesetting › Chapter dates: The date / The era / The time (Italic, Roman, Bold, Bold italic; As written, Small caps, Capitals), Aligned, Where, A scene's own date at its scene break; the example shows case and alignment (the pages beside show it exactly).
- **Tested:** studiocore 2,648 (parts and their roles, era before, an era in a pattern, the look's JSON and fallbacks, applyCaps; a book with the date under the title, with the header before the title, above the text, a scene's own date after its break and none when not asked; the ebook's spans; the Word file read back); editor 31; cross-compiled. **Not run on Windows.**

## 0.105.0: chapter dates as formatted text (suite 0.182.0, 26 Nov 2026)

Phase 5a of CJ's combined request (5.1, 5.2, 5.3's format and time, 5.5). 5b (print styling, scene dates at breaks) and 5c (converting typed date lines) follow.
- **studiocore `studio/chapter_dates.hpp`** (new, `studio::dates`): `Format {style, pattern, era, eraPlace, eraSeparator, time}` with JSON (invalid values fall back); `styles()`; `format(calendar, date, time, format)` → `Lines {date, time}`: numeric dmy/mdy (the calendar's separator, two-digit day and month) and ymd (ISO-like), day-month, long (the calendar's weekday, when it has a week), month, custom tokens ({D} {DD} {M} {MM} {Month} {Mon} {Year}/{YYYY} {Weekday} {Era} {EraName}; unknown ones as written; a pattern naming the era isn't given it twice); the era short/full before or after with the separator; the time hidden, appended after ", " or on its own line. `bookFormat` (setting `dates:<book>` → format; a book from before starts from its design's dateForm/dateEra), `setBookFormat`, `chapterFormat`/`setChapterFormat` (overrides by chapter id), `formatFor`, and `lineFor(lib, node)`: the chapter's day (its own, else its first placed scene's) and time from `timeline:<book>` in its format; a scene in its chapter's.
- **One source**: `typeset::Source::Section::dateLine`/`timeLine` from `lineFor` in `snapshot`; the typesetter, `ebook::buildWith` and `buildDocx` print those (the time on its own line when there is one) instead of `formatDateStyled`. `chapterHeadJson` sends the same `date`/`time` (a scene's only when it differs from its chapter's).
- **Editor**: `#cdate`, a button styled as the printed line (italic, centred, under the title; the time as `.ctime` on its own line; "Not on the timeline: give it a date" quietly when undated), opening When it happens; outside the document, so not counted, checked, quoted or searched. `viewSettings.dates` (Aa › Show the chapter's date) → `nodates`; Show header pictures and the viewpoint no longer hides it.
- **App**: Typesetting › Chapter dates: Print each chapter's date (the design's `chapterDates`), Date written (a menu of the styles with the book's first date in each; Your own pattern asks for tokens), The era, After/Before, the separator (space, |, comma, ·, own), Time of day, and the live example. Chapter tools › Date format: As the book's, a style, or its own pattern (`setChapterFormat`).
- **Tested:** studiocore 2,628 (every style, custom tokens and the era placed by the pattern, era before with a separator, time hidden/appended/line, JSON, the legacy start, a chapter's own format from its first scene, the snapshot's line, the 0.85 print and ebook test now from the book's format); editor 31; the date line rendered in Chromium; cross-compiled. **Not run on Windows.**

## 0.104.0: the manuscript as a Word document (suite 0.181.0, 26 Nov 2026)

The DOCX export the director chose to add (26 Nov), with the viewpoint icons as he asked.
- **studiocore `publish::buildDocx / writeDocx`** (publish.cpp, beside the EPUB, sharing its `Zip`, picture decode, crop, shrink and encode): parts `[Content_Types].xml`, `_rels/.rels`, `docProps/core.xml`, `word/document.xml`, `styles.xml`, `settings.xml` (mirrorMargins, updateFields when there are contents, compatibility mode 15), `footer1.xml` (a PAGE field), `_rels/document.xml.rels`, `media/`.
- **Layout from the Design**: page size from the trim, margins (inside → left, mirrored), the family's name from `fontFamilies`, size, exact leading, first-line indent, justification. Named styles: Body Text, First Paragraph, Centred, Epigraph, Attribution, Verse, Letter, Note, Quote, List Paragraph (bullets and numbers as text with a hanging indent; no numbering part), Scene Break, Picture, Caption, Title, Subtitle, Author, Copyright, Chapter Number, Chapter Numeral, Chapter Date, Viewpoint Icon, Ornament, Viewpoint Key, Heading 1–4 (outline levels; Heading 1 is the chapter), Part Title, TOC 1, Footer, Hyperlink.
- **Chapters**: `pageBreakBefore` on their first paragraph; the heading style as the typeset book ("Chapter One" small caps, a numeral, or the title); the date; the header picture (full, band or ornament width) or ornament, skipped for the viewpoint's default ornament when the icon is on; the icon above, or before/beside the Heading 1 words. Contents: a TOC field over Heading 1, with the titles as its placeholder.
- **The icon**: `typeset::renderViewpointIcon` (new) sets one icon with the book's fonts through `drawPovIcon` (the typesetter's icon code, moved out of `typesetBook` into a function both use) and renders it at 300 dpi; PNG, cached per viewpoint and size; `docPr descr` "Chapter told by …". A symbol in no font: no icon, a note.
- **Text**: the document JSON as the ebook reads it (runs with b, i, smallCaps, strike, u, vertAlign in schema order; hard breaks; http/https/mailto links as external hyperlinks); pictures cropped (`cropTo`), shrunk to 3000 px, as inline drawings with `descr` = alt; captions.
- **App**: `exportDocx(book)`: Typeset tools › Save as Word (.docx)… and Book tools › Save as Word (the bar's Import & export group); the design in Typesetting, else the book's saved one.
- **Tested:** studiocore 2,604 (a book with emphasis, a break, a scene break, a list, a picture, a link and a viewpoint: built, read back by `import::readDocx` with its chapters, text and emphasis; off by default no icon; a symbol in no font noted); the file's XML checked with xmllint; opened in LibreOffice and converted to PDF, the six pages looked at. **Not yet opened in Microsoft Word.**

## 0.103.0: the viewpoint icon in print and the ebook (suite 0.180.0, 26 Nov 2026)

Phase 4c (4.6–4.9). CJ's answers (26 Nov): emoji print in a single colour, symbol pictures at print resolution, a Publishing check when a symbol is in none of the book's fonts (never a blank box, no initials instead); off by default for every book, with a one-time suggestion; PDF and EPUB now, DOCX with that export.
- **studiocore `studio/icons.hpp`** (new): `Icon {name, colour, ink, initials, symbol, symbolImage, image}`, `iconOf`, `colourOf` (own, else the timeline's hash for characters and creatures, else the kind's: the app's light palette), `inkOn` (relative luminance > 0.36: dark ink), `initialsOf`, `viewpointOf` (its own, else its first scene's), `titlesStartingWithSymbol`, `withoutLeadingSymbol` (with a variation selector, spaces and `: - | – — ·`).
- **Design**: `povIcon` (false), `povShow` portrait/symbol/initials, `povPlace` above/before/beside, `povColour` full/single/text, `povKey` none/front/back, in the JSON. A preset change keeps them.
- **Source::Section**: `hasPov`, `povId`, `pov`; `snapshot` adds their pictures (sizes from the file when not artwork).
- **Display list**: `Disc {cx, cy, r, ring, rgb}` on `Page::discs`; `GlyphRun::coloured/rgb`; `PicturePlacement::round` and `about`, role "viewpoint". `SetLine` carries discs and pictures, placed with its line.
- **Typesetter**: `drawPov` builds the icon into a line (disc + ink glyphs, ring + coloured initials, a symbol alone, or a round picture with a ring); `Setter::covers` checks every character against the font and the symbol fonts, else `book.missingSymbols` and no icon; `Setter::extent` measures a line for before/beside, which move the heading's first line aside by half the icon and gap. Above: its own lines over the heading. The viewpoint's default ornament (`headerFrom == "viewpoint"`, no picture) is skipped when the icon prints. `addKey`: a "Viewpoints" page, front (after the contents) or back.
- **Output**: `renderPage` draws discs and rings antialiased, coloured runs and round pictures; the PDF draws circles as four Béziers (`circlePath`), round clips, and colours by `fillColour`: grey by luminance for a PDF/X grey interior, CMYK for a colour one, RGB otherwise.
- **Publishing**: viewpoint pictures in the soft/blurred checks by name; each missing symbol a Problem.
- **Ebook**: `Style` takes the pov fields (`styleFrom`); `povIconHtml` → `span.pov` (role img, aria-label "Chapter told by …"), above in `p.povline` or inside the `h1`; the key as a last or first section; the same default-ornament rule.
- **App**: Typesetting › Viewpoint icons (switch, It shows, Where, Colour, A key of viewpoints, and "N chapter titles begin with the symbol"); the one-time suggestion card (`typeset:povHint:<book>`); `offerTypedSymbols` (choiceBox, Undo).
- **Tested:** studiocore 2,596 (the icon, off by default, design JSON, discs and ink, the key, the missing symbol and its Problem, before/beside placement, initials as rings in the ink, the ebook's description and key, the ornament printed once); the pages rendered to images and looked at (above, before, beside, one colour with initials, the key); cross-compiled. **Not run on Windows**; the PDF needs checking in Acrobat and a printer's preflight, and the EPUB in a reader.

## 0.102.0: the icons in Writing and Planning (suite 0.179.0, 26 Nov 2026)

Phase 4b (4.4, 4.5, and 4.1's hover cards).
- `iconJson(entry)`: {colour, ink, image (unless symbol alone), symbol (not drawn ones), symbolImage, initials}. `chapterHeadJson`'s `pov` is that plus id and name; `sendView`'s names carry it as `icon` for the name cards.
- Editor `src/icon.js` (new): `iconFor(icon, name)` → `span.nr-icon` (`--c`, `--ink`, `--s`): the picture (`.face`, ringed in the colour) with `.badge`, or the symbol, symbol picture or initials on the disc; a picture that fails to load falls back to the disc. The viewpoint chip (`.cchip.pov`) uses it at 2.4rem with the name in `.pname` (hidden by `nopovname`, from `viewSettings.povName`, Aa › Viewpoint's name beside its icon; an aria-label "Told by …"). `namecard.js` uses it in `.nc-pic`. CSS in `web/editor.css`.
- `povColour(id)` returns the entry's own colour when set, so lanes, colour-by-viewpoint and icons agree. The corkboard's viewpoint icon is 24 (from 20).
- **Tested:** the editor's 31 tests; the chip's icons rendered in Chromium in light and dark (initials on blue and amber, an ornament, an emoji, a picture with a badge); cross-compiled. **Not run in the app on Windows** (WebView2).

## 0.101.0: the bible's character icons (suite 0.178.0, 26 Nov 2026)

Phase 4a of CJ's combined request (4.1–4.3). 4b (Writing and Planning) and 4c (print) follow.
- **studiocore**: `Entry::colour` ("#RRGGBB" or "") and `Entry::iconStyle` ("" or "symbol") in the page JSON (`colour`, `iconStyle`), carried by `mergeEntries`; `symbol` may be `blob:<hash>` (a picture as its symbol), which `headers::printableSymbol` refuses (screen only) and sync carries (its hash is in the page). Markdown export writes `Colour:`, `Icon: symbol alone` and `Symbol picture: <file>`; import reads them, and keeps a picture symbol when the file names none (an export without pictures), as `Picture` does. Tested in the 0.95 round trip (2,570 checks).
- **The app**: `entryColour` (own, else `povColour` for characters and creatures, the timeline's lanes, else the kind's); `inkOn` (dark ink above relative luminance 0.36, else white); `drawPortrait` now draws a solid disc of that colour with the symbol or initials in `inkOn`, or the picture with `drawSymbolBadge` (a disc of its colour ringed in the surface at the lower right, from 28 DIPs). Every caller (bible, search, Planning, the timeline, the family tree) gets the look. The card's portrait picture also takes the badge, and `symbolAlone` draws the disc instead.
- **Choosing**: entry ⋯ › Symbol… (a small picture via `pickPicture`, a typed character via `askText`, or the old ornament / emoji / drawn menu), Colour… (12 swatches, #RRGGBB, automatic), Its icon shows (picture with badge / symbol alone, the latter only with a symbol); each with Undo.
- **Size**: `Settings::iconSize` (0, 1, 2) → `iconScale()` 0.8 / 1 / 1.3 on the cards (picture 72 × 90 at Medium, card height and width with it), rows (34, from 32), relationship rows (26, from 22) and search (28, rows grow to fit). Settings › Appearance › Character icons.
- Not in 4a: hover cards for names (with 4b, in Writing); the relationship web's and family tree's sizes keep their own.
- **Tested:** studiocore 2,570, ctest; cross-compiled. **Not run on Windows**: the look (contrast in both themes, badges, picture symbols) and the choosers need checking there.

## 0.100.0: tools you can see (suite 0.177.0, 26 Nov 2026)

Phase 3 of CJ's combined request. CJ's choices (26 Nov): a row under the tabs (option A); **one row only**, never two; a hide toggle remembered per workspace (focus mode hides Writing's anyway); groups customisable (reorder, pin, hide).
- **studiocore `studio/toolbar.hpp`** (tested, 24 checks): `Group` (Create, ImportExport, Organise, Check, Settings), `Tool {id, group, rare}`, `Custom {order, groups, pinned, hidden, off}` with JSON; `arrange` (by group, then the writer's order, new tools after in their default order; hidden, rare and group-less tools left out); `move` (swaps within a group, joins the next group across its edge, keeps hidden tools' places); `setGroup`, `togglePinned`, `setHidden` (unpins); `fit` for one row: labels → unpinned to icons → all icons → into More from the end, unpinned first, pinned last.
- **The app** (`studio_toolbar.cpp`): `ToolItem` gains `id`, `group`, `icon`, `rare` (`.in(id, group, icon)`, `.rarely(id)`). The tools lists (`libraryTools`, `bookTools`, `planTools`, `bibleTools`, `chapterTools`) are the one source for the bar, its More menu (everything not on the bar, headings and lines tidied) and the old menu. `toolBar(bar, rect, items)` draws the row (icon and words, ▾ for a tool with its own menu, a dot when pinned, quiet rules between groups, ⌃ to hide) and keeps `bars_[bar]` for the right-click menu (`contextMenuFor` on `tbar:<bar>:<tool>` → `toolBarMenu`). `toolBarOn(bar)` is false with `Settings::toolsAsMenus` or the bar's `off`; callers then draw their `menuButton`, whose items go through `withBarItem` (Show the toolbar). Bars: `library` (under `libraryTabs`), `book` (under the book page's tabs), `plan` (under `planHeader`'s tabs and filters), `bible` (under the kinds, and in `drawWorldStrip` beside the way back), `chapter` (a 42-high row under `drawWritingBar`, which drops its Chapter tools button).
- **Settings**: `toolsAsMenus` and `toolBars` (per bar, only changed ones) in settings.json; Settings › Appearance › Show tools as, and Put every toolbar back as it came.
- **Ctrl+K**: `gatherPaletteTools()` flattens the page's tools list (submenus as "World map › Make a world map…") into `SearchHit` kind 6 with its action, before the search draws or takes a key.
- **Tested:** studiocore 2,567 checks, editor 31, ctest; cross-compiled. **Not run on Windows.** To check there: each bar's look and fit at 100% and 200%, right-click changes surviving a restart, hiding and bringing back, Menus mode, and Ctrl+K running a tool.

## 0.99.0: layouts that follow the window (suite 0.175.0, 26 Nov 2026)

Phase 2c of CJ's combined request, Writing Studio first ("on narrow windows, panels stack or collapse into toggles and toolbars wrap rather than clip; on wide windows, the extra space is used").
- Already responsive before this: `pageTabs` folds tabs that don't fit under More; `actionRow` and `viewSwitch` wrap; card grids (bible, books, worlds, editions, corkboard) work out their columns from the width; the bible's page goes to 1640 across.
- **`drawFrame`** decides in the zoomed space (so a large interface size counts as a narrow window). `kMinPageW` (640): with less than `kWriteSideW + kMinPageW` for the area, `outlineNarrow_` is set and the outline docks only while `outlineDrawer_` is open (not saved; `selectNode` closes it). `kMinCardPageW` (560): when a details card beside the page would leave less, `cardsStacked_` takes `sheetH` (42% of the height, 240–420) off the bottom of `pageRect_` and `cardRect` goes under the page, across it. That works for the editor's and the preview's WebView2 windows, which nothing can be drawn over. Worldbuilding's tool card and Planning's details do the same with their own `under`; the corkboard's popover is unchanged.
- **`toggleOutline()`**: F3 (`CmdSide`), the top bar's button, the search command and F3 from the editor go through it: the drawer when narrow, `settings_.showSide` otherwise. `drawWritingBar` draws the Outline button (`wr:outline`) at its left while the drawer is shut, and says "Tools" instead of "Chapter tools" under 600 wide.
- **Wide**: the Library's shelf pages (worlds, all books, a world, a series, independent books, artwork, Trash) go to 1640 across instead of 1100; a book's page and Settings stay at 1100.
- **Tested:** Studio cross-compiles with MinGW; the native (ctest) and editor (31) tests pass. **Not run on Windows.** To check there: Writing at 200% on a 1366 or 1920 window (the Outline button, the drawer, picking a chapter), F4's details under the page, a bible tool's card and Planning's details under the board when narrow, and the Library on a wide screen.

## 0.98.0: interface size for what's between the bars (suite 0.174.0, 26 Nov 2026)

CJ, after 0.96: the top bar and the side rail should stay as they are; only the window's content should change size.
- **cjui**: the zoom area (see `docs/project/Shared_Infrastructure.md`). The display DPI is no longer multiplied by the zoom; menus and message boxes are no longer zoomed.
- **Writing Studio**: `drawFrame` opens the area `{railW, kTopH, W - railW, H - kTopH}` once the rail is laid out. From there `W` and `H` are the zoomed space's, so every workspace lays out as in a smaller window. Each branch calls `endZoomArea()` before `drawRail` and `drawTopBar`, which take the window's `realW` and `realH`. The drag label is drawn in a second pass of the area. `drawStatusBar`'s "Saving…" note and the toast use `toWindow(pageRect_)`. `placeField`, the title-size edit, `placeEditor`, the preview's place and `showMenuAt` go through `toWindow`. `layoutFont` gives the fields the zoomed size and the top bar's search box `barFont_` at the window's size. Typeset pages are rendered at the display scale times the zoom.
- **Other apps**: the Launcher (the page between the nav and the top strip), Files (the panes, tabs and preview; the drag label, the rename box, item menus, OLE drops and column edges mapped), Capture (the body between the top bar and the status strip; the live preview window, the Notes box, item and scene menus, the snapshot's `uiScale`) and the Browser (its own pages; web pages are placed over the whole area and keep their own zoom).
- **Tested:** the suite cross-compiles with MinGW, and the native and editor tests pass. **Not run on Windows** (Wine won't start here). To check there: each app at 150% and 200%, the bars staying put, clicks and hover in the content, menus at the right place, the text boxes, the writing page and Capture's preview lining up.
- Known gaps: the Browser's boxes on its own pages and Files' rename box keep the window's font size.

## 0.97.0: the writing page's own zoom (suite 0.173.0, 26 Nov 2026)

Phase 2b of CJ's combined request: a zoom for the page apart from the interface's, and a column that uses a wide window.
- **Editor** (`editor/src/zoom.js`, new): `ZOOM_STEPS` (the interface's), `clampZoom`, `stepZoom`, `pageWidth(width, zoom)`. `viewSettings.zoom` (default 1) multiplies `--text-size` and the column's `--page-width`; Fit stays the window's width; **Auto** is `max(44rem·z, min(68vw, 64rem·z))`. The zoom scales CSS variables rather than using CSS `zoom`, so ProseMirror's caret and click positions are untouched. `zoomPage(dir)` is bound to Mod-= / Mod-+ / Mod-Shift-= / Mod-- / Mod-0, to Ctrl+wheel on `#scroller` (non-passive, `preventDefault`) and to Aa's − / + / 100% (`#vm-zoom` shows it). It says "Page N%" in the notice and sends the view like any other change, which the app keeps in `settings_.writingView` on this PC.
- **App**: `WebPane` turns WebView2's own zoom control off (`put_IsZoomControlEnabled(FALSE)`), so Ctrl+wheel and Ctrl +/− never scale the whole view. The view's `ZoomFactor` stays the interface zoom (0.96), so the writing bar follows the interface and the page follows its own zoom.
- **Tested:** editor tests 31 (3 new in `test/zoom.test.mjs`: the steps, the 50–200% clamp, the widths). In Chromium through a stand-in host at 1000 and 1800 px wide: Ctrl+= twice 125% (text 22.4 px, column 880 px; the toolbar stays 14 px), the caret on the text, Ctrl+wheel down one step, Ctrl+0 back to 100%, Aa's Auto and + (the column 774 px at 1000 wide and 1126 px at 1800), the view sent with zoom and width. The app builds with MinGW; **inside WebView2 on Windows it hasn't been checked**.

## 0.96.0: interface size (suite 0.172.0, 26 Nov 2026)

Phase 2a of CJ's combined request: the zoom engine is in cjui for every app (see `docs/project/Shared_Infrastructure.md`).
- **Writing Studio's part.** `ownZoomAt` is true over Planning's corkboard and timeline (pageRect, view 0 or 1, no chapter page open), a map's board, and an open family tree, so Ctrl+wheel keeps its old meaning there. `onInterfaceZoomChanged` calls `layoutFont` (the fields' and title fonts, from `GetDpiForWindow` × `interfaceZoom()`, also right on `WM_DPICHANGED`) and puts the fields back. `WebPane::setZoom` sets the editor's `ZoomFactor` to the interface zoom, at creation too, so the writing bar and text grow with the window. Settings › Appearance › Interface size is `zoomControl`.
- Other apps: the Browser (`ctrlZoomKeysAreApps`, the menu's Interface size submenu, the tab-strip box's font), Files (`ownZoomAt` over the files in Icons and Gallery, the menu's Interface size), Capture (Settings › Appearance), the Launcher (Settings › Appearance).
- **Tested:** the whole suite cross-compiles with MinGW; the native and editor tests pass (unchanged code). Wine would not start in the build environment (it aborts in `wineboot`), so **none of it has been run**; zoom needs checking on Windows: the keys and wheel, the presets and slider, menus and boxes, the window growing, native fields and the writing page at 150% and 200%.
- Still to come: 2b (the writing page's own zoom and a wider column) and 2c (responsive layouts that stack and wrap on narrow windows and use wide ones).

## 0.95.0: the bible and the plan as Markdown (26 Nov 2026)

CJ (project doc `claude/studio-combined-request-2026-11-26.md`): Bible tools › Export as Markdown in the form Import many pages reads, Plan › Export as Markdown, whole or chosen kinds or entries, generated parts optional (his choice: off by default), a lossless round trip.

- **studiocore `studio/bible_markdown.hpp`, `src/bible_markdown.cpp`**: `exportMarkdown(lib, world, book, MarkdownOptions{kinds, entries, generated, picturesFolder})` -> text and (blob, relative path) pictures. The file opens with `kExportMark` (an HTML comment). "# Characters" (by kind, in `entryKinds()` order, entries by name), "## Name", then `Kind:`, `Other name:` (one a line), `How it's said:`, `Symbol:`, `Picture:`, `Header picture:`, `Map:`; parts "### Summary", "### Details", "### Section: <title>" (every section, empty ones too, in order), "### Notes per book" with "#### <book title>" (a later book's label as it was), "### Family" and "### Relationships" ("- <label> → <name> (<kind>)", only links the entry starts, so each link is written once; family by `isFamilyRelation`), "### Notes", "### Spoilers" ("- <key> → <book title>", the `revealed` keys as stored), "### Gallery" ("- path | caption"), "### Map pins" ("- name (kind) @ x, y"). Text parts are written a line at a time with a `\` before a line starting with # or `\`, then a blank line; the reader takes the blank line under each heading and the last two newlines off, so trailing newlines survive. Generated parts (`lib.mentionsOf`, `bible::agesOfEntry`, `bible::excerptsOf`) go under headings with "(generated: not imported)", skipped on import.
- **Import**: `splitPages` sees the marker and returns `exportPages` (one `Batch` each, `exact = true`, the kind from `Kind:`); `importPages` hands exact pages to `importExact`, so `previewImport`, the Update/Replace box and undo work unchanged (both choices do the same). `importExact`: each page's entry by exact name and kind (else made), all made first; fields set to exactly the page (absent text parts empty); notes per book and spoilers by book title (an unknown book keeps a note under its label, a spoiler is reported); pictures, header picture, map, gallery and pins only when the page has them (read from the paths, relative to the file's folder); the links the entry starts replaced by the page's (names not in the bible become entries of the kind given, in `extra`). Unknown lines go in `unread`. `unchanged` counts pages that changed nothing.
- **Plan**: `plan::planningMarkdown`: `planningText` with "Part:", "Chapter:" and "Scene:" lines as "#", "##" and "###" headings (read by their word). Planning's Export the plan menu: Save as Markdown…, Save as a text file…, Copy it.
- **App**: `exportBibleMarkdown` (`studio_paste.cpp`, Bible tools › Export as Markdown…): `choiceBox` for Whole bible / Choose kinds… (a menu of ticks, kept open until Export these) / Just the open entry; then only what you wrote or with the generated parts; a .md save; pictures copied to "<file name> pictures" beside it.
- Tested: studiocore 2543 checks (`testBibleMarkdown095`: an entry with every part, escapes, empty and "Details" sections, a later book's note, spoilers, two kinds of the same name, links of both kinds, gallery, map and pins; exported and imported into the same library: preview and import change nothing and export the same text; one edit comes in alone; into a new library with the same books: the same entries and the same file; kinds, one entry, generated parts without pictures read back with nothing changed. `testPlanRoundTrip`: the Markdown plan imports back unchanged). The app builds with MinGW. **Not checked on Windows**: the export's boxes, menu and save, and importing the file through the app.
- Not carried: the world's own section templates and relationships made up for it (world settings, not entries), the order entries were put in by hand, image boards, and entries in the Trash.

## 0.94.0: fixes from day-to-day use (26 Nov 2026)

CJ's combined request (Phase 1 of five; phases 2 to 5 are interface scaling, visible tools, character icons and chapter dates as formatted text, not built).

- **Plan matching** (`planning.cpp`): `plainPunctuation` (apostrophes and quotation marks of any style left out, dashes as hyphens, any run of spaces one space) feeds `matchKey`. `PlanMatcher` (anonymous namespace) is shared by `importOutline` and `planFit`: it holds **copies** (`Had{id, title, matter}`), not `ManuscriptNode*`. Before, `importOutline` kept pointers from `manuscriptOf` while `createNode` grew `Library::nodes_` (a `std::vector`), so after a reallocation matching read freed memory and could add duplicates in a long book. `isMatterChapter`: a plan part with no part of its name in the book but a front or back matter chapter of that name is that chapter. `parseOutline`: "Matter: front|back" on a part makes it a chapter `outsidePart`. `PlanFit::newParts`/`newChapters` (the same matching, in order); the import question in `studio_plot.cpp` lists them (12 shown, then "and N more").
- **Print tidying** (`typeset.cpp`, `tidyForPrint`, end of `snapshot`): `doc::withoutDraftNotes` on every section; a first heading whose `titleKey` equals the title is dropped; a part directly followed by a same-titled front/back matter chapter (and with no text of its own) is left out. Every export reads `snapshot`, so PDF, EPUB, preview and preflight agree. The review copy strips draft notes itself.
- **Draft notes**: paragraph style `draft` and mark `draft` (`kParagraphStyles`, `kMarks`; editor `STYLES`, mark `span.draft`, `Mod-Shift-d`, command `draftNote`; CSS `p.s-draft` with a DRAFT NOTE label and dashed rule, `span.draft` dashed underline). Right-click item "Draft note (not printed)" with a selection. `withoutDraftNotes` drops them, a paragraph left blank, an emptied list or quotation, and a doubled or trailing space. Word counts still include them. Preflight: "N notes in square brackets will print" (Advice), with an example and up to three chapters.
- **PDF text layer**: `Setter::paragraph` emits the space glyph (style of the word before, never underlined or struck) at each inter-word glue, so the ToUnicode map carries U+0020 and every PDF reader gets words. Before, a line was one TJ with gap adjustments only; pdftotext and pypdf guessed the spaces, Acrobat, Edge and screen readers could not on tight lines.
- **Openings**: `looksLikeDateLine` (≤ 10 words, ≤ 80 characters, a digit or a day/month/season word, no pronoun or common verb, not ending ? ! or a closing quote) and `openingParagraph` (first top-level body/first paragraph before any scene break that isn't blank, a date line or wholly italic, bold or small caps under 120 characters). `withOpening` marks it `attrs.opening`; the typesetter (`Block::opening`, lead-in and drop cap only there and only when `matter == 0`) and the ebook (`blocksHtml` writes `p.first.opening`; `markOpening` looks only for that) both call it. Typesetting explains the rule under the switches.
- **Excerpts**: `bible::quotableText` (paragraphs only; no headings, scene breaks, captions, draft notes or date lines) replaces `plainText` in `excerptsOf`.
- **Import many pages** (`studio_paste.cpp`): `cjui::choiceBox` asks Update (default) or Replace all their text, each explained; the preview lists every section, detail and link lost ("LOSES …"); the last box's buttons name the action, and Update instead rebuilds the preview in update mode.
- **cjui**: `choiceBox(owner, text, title, choices, default, icon)`: named buttons and Cancel, index or -1; `messageBox` and it share `runBox`. Additive; no other app changes.
- Tested: studiocore 2511 checks (`testPlanMatching094`: curly apostrophe and spacing, heading plans with and without Matter, the preview list, a 70-chapter book with a part made first; `testPrint094`: draft notes, the guide's part and heading, contents once, no number, spaces in the opening's text, the lead-in past a date line in print and ebook, date lines told from prose, excerpts, the bracket check). Three older checks that expected words run together ("PartOne") now expect spaces. Editor tests 28 pass. The whole suite cross-compiles with MinGW. **Not checked on Windows**: the choice boxes, the right-click item, the draft-note look in WebView2, and the PDF in Acrobat and Narrator.

## 0.93.0: long confirmations scroll (26 Nov 2026)

CJ: importing and replacing many pages pushed OK off the screen. `cjui::messageBox` (libs/cjui/src/dialog.cpp) now caps the text area to the monitor's work area (height / scale - 80) and clamps the window inside it. When the text is taller, it sits in a bordered paper box, clipped and scrolled by the wheel or Up/Down/PgUp/PgDn/Home/End, with a fade at the bottom, a "More below" note and a thin position mark on the right (no scroll bar, per the house rule). The width grows to 620 when scrolling. `askText` is unchanged. studio_paste.cpp now lists up to 500 changes (was 12, then "and N more"). Shared by every app that uses cjui message boxes. Checked in Wine with 40 pages: the list scrolls to the end and the buttons stay visible.

## 0.92.0: the chapter's opening in Writing (26 Nov 2026)

CJ's request B (project doc `studio-chapter-headers-requests-2026-11-26.md`): the date and header picture on the Writing page, the date clickable, Choose header picture… in the right-click menu and tools, display only, a View switch, the viewpoint beside the date.

- **App** (`studio_headers.cpp`): `chapterHeadJson(node)`: `header` from `headers::resolve` (blob, alt, size, title, tone; or a printable symbol), `date` (calendar dates in the book design's `dateForm`/`dateEra` through `formatDateStyled`, else `storyDayText`, then the time of day; a scene's only when it differs from its chapter's; `dated: false` for an undated chapter), `pov` (the node's, or a chapter's first scene's: id, name, `povColour` as hex, the portrait blob, else a printable symbol, else initials). Sent in `load` as `head`, and as `{type:"head"}` from `sendHead` (called from `drawWritingBar` each frame, sent only when the JSON changed, so Planning's and the details' changes follow). `headerTools(node)`: choose a picture, an ornament, remove, no header, Size, title and the rest… (the chapter's page). `editWhenInWriting` opens the details card with `focusFieldSoon_ = FStoryDay`. Editor messages `editWhen`; `entry` reused. Chapter tools: Open its page in Planning, Header picture ›, When it happens…. The text's right-click items gain Choose header picture… (shown after the menu closes through `kHeaderTimer`). `drawNodePanel`: WHEN IN THE STORY (FStoryDay, FTimeOfDay in calendar dates, FWhen).
- **Editor** (`editor.html`, `editor.css`, `editor.js`): `#ctop` holds `#cpic` (the picture from the objects host), `#corn` (the ornament), `#title` and `#cmeta` (chips): a column ordered by `title-above|below`, a grid with the title over the picture for `title-over` (`tone-dark` brightness .42 and a white title, `tone-fade` .3 opacity), `size-band` 3.2:1 cover, `size-full` at most 24rem, `size-ornament` 28%. `setHead(h)` builds the chips (the viewpoint's face or symbol ringed in `--pov`, set through CSSOM under the page's CSP; the date, or "Not on the timeline"), sending `entry` and `editWhen`; the caret is placed again when the head or its picture changes. `VIEW_DEFAULTS.heads` (true) and the Aa menu's Show dates and header pictures toggle `.noheads`. None of it is in the document, so counts, hints, checks and exports are untouched.
- Tested: the editor in Chromium (a band with the title over it and the portrait and date chips, an ornament with initials and Not on the timeline, a full picture with the title above and a numeric date, the chips sending `editWhen` and `entry`, the switch hiding it and sending `heads: false`); editor tests 28 pass; in Wine (no WebView2) Chapter tools' new items and When it happens… opening the details at the date. The editor inside the app needs Windows.

## 0.91.0: scene-break pictures, described headers, print checks (26 Nov 2026)

CJ's chapter-header requests 4 and 5 (project doc `studio-chapter-headers-requests-2026-11-26.md`).

- **Typesetter**: `Design::sceneBreakBlob` (design JSON `sceneBreakBlob`, checked as a 64-digit hex name); `snapshot` adds the book design's picture to `picturePaths`. `addSceneBreak(where)` sets a `Flow::Picture` a fifth of the text's width, at most three lines tall, centred, for both a scene page and a scene-break block, else the mark; an unreadable picture warns and falls back. `PicturePlacement::role` ("header", "scenebreak"). **Ebook**: `Style::sceneBreakBlob`; `buildWith` swaps each `hr.scene` for `div.scenepic role=separator aria-label="Scene break"` with an empty-alt picture, so the EPUB takes the picture through its usual URL.
- **Checks** (`publish::preflight`): `Source::colourPrint` (set by `editionSource` from the edition). Header and scene-break placements are checked by name (a chapter once, the scene break once): under 150 ppi a Problem, under 300 Advice, with the figure; the generic count leaves them out. In a print edition without colour, decoded header and scene-break pictures with a mean channel spread over 24 are listed as Advice. Outside print editions, chapters whose header picture has no `alt` are listed as Ebook Advice.
- **cjui** `askText(owner, title, text, value, okLabel)`: the message box with an EDIT line (themed with `WM_CTLCOLOREDIT`), Enter keeps, Esc cancels.
- **App**: `headerChooser`'s Describe it… / Change the description… (`askText`) and a line saying whether it's described. Typesetting's design card: SCENE BREAKS with a preview (the mark or the picture), six marks as buttons, Your own mark… (`askText`), Choose / Change the picture… (`pickPicture`), Remove the picture.
- Tested: studiocore 2384 checks (The Forge's 300-pixel picture across the text named as blurred; undescribed headers named with Ashes; a red header in a grey paperback noted, not with colour, no ebook check in print; the scene-break picture kept in the design JSON, found by `snapshot`, set once within its limits, the ebook's `div.scenepic` and no `hr`). In Wine: Describe it… typed and kept, the scene-break marks and a picture chosen, Publishing's checks for The Grey Wanderer (two soft headers at 176 ppi, the colour note). The ornament marks drew as boxes in Wine's UI font; on Windows the symbol fonts cover them.

## 0.90.0: a chapter's own page in Planning; notes (26 Nov 2026)

CJ (project doc `studio-chapter-page-request-2026-11-26.md`, with his answers): a page per chapter and scene, opened by a click (the panel on a right-click, or the other way round by a corkboard switch), its opening as the book sets it, a strip of facts, notes as a new field, scene cards, the text folded, ‹ › through every card, links to the bible, threads and beats.

- **studiocore (planning)**: `nodeNotes`, `nodeNote`, `setNodeNote` (setting `nodenotes:<book>`, blank removes). `OutlineItem::notes` from "Notes:"/"Note:" lines (a paragraph each); `outlineText` writes them before the synopsis; `importOutline` replaces them like the rest of a node's plan. `bible_export`: `PlanRow::notes`, a `.pnotes` block on the Plans page and an italic Notes: note paragraph in the PDF's plans.
- **App** (`studio_planpage.cpp`): `PlanState::page`, `pageScroll`/`pageContent`, `pageTextAll`, `panelOpen`. `clickOpensPage` (plan pref `click`: page, the default, or panel), `cardClick`/`cardOtherClick` (the card's hit; `contextMenuFor` on `pl:card:`), `selectQuiet` (the card's title, synopsis, status and viewpoint edits select without the details), `openPlanPage`, `closePlanPage` (Esc too), `planPageOrder`/`stepPlanPage`. `drawPlanPage` replaces the views and the details while open: Back, where it is (a scene's links to its chapter), ‹ ›, Open in Writing; the opening from `headers::resolve` (picture with the title above, below or over it, darkened or faded; a symbol; or the title), the title an edit in place (`plp:title`, FName, reverting with `updateNode`); fact chips (date chip, moon and time; viewpoint portrait ringed in its colour, with Open their page / Change; place with its kind mark, likewise; status menu; words with a progress ring); then two columns from 860 DIPs: synopsis (FSynopsis), Notes (FNotes, loaded and committed for `Focus::Node`), scene cards, the text from `doc::plainText` (four paragraphs, Show all) on the left; When (FStoryDay, FTimeOfDay, FWhen), Target (FTarget), who's there as portraits (right-click to take one out), `cardThreads` and Open thread links, beats (to Structure), and `headerChooser` for chapters. `panelRect_` is the page while it's drawn, so `panelField` places boxes there; a box partly out of view draws its text and, on the page, a click scrolls it into view and focuses it (`focusFieldSoon_`). The corkboard's Click opens switch, the hint line, and the quick details' Open as page.
- Tested: studiocore 2373 checks (notes set, read, written as two Notes: lines before the synopsis, kept through an import of the plan, the Plans page's block, blank removing). In Wine on The Grey Wanderer: The Forge's page from a click (Sunset over the title, the chips), a note written and kept across › and ‹, Back, the quick details from a right-click on The Storm Wall, two scenes added and shown as cards, a scene's page with its chapter link.

## 0.89.0: chapter header pictures (26 Nov 2026)

CJ (project docs `studio-chapter-headers-requests-2026-11-26.md`, answers `studio-chapter-headers-answers-2026-11-26.md`): a picture or ornament above, below or behind a chapter's heading in the PDF, ebook and web; per chapter, book and part defaults, by viewpoint, front and back matter. Scene-break ornaments and print checks follow in 0.91, dates and headers in Writing in 0.92 (the chapter page is 0.90).

- **studiocore `studio/headers.hpp`**: `Header` {blob, symbol, size full|band|ornament, title above|below|over, tone dark|fade, alt, none}; `BookHeaders` {chapters, parts, nodes} in the setting `headers:<book>` (`read`, `write`, JSON with bad values put right). `resolve(lib, node, b)`: a node's own (none: nothing); a part: the parts' default; front and back matter: only their own; a chapter: its viewpoint's (its own, else its first scene's) `Entry::headerBlob` (page JSON `header`, kept by merges) sized like the chapters' default, else that character's symbol as an ornament when `printableSymbol` (not `icon:`), else the chapters' default. `blobsUsed`.
- **Typesetter**: `Source::Section::hasHeader`, `header`, `headerFrom`, `viewpoint` (filled by `snapshot`, pictures added to `picturePaths`). `addHeader` after the heading (and date) is set: a symbol is a centred line at 2.4× (the symbol fonts cover it); a picture is a `Flow::Picture` the text's width (at most 45% of the page), a 3.2:1 band cropped from the middle, or 28% wide (at most 6 lines). Below: rotated in before the heading; above: after it; over: the heading's lines (and spaces) are taken out into `Flow::over` and the picture made tall enough for them, cropped to fit. The sink is 2 lines over a full or band picture, 3 less with an ornament. Display list: `GlyphRun::light` (white) and `PicturePlacement::tone` (1 darkened ×0.42, 2 faded to 30%). `renderPage` tones the pixels and blends light runs in white; `writePdf` keys images by blob and tone (never passing a toned JPEG through), and switches `1 g` and back for light runs (PDF/X-1a keeps grey or CMYK pictures, no transparency).
- **Ebook**: `headerHtml(h, src, heading, baked)`: `p.ornament` (aria-hidden) before or after the heading; `figure.chead size-* title-*` before or after it; over: `div.chead.title-over.tone-*` with the heading in `.overtitle`. An empty description is `alt="" role="presentation"`. CSS for each, with CSS filters for tones unless `baked`. `buildCropped(..., toned)`: the EPUB writes the darkened or faded picture as its own JPEG (`images/h<blob>-<tone>.jpg`) and marks it baked.
- **Review copy**: each chapter's `head` (its header with an empty `h1` the page fills with the title). **Plans page**: `PlanRow::headBlob`/`headSymbol`, a 120 × 38 picture or the ornament beside the title.
- **App** (`studio_headers.cpp`): `pickPicture` (Artwork newest first, or a file added to it), `headerChooser` (a preview of the opening, where it comes from when not chosen here, Choose a picture / Symbol (ornaments and emoji, no drawn symbols) / Remove or Use the default / No header here, Size, The title, Over the picture), `chooseViewpointHeader`. Typesetting's design card: CHAPTER HEADERS with Chapters | Parts (`ts_.headerTab`). Planning's details: HEADER PICTURE for chapters and parts. ⋯ on a character's or creature's page: Chapter header picture… and Remove. `chooseSymbol(..., drawnToo)` gains An ornament (✧ ✦ ❦ ❧ ✠ ☙ ⁂ ✵ ✶ ❖ ◆ ☽ ☀ ⚜ 🗡).
- Tested: studiocore 2364 checks (`testHeaders`: nothing chosen gives only viewpoints'; Tom's picture, Sarrah's ✧, a drawn symbol not printing; book and part defaults, an own faded band, a chapter opting out, the prologue's ornament above; JSON round trip and repair; typeset pages: full width below the title, the band cropped with ink title inside it, the part's white title on a darkened band, the opted-out page bare, ornaments as type; pixels of the darkened band and the white title; four images in the PDF/X; the ebook's figures, over and ornaments, alt text; the EPUB's toned files and baked markup; the review copy's head; the Plans page's picture and ornament). In Wine: Typesetting's design card choosing Sunset from Artwork as a band, the title over it darkened on The Grey Wanderer's Chapter One, Planning's details showing it as the book's header, the symbol menu.

## 0.88.0: icons on small links, the year as a strip, status rings, drawing only what shows (26 Nov 2026)

CJ chose the next four after 0.87: icons on small links, the year as a strip, status badges in Writing, more speed work.

- **cjui**: `AppWindow::linkButton(id, x, y, label, action, f)` draws a small link as icon and words, the icon alone (words as tooltip) or the words alone, by `labelStyle()`, and returns its width; `linkText` hands a label with an icon to it under IconsOnly. `iconFor`: New world, New book and New series name what's new (World, Book, Library) rather than three plus signs. **Culling**: `Gfx` keeps the view (the target's size, set in `begin`) and a stack of clips (`pushClip` intersects); `Gfx::culled(r)` is true for a rectangle wholly outside the innermost; `fill`, `stroke`, `fillRounded`, `strokeRounded` skip culled rectangles, and `text`/`textSized` still lay out (the height is returned and the layout cached) but draw only when the text's extent shows; `softShadow` returns early for a culled card.
- **studiocore**: `cal::Holiday::symbol` (JSON `symbol`; the text form's `| symbol: X` at the end of the line, read by `rfind`), kept through the calendar maker.
- **App**: `drawSymbol(symbol, r, ink, fallback)` (an emoji, `icon:<name>`, else the fallback icon) and `chooseSymbol(current, none, pick)` (emoji including festival ones, and the drawn symbols), shared by pages (`chooseEntrySymbol`) and holidays. The calendar maker has a symbol button per holiday (`cal:hsym:i`); month cells and the wheel draw it. `WorldState::yearStrip` with a Wheel/Strip control on The year: months as segments as wide as their days in their season's colour (click opens the month), holiday symbols with ticks, the first moon's full and new moons and eclipses above, each book's span below in `povColour` (its title inside when it fits, else beside), the story's now as a line, the key in a row. Writing's outline: the status dot is a ring (outline empty, draft a third, revised two thirds, final full) with "Status · N of M words". The bookshelf: a progress ring on a cover's top-right when the book has a target (drawn without a hit area, so the cover stays one click). Planning cards' date and place select the card. The entry page's "On this page" links stay words in every label style (they name the page's parts). Five action rows in the bible and Review go through `linkButton`.
- Tested: studiocore 2297 checks (a holiday's symbol through JSON and the text form). In Wine: Writing's outline rings, the bookshelf ring on Dragonfall, Ada Wren's page and the Library with icons only, the Gregorian year as a wheel and as a strip (the holiday's star, the moons and the eclipse, The Envoy of Telvana and The Grey Wanderer's spans, the now line), the bible scrolled and the corkboard after culling. Frame times scrolling the bible's cards in Wine: median 21 ms, 90th percentile 48 ms.

## 0.87.0: the visual pass, and faster drawing (26 Nov 2026)

CJ (project doc `studio-visual-requests-2026-11-26.md`): more visual and less text-heavy; icons where words are, kinds as symbols, pictures on pages and links, relationships as a map, planning cards, a place map, calendar visuals, a visual timeline, status at a glance, all readable (tooltips, text alternatives, colour never the only signal, light and dark); and frame-rate work.

- **cjui**: new icons (Calendar, Moon, Clock, Flag, Scroll, Paw, House, Mountain, Shield, Gem, Star, Speech, People, Tree, Web, Thread, Warning, Timeline), `iconName`/`iconNamed`/`symbolIcons`, more words in `iconFor`. `LabelStyle` (Both, IconsOnly, WordsOnly) with `setLabelStyle`: `calmFace` draws the icon alone (the words as its tooltip) or the words alone; `AppWindow::buttonWidth(label)` sizes buttons for the style (the Studio's hand-measured buttons use it); menus draw each item's icon in the gutter (their words stay). `Gfx::drawImageRounded` (a bitmap brush over a rounded rectangle, cropped nearer the top for portraits); `CachedImage::small` (a copy at most 192 px, made when the picture is loaded) drawn whenever the picture is shown no bigger, by `drawImage` too. Text in colour fonts (emoji) is drawn in colour (`D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT`).
- **Text layout cache** (`Gfx::layoutWith`): layouts keyed by format, words, box (quarter DIPs) and options are kept and handed out with a reference; ones unused for four frames are dropped every 16 frames, all when the sized formats are dropped. In Wine: the Library idle frame 46 to 13 ms, the bible's cards 90 to 47 ms, the corkboard 50 to 30 ms.
- **studiocore**: `Entry::symbol` (page JSON `symbol`: an emoji, or `icon:<name>`), kept by merges. The character template has Born, Died, Ageless and Appears.
- **App** (`studio_visual.cpp`): `entryKindColor`, `entryKindIcon`, `drawPortrait` (picture, else symbol, else initials, on an opaque disc of the kind's colour), `drawKindMark` (the kind's icon on its colour, with the kind as tooltip), `chooseEntrySymbol` (emoji and drawn symbols; ⋯ › Symbol), `drawMoonDisc`, `drawDateChip`, `drawProgressRing`, `drawYearWheel`. Used in: kind tabs (`PageTab::icon`), cards (kind mark before the kind; portrait or symbol; rounded pictures), list rows, members, the creature and family trees, the entry page's picture slot, search results (portrait and kind mark), Checks' chips, relationships (list: label colour, portrait, kind mark; web: `WorldState::relView`, `relHidden`), planning cards (status badge, date chip with the first moon, viewpoint portrait ringed in its colour, who's there as up to three faces and +N, threads as stripes, the place's kind mark and name), timeline lanes (portrait) and event flags (symbol), the books strip above the timeline (calendar dates; each of the world's books overlapping the stretch as a span in `povColour`, this one outlined, the others opening their Planning), the calendar's "The year" tab (`calMode` 2: months as arcs of a ring in their season's colour, holiday stars, full and new moons and eclipses of the first moon, each book's span as an inner arc, the chapter open in Writing as a needle; a key beside it), map pins (a head with the place's symbol; nested pins for places inside another pinned place, joined by dotted lines; the Located in chain in the tooltip), Bible tools › World map (setting `worldmap:<scope>`: use any entry's map, or make a realm for it), Checks' count in Bible tools when it's current, progress rings in Planning's header and the book page, and the import note's symbol line. Settings › Buttons and menus show (`Settings::labels`); with icons only the rail shows icons alone.
- Tested: studiocore 2293 checks (the symbol kept, reopened and merged). In Wine, light and dark, icons only and both: the bible's tabs and cards, Aaliyah's relationships as a list and a web, Dragonfall's corkboard, The Envoy of Telvana's timeline with The Grey Wanderer's span and Maren's lane, the Gregorian year wheel with its moons, eclipse and The Envoy's span, Highcliff's map as the world map with symbol pins, Bible tools' icons; frame times as above.

## 0.86.0: ages from the calendar; time, age and capitals Checks (26 Nov 2026)

CJ's requests 7-9 (project doc `studio-requests-2026-11-26.md`; answers in `studio-ages-answers-2026-11-26.md`: Born: or Birthday: with a Born: year; the worked-out age shows, Checks flags a typed Age that disagrees).

- **`ages.cpp`** (`studio::cal`): `birthOf(c, entry)` reads Born (a whole date, or a year alone: `about`), Birthday with a Born year, Died, Ageless (also an Age of "ageless"), Appears / Apparent age, and the typed Age. `agesAsOf(lib, c, book)`: the setting `ages-as-of:<book>` (a date in the calendar's words), else the first chapter or scene in reading order with a calendar date. `agesThroughBooks`: per book in calendar dates where they're born by the as-of day and not dead: `ageAt` (years by plain year, month index and day, so eras, month 0 and years before the first era count alike; a year alone by plain years), and the next birthday (clamped to the month's length) when it falls by the book's last dated chapter, with the first chapter dated on or after it (a scene names its chapter). `ageText`: "23, turns 24 during this book (5 Bloomtide, in “The Wall”)", "about 23", "25". `ageDisagreement`: the typed Age's first number against each book's age to age-by-the-end (±1 for about).
- **Checks** (`continuity.cpp`): `FactIssue::worked`/`note` for a typed Age that disagrees; a sentence's "N years old" is compared with the worked-out ages for that book when there are some (else the typed Age, as before). `GapIssue` (`gaps`): for each book's chapters in reading order with a timeline day (own, else first scene's; calendar days, or story units as days), the opening (two sentences, 300 characters) is read by `gapWords` (the next/following day or morning; "[qualifier] N unit(s) later / afterwards / had passed / went by", "after N units": days, nights, weeks, fortnights, months, moons, seasons, years, winters, summers; qualifiers over, more than, just over, almost, nearly, less than, about...; a few, several; units from the calendar's week, mean month and mean year) and checked against the days since the chapter before; the gap is put in words with both dates. `CapsIssue` (`capitals`): each entry's name and other names with a capital (leading "the" off, 3+ characters, not a very common word such as Will or Hope), found whole-word in each chapter's text ignoring case, longest first, reported where a word the bible capitalises starts in lower case, per name with a count and the first sentence.
- **Bible export**: `agesOfEntry(lib, view, entry)` (a reader's guide cut at its book; Ageless or "Looks N" alone); the website's entry page and the PDF's entry have an Age section.
- **App**: `drawEntryDates` lists each book's age (or Ageless / Looks) and notes a typed Age that disagrees; Checks has TIME BETWEEN CHAPTERS (Show it, Open the timeline, It's fine) and BIBLE NAMES WITH THE WRONG CAPITALS (Show it, Change to … everywhere via `review::replaceName` in each book, Open, It's fine), and a fact's `note` is shown as written; Plan tools › Ages in the bible: the first chapter with a date, or as of any dated chapter.
- Tested: studiocore 2287 checks (`testAges`: a month 0 of its own, two eras and a time before them; a birthday in book one's second chapter; a chosen as-of date; a year alone; a Birthday in month 0; across eras and from before the first era, dead before book two; Ageless and Looks; the website, the PDF and a reader's guide; the typed Age, the text's forty, "over a year later" and "the next morning" flagged and "ten days later" not, the mimic; `gapWords` on its own). In Wine: Maren Ashdown's page with her age in The Envoy of Telvana and the note, and Checks with the Age fact and the two new sections.

## 0.85.0: plans that round-trip, quotes by text, chapter dates (26 Nov 2026)

CJ: export the plan in the form Import planning reads, so it can be edited and imported again without losing Writing's changes; a per-book choice for quotes from chapters whose text names a character when nobody is chosen; how dates show in typeset books and the bible (he chose: print each chapter's date in books too).

- **Round trip** (`planning.cpp`): checked by `testPlanRoundTrip` (a plan with a part, front matter, a scene, viewpoint, place, cast, threads, a beat with notes, calendar dates with a clock and a named time; then Writing renames a chapter, gives it a two-paragraph synopsis and a status, makes the prologue front matter and adds a chapter after the part; export, import into the same book: nothing changes, the text is the same; into an empty book: the same plan). Three things were lost: `outlineText` now writes "End of part" before a top-level chapter after a part (`parseOutline` sets `OutlineItem::outsidePart`; `importOutline` clears the part), "Matter: front|back" (`OutlineItem::matter`, set only when given), and "Beat note: <beat>: <line>" after "Book structure:" (one line each; `importOutline` replaces the notes of each beat named).
- `cal::rereadPlanDates` starts a timeline going into calendar dates at the earliest date read, not the first in the JSON's order (the stored order is by id, so a test failed now and then).
- **Quotes** (`bible_export`): `excerptsFromText` / `setExcerptsFromText` (setting `excerpts-from-text:<book>`). With it, a chapter or scene with no viewpoint and nobody in Who's there gives an excerpt when its text names the entry; still three a book, in manuscript order. Plan tools › Quotes in the shared bible.
- **Dates**: `cal::formatDateStyled(c, d, form, era)` ("words", "numbers" or "" for the calendar's; "abbr", "name", "none" or ""). `typeset::Design::chapterDates`, `dateForm`, `dateEra` (in the design JSON); `Source::calendar` and `Section::dated`/`calendarDay` (filled by `snapshot` when the timeline counts in calendar dates: the chapter's own day, else its first placed scene's). The typesetter sets the date in italic, centred, a line under the heading; `ebook::Style` carries the same and `build` adds `p.chapdate` after the `h1`. Typesetting's design card: "Each chapter's date under its heading", Dates written (two examples from the book's own calendar), The era (Short, Full name, None), an example; a note when there's no calendar or the timeline isn't in calendar dates. `bible::Options::dateForm`/`dateEra` (and `ShareState`, kept with the rest) style the dates in the bible's plans; Share the bible has a DATES row when the world has a calendar.
- `onWheel`: Typesetting's design and Preview's reader's settings, drawn as a card at the right since 0.71, scroll their own `sideScroll` over the card (they didn't, so the switches and margins below the window's foot were out of reach).
- Tested: studiocore 2233 checks (the round trip; the quotes choice on one book only; `formatDateStyled` three ways; chapter dates off by default, on in words with the short era and in numbers with the full name, the design JSON, the ebook's `chapdate`; the plan-then-calendar test six runs in a row). In Wine: the design card scrolled to the new switch, The Envoy of Telvana's Chapter One with "4 Month zero 1926 New era" and then 04/00/1926; Plan tools' quotes choice kept for the book; Share the bible's DATES row.

## 0.84.0: imports that say what they'll do (26 Nov 2026)

- `paste::relationFor` tries the label's other number before giving up: the last word (or the first word of an "… of" phrase) in the singular and the plural, with -ies/-y, -es, -is/-es (nemesis) and child/children, wife/wives.
- `parse` puts a "Label: value" line whose label is a relationship between people (`isPersonRelation`: family, partners, friends, enemies, rivals, allies, mentors, students, love; not "Family" or "Relatives" alone) into `relations` wherever it stands, except in Notes, Spoilers and notes per book. "Relationship", "Relation" and "Connection" are headings for the Relationships part. Lines after the page began that land nowhere are kept in `Page::unread`, passed through `Report::unread` to `Import::unread` as "Name: line".
- `importPages` records, after each page is applied, the links of its entry of every kind the page lists (`said`). After all pages, any of those a later page removed is added back and counted in `Import::linksKept`: Vennik's "Enemy: Ralos" survives Ralos's "Enemies: Sam".
- `paste::previewImport` copies the database with `Library::copyDatabaseTo` (VACUUM INTO) into a temporary folder, opens it, runs `importPages` there and compares each touched entry with the real one: sections with text that go, detail lines whose label goes, links that go ("Enemy of Ralos"), renames, merges and removals. The folder is removed afterwards; the library isn't touched. The import window shows the result in its confirmation when any page matches an entry already in the bible.

## 0.83.0: a plan replaces threads and structure too (26 Nov 2026)

CJ: importing a plan replaced chapters but kept the book's old threads and structure when the plan had none (Alvora: The Fall of Valona kept ten threads and the Scion's journey from an earlier import under a plan with three threads and no structure line). Clear them like blank chapter details, and name what went.

- `plan::importOutline`: an outline with chapters and no "Book structure:" line clears the book's structure (template, beats and notes); its name is `OutlineImport::removedStructure`.
- `plan::importPlanning`: when the text has an outline, threads it doesn't list (a chapter's Threads: line or a Thread: block) are removed after the import, with their tags; their names are `PlanningImport::removedThreads`. A text of threads or structures alone removes nothing. `any()` counts both.
- App: the Import planning question says threads the plan doesn't list and an unnamed structure are removed; the note names the removed threads and the structure, with how to keep one ("Book structure:").
- Tested: studiocore 2160 checks (`testPlanReplacesThreads`: four threads and Three acts, then a plan listing Crown on a chapter and Dawn in a block: Ash, Embers and Sea removed with no tags left, the structure cleared and named; a plan naming the structure keeps it; threads alone remove nothing). In Wine on The Grey Wanderer: the question, and the note naming two removed threads and My structure.

## 0.82.0: excerpts from Planning's chapters only; plan dates read in the calendar, again when it changes; the target book named (26 Nov 2026)

CJ: excerpts only from the chapters Planning puts a character in; a plan's When dates ("4 Bloomtide 2033 TA" in the Alvoran Reckoning) showed as Day 0 after importing the calendar and the plan; read them in any form the calendar reads, read them again when the calendar is imported or changed later, keep unreadable ones as words and say so; and Import planning once went into the wrong book, so name the book and warn when the plan's chapter titles mostly don't match.

- **Excerpts** (`bible::excerptsOf`): only chapters and scenes whose Who's there (`nodeCast`) or viewpoint is the entry; the text fallback is gone. In such a chapter the passage that first names them, or its opening lines when the text doesn't name them.
- **Plan dates** (`plan::importOutline`): a date read from a When line is kept as written in the node's timeline JSON (`date`); `OutlineImport::datesRead` counts them. When words with a digit and a letter or a date mark (/ - .) that weren't read as a date (no calendar, or one that doesn't know the month or era) stay as `when` words, off the timeline, and are listed in `OutlineImport::unreadDates` ("title: words"). Never Day 0.
- `cal::rereadPlanDates(lib, book)`: a node with `date` is put on that date again in the current calendar; one with no day whose `when` words start with a date (up to a ; or ,) is placed, the rest kept as words. The timeline goes into calendar dates (start = the first date) the first time. `saveWorldCalendar` runs it for every live book of the world without its own calendar, `saveBookCalendar` for the book; so importing, making or changing a calendar reads plans again. The app's `setStoryTime` keeps `date` while the card's day is unchanged, so a card the author moves stays where they put it.
- **Import planning** (`studio_plot.cpp`): the question is asked for any plan with chapters and names the book ("Import this plan into “Shards of Light”?"). `plan::planFit(lib, book, text)` counts the plan's chapters whose title, or `matchKey` (not a number alone), is one of the book's chapters'; when the book has chapters and under half of two or more match, the question warns (with a warning icon) that it may be meant for another book. The note adds how many dates were read and lists those that weren't, with what to do.
- Tested: studiocore 2147 checks (`testExcerpts` reworked: only cast and viewpoint chapters, a chapter not naming him by its opening, three a book, a reader's guide; `testPlanCalendarDates`: words, numbers with the era's full name, a bar before the era, a comma's words kept, an unknown month reported and kept; a month put in before and the dates read again at the same distance; a calendar that learns the month placing it; a plan imported before the calendar read when the calendar is saved; plan fit by titles 5/5 and 1/5). In Wine: the question naming The Grey Wanderer and warning that 0 of 3 titles match; the note with one date read and one kept as words.

## 0.81.1: wider days for times of day (26 Nov 2026)

CJ: a time of day moving a card along its day wasn't noticeable enough (a fitted day could be 36 px, under a card's width). He chose wider days.

- `drawPlanTimeline`: `anyTimed` is set when a placed card (calendar dates, a clock or named time) or a placed story event has a time of day; then the fitted width of a day is at least three cards and their gaps (`3 * cardW + 24`, 420 px) instead of 36–220, and the timeline scrolls along (Shift+wheel) when it's longer than the page. Zooming still overrides it.
- Tested in Wine: The Grey Wanderer's days fitted at 420 px, a chapter at 14:30 drawn 60% of the way across its day, one with no time at its start.

## 0.81.0: excerpts in the shared bible; times of day on the timeline (23 Nov 2026)

CJ asked for short excerpts from the books where characters appear, based on Planning, in the bible's PDF and website (answers in the project doc `studio-bible-excerpts-answers-2026-11-23.md`: Who's there with the text as a fallback, the naming sentence and the next up to about 60 words, up to 3 a book, a reader's guide up to its book), and for a time of day to nudge a card along its day on the timeline.

- **bible_export**: `Options::excerpts` (default on). `excerptsOf(lib, view, entry, texts)`: characters and creatures only; the bible's books in reading order (a reader's guide cut after its book); in each, chapters and scenes in manuscript order, up to three: one whose own Who's there (`plan::nodeCast`) or viewpoint (`povId`) is the entry, or, where neither is chosen, one whose text names it; one whose Who's there or viewpoint is set to others is passed over. The passage: the first span `findNames` gives for the entry in the node's plain text (`texts` caches `doc::plainText` per node for the whole export), then `excerptAround`: the sentence holding it (sentence ends at . ! ? or an ellipsis followed, after closing quotes, by a space; abbreviations such as Mr. and initials don't end one; a paragraph break does) and the next in the same paragraph, at most 60 words, starting ten words before the name with an ellipsis when it falls late in a long sentence, an ellipsis where it's cut. `where` is the node's title (a scene's with its chapter's). The website's entry page: "In the books" after Appears in, a `figure.excerpt` per excerpt (blockquote, italic with an accent rule; figcaption: the book in italics · where). The PDF: "In the books" with an epigraph paragraph and an attribution per excerpt. Both in a reader's guide too.
- **App**: Share the bible's "Excerpts from the books" chip (`ShareState::excerpts`, kept with the rest; offered for a reader's guide too).
- **Timeline** (`drawPlanTimeline`): in calendar dates a card's time of day (clock or named, `timeSortKey`) moves it along its day by that fraction of the day (`dayFraction`), and a story event's too; the day kept stays whole, and labels floor it.
- Tested: studiocore 2116 checks (`testExcerpts`: a passage with Mr., with curly quotes, a long sentence cut with the name kept, a paragraph's last sentence; Planning's cast keeping a named chapter out, an unchosen one counted by the text (the last name alone), the viewpoint, three a book; a creature and a place; a reader's guide; the website's figure and the PDF's epigraph, none when switched off). Against the Wine test library: Ada Wren's excerpt from Dragonfall's The Ledger, the page checked in Chromium. In Wine: the chip in Share the bible; a chapter at 14:30 drawn just past the middle of its day.

## 0.80.0: times of day, count-down eras, dates as numbers (23 Nov 2026)

CJ asked for eras that reset year numbers (each already starts at 1; his answers asked for the era written in the Dates line, a date followed by "| Era", eras counting down, and numeric dates such as 01/00/01 in every order), and for times of day (morning, midday, afternoon, evening, night...) in Planning and on calendar entries: the calendar's own list, used by planning cards, story events, holidays, eclipses and dates in the bible. Both in one release.

- **calendar.hpp**: `Era::countDown` (its years count down to the next era's start, the last being 1; `eraYear`/`plainYear` through `nextEraStart`; with no later era it counts up and `problems` says so). `Calendar::numeric`, `separator` (/ - .) and `eraStyle` ("abbr", "name", "none"). `formatDate`: numbers as dd/mm/yy in the calendar's order, day and month two digits, the month as numbered (00 for month zero), the year at least two; then the era as the style says (`eraTag`). `formatYear` follows the style; `yearWithEra` (always the abbreviation) for calendar text that must read back. `parseDate` takes an era off the end first (any era's or the before-era's name or abbreviation, longest first, after a space, a digit or a `|`), treats `|` as a separator, and reads a date with no era as a year of the latest era when the style is none.
- **Times of day**: `DayPart {name, start}` in `Calendar::dayParts`; `defaultDayParts` (Dawn 5, Morning 7, Midday 12, Afternoon 13, Evening 18, Night 21, scaled to the calendar's day), given to calendars without the key (JSON) or line (text). `TimeOfDay {minutes, part}`; `dayPartAt` (the last running on round midnight), `dayPartNamed` (exact, or a unique start of 3+ letters), `parseTimeOfDay` ("14:30", "2:30 pm", "dawn", "at dusk", "in the morning"; a lone number isn't a time), `timeOfDayText`, `timeSortKey`, `dayPartsText`/`parseDayParts`, `parseDateTime` (a date then a time after a space, a comma or "at"). `Holiday::time`, `Eclipse::time` (and `EclipseOn::time`), `DatedFact::time`; `eventTime`/`setEventTime` keep a story event's time beside its day in `timeline:<book>` (`setTimelineEvent` now keeps other keys).
- **Text**: `Era: … from year 1, counting down`; `Holiday: Founding Day on 3 Frostmoon at dusk | notes`; an eclipse ending `at midnight`; `Times of day: Dawn 5:00, Morning 7:00, …` (or `none`); `Dates: dd/mm/yy | era` (words or `dd`/`mm`/`yy` in any order with / - or .; `01/00/01 (day month year)` read too; `| era`, `| era name`, `| no era`). JSON: `countDown`, `numeric`, `separator`, `eraStyle`, `dayParts`, `time`/`part` on holidays and eclipses.
- **Plans**: a node's named time is `part` in its timeline JSON; `Time:` in plan text is always read against the book's calendar (a clock time, else a named time, else words for when); `outlineText` writes `Time: morning`; the shared bible's plans add it.
- **App**: the maker's "Dates are written" shows each order as the calendar writes it; "In" (Words, 01/00/01, 01-00-01, 01.00.01); "The era after a date" (its abbreviation, its name, none, with a note for none); each era's Counts up / Counts down (with a note naming the year that is 1); "at" boxes on holidays and eclipses (`hol:<i>:time`, `moon:<i>:ecl:<k>:time`); TIMES OF DAY (`dp:<i>:name|start`; renaming one renames it on holidays and eclipses; + Add a time of day; Use the standard times, with Undo). A time that doesn't read gets its own note. The month view shows times beside holidays, eclipses and the bible's dates, the year's holiday list too; an entry's dates say "Born on a Starday at dawn". Planning: `StoryTime::part`; a card's Time of day takes a clock time or a name (a note when neither); the card and its tooltip show it; the Date field's example is in the calendar's own form; a story event's flag menu has Time of day (Any time and each named time), shown in its tooltip.
- Tested: studiocore 2076 checks (`testCalendarTimes`: the text read with no warnings; count-down years both ways; numbers in each order and separator, with month 00 and the era by abbreviation, name or none; `| AE` and a several-word era name; round trips through text and JSON; the standard times, none, a bad one warned; a count-down era with nothing after it; named and clock times, ambiguous starts refused; a 20-hour day's times; dates with times; bible facts with a time; a story event's time kept when it moves; a plan's named time and words that aren't a time). In Wine: numbers and the era's name chosen with the example following; an era added and AD set to count down with its note; a holiday given "at dusk" (refused with the note) then "in the evening"; the month view's eclipse and "New holiday · evening"; Go to "03/02/50 | Anno Domini"; a timeline in calendar dates, a story event given Evening from its flag, a card given "at dawn" with its tooltip.

## 0.79.0: moons that pause, and eclipses (23 Nov 2026)

CJ's fuller request: besides anchors (0.78), a pause (a span of days when the moon holds its phase, then carries on) and eclipses (a date, or every new or full moon on a date, marked solar or lunar, shown on the month view).

- `cal::MoonPause` {from month/day, to month/day (inclusive, may run over the year's end), setsPhase, days}: every year. `moonPhase(c, moon, day)`: reckoned from the anchor's last coming (or day 0 for a free moon; before year 1 pauses aren't counted), the pause spans from then to the day (`pauseSpans`, sorted) are walked: within a span the moon holds (its phase when the pause began, or the phase the pause sets); after it, the reckoning carries on from the last held day (a phase-setting pause starts it again from that phase, so only the last such pause matters: looked for in the day's year and the two before). `pausedOn`.
- `cal::Eclipse` {Solar/Lunar; EveryYear, Once (a plain year), AtPhaseOnDate, AtPhaseInMonth; full or new; month, day, year}. `eclipsesOn(c, day)`: each moon's eclipses that fall on it; the phase kinds on the day the moon turns full (crosses 0.5, or is brought to it by an anchor or pause) or new (wraps round, or is set to 0).
- Text: a moon line's parts after its cycle come in any order: the offset or an anchor (0.78), then `holds [phase] from 1 Rebirth to 14 Rebirth` (also pauses/rests, until/till), and `solar|lunar eclipse on 3 Frostmoon every year`, `… on 2nd Rebirth 12 [era]`, `… at every full|new moon on 11 Frostmoon`, `… at every full|new moon in Thaw`. A part that starts none of these carries on an anchor's `except` list; anything else is warned about. JSON `pauses` and `eclipses`. `problems`: pauses and eclipses naming missing months.
- App: under each moon in the maker, a row per pause (Holds [its phase then / New / quarters / Full / a number of days], from day month, to day month, Remove) and per eclipse (Solar/Lunar, On a date every year / Once / At each full or new moon on a date / in a month, the day, the month, the year for Once, Remove), and + Pause, + Eclipse. Inserting, moving and removing months keep them on their months (those on a removed month go). Month grids: an eclipse rings the moon's disc and is written in the day ("Lunar eclipse", with the moon's name when there are several); the small preview shows eclipse days too; each disc's tooltip says its phase, "holding still" during a pause, and any eclipse. The calendar timeline rings eclipses along the top.
- Tested: studiocore 2021 checks (`testCalendar`: a phase-setting pause each year then one day on; a freeze carrying on from where it stopped; a pause over the year's end; eclipses every year, once, at each full moon of a month and not elsewhere; text and JSON round trips; two lines not understood warned). In Wine: a pause and an eclipse added from the maker, the eclipse ringed in the preview and named on the month view, the held moon unchanged through the pause.

## 0.78.0: moons anchored to the calendar (23 Nov 2026)

CJ: let a moon's cycle be anchored to the calendar (a date and the phase it's in then, every year or every month) instead of running freely, for moons that reset each year, fall full on the same date every month, or skip or repeat a phase at an intercalary month.

- `cal::MoonAnchor` {repeat None/Year/Month, month (Year), day, days into the cycle then, except (Month: months with no anchor of their own)} on `Moon`. `moonPhase(c, moon, day, &anchorDay)`: with an anchor, the last time the anchor came round (Year: this year's anchor day, else last year's; Month: this month's, else the nearest earlier month not excepted), then (day − that + days) / cycle. A day past a short month's end uses its last day. Free moons use the old `moonPhase(moon, day)`. Between anchors the cycle runs on, so where the year or a month doesn't fit it a phase comes again (a 5-day month 0 skipped by a monthly anchor gives a second full moon before the 15th) or is cut short.
- Text: a moon line's third part may be an anchor instead of "N days into its cycle on day 0": `full on 15 of every month except Yearsend`, `new on 1 Frostmoon every year`, `3 days in on 2nd Thaw every year`, `first quarter` / `last quarter`; `except A, B and C`. Read after the months (`later`), with a warning when not understood. `anchorText` writes it; JSON `anchor` {repeat, month, day, days, except}. `problems`: an anchor month that doesn't exist, or a monthly anchor skipping every month.
- App (`studio_calendar.cpp`): under each moon, Runs freely / Set every year / Set every month; anchored: the phase (New, First quarter, Full, Last quarter, or a number of days in, `moon:i:adays`), the day (`moon:i:aday`), the month (yearly) or the months it skips (a menu of ticks, monthly). Changing a moon's cycle keeps a named phase at that phase. Inserting month 0, moving and removing months keep anchors on their months (an anchor on a removed month goes back to running freely). The month grids and the timeline use the anchored phase.
- Tested: studiocore 1991 checks (each form read from text, one not understood warned; full on the 15th of every month across years with the excepted month carrying the cycle on from the month before; new on 1 Frostmoon every year through negative years; text and JSON round trips; a day past a month's end; two months skipped). In Wine: a moon set every month, full on the 15th, skipping Month zero, the preview showing the repeated full moon after the short month.

## 0.77.0: Settings without the sidebar; the wheel over full boxes (23 Nov 2026)

- `libLayout` now includes the Settings page (no sidebar; `libCard` leaves Settings out, so a world chosen earlier doesn't put its card there).
- `wheelScroll` (the multi-line boxes' subclass) scrolls the box's text, and when that doesn't move it (all of it fits, or it's at an end) sends the wheel to the parent window, so the page or card around it scrolls: Planning's details card scrolls with the pointer over its synopsis.
- Planning's details card: the close cross has the card's colour behind it, so details scrolled under it don't show through.
- Tested in Wine: Settings with the rail and no sidebar; the details card of a timeline card scrolled from over its synopsis.

## 0.76.0: each book's plan in the shared bible; plans in calendar dates (23 Nov 2026)

The third part of CJ's request.

- **bible_export**: `Options::plans` (default on; `plansOf` gives nothing for a reader's guide). `planOf(lib, book)` → `BookPlan`: title, type, placement ("Book 2.5 of The Chronicles, set during One"; several series joined by "; "), the structure's name and each beat with the chapters that carry it and its notes, the threads (name, colour, about), and a row per part, chapter and scene: number (3, 3.2; front and back matter unnumbered), title, status, synopsis, viewpoint, place, who's there (`castOf`), threads, beats, and when (a calendar date or story day, the time of day, then the words). Books in `booksInOrder`, those with no manuscript left out. The website's `plans.html` (in the nav and the home page's chips; "keep this one to yourself"): per book a section with the type and placement, the structure as a table of beats, the threads with their colours, and the outline as a table (scenes indented, parts as rows across, synopses as prose with names linked). The PDF's last part, Plans: a chapter per book with the same, the facts of each chapter or scene in one italic line. CSS `.plan`. Share the bible has an "Each book's plan" choice (not offered for a reader's guide; `ShareState::plans`, kept with the rest).
- **Plan text** (`planning.cpp`): `outlineText` starts with "Book type: Novella" and a "Series: The Chronicles, Book 1.5, set during One" (or "set between books") line per series; in calendar dates a node's "When:" is its formatted date (then "; " and the words, since a date can hold a comma) and "Time: 14:30" follows. `parseOutline`: "Time:" is a clock time when it starts with a digit and has a colon, else more words for when. `importOutline`: a "When:" whose longest start (up to a ; or , or the end) reads as a date in the book's calendar puts the timeline into calendar dates (start = that date, the first time) and the node on that day; "Time:" sets `time`. `importPlanning` reads "Book type:" (by name or id, or a name it starts) and "Series:" lines before the outline: the series by name (the book added to it if it's in the book's world), "Book N", "set between books", "set during <title>" (`setSeriesRole` then the number); unknown series and books are listed in `PlanningImport::unknownSeries`; `bookTypeSet` and `placements` count in `any()`.
- Tested: studiocore 1961 checks (`testPlanDates`: a plan with a type, a placement, dates with era and words, a time and a non-time; read back as the same text; the website's plans page and home link, the PDF's part, none in a reader's guide or with plans off; an unknown series reported). In Wine: Share the bible's new choice, and a website made from it whose plans page was checked in Chromium.

## 0.75.0: dates in the bible and on the timeline (23 Nov 2026)

The calendar put to use.

- **studiocore**: `datedFactsOf(c, entry)` / `datedFacts(c, entries)`: each detail line whose value `parseDate` reads, as Birth (Born, Birth, Date of birth, Birth date, Hatched), Death (Died, Death, Date of death, Death date, Killed), EventDate (an event's Date, When, Began, Started, Start) or Other, with its calendar day; sorted by day. A day and month with no year ("Birthday: 3 March") is no longer read as a date (a lone number before the month was taken for a year). `storySpan(lib, book)`: whether the book's timeline is in calendar dates, its `start` and the first and last calendar days placed (cards and events); `setTimelineCalendar`. `agesInBooks(lib, c, born, books, died)`: each book in calendar dates the person is alive through, with their age at its first and last day.
- **Timeline** (`studio_plot.cpp`): `setTimelineUnit(book, "calendar")` sets `calendar` and, the first time, `start` (the first day of the latest era's first year; 2026 in the Gregorian calendar); the other units turn it off and keep the days. `timelineInCalendar`, `storyDayText`. "Counts in ▾" sits beside Lanes (the panel that held it no longer shows with nothing chosen), with Calendar dates greyed until the world has a calendar. In calendar dates `drawPlanTimeline` keeps the calendar, start and a `lab` lambda for the frame; ticks are days ("12 Frostmoon", steps of 1–21 days with 120 px each), or the first days of months ("Frostmoon 1204"), or years, over the visible part only; the day a moon turns full or new gets a disc along the top of the lanes, with a tooltip; cards show the day and month (and time), the whole date as a tooltip. `StoryTime::minutes` (`time` in the node's JSON). The card's details: "Date" (FStoryDay shows the formatted date; a typed date is parsed into story days, a plain number still a story day, anything else kept as it was with a note) and "Time of day" (the new field FTimeOfDay, `parseTime`).
- **The bible** (`studio_calendar.cpp`, `studio_world.cpp`): while an entry's details are edited, "Insert a date…" opens `drawDatePicker` under the box: ‹ › months, « » years, the month as a small grid whose days are hits (`drawMonthGrid` takes a `pick` callback and hit prefix); picking puts the formatted date at the caret (`EM_REPLACESEL`) and gives the field its focus back. `InlineEdit::hold` keeps the edit going while the focus is on the picker. It opens on the date on the caret's line, if any. Under the details, `drawEntryDates`: born / died / on a weekday, "lived N years", and "Age in <book>: from–to" for each book in calendar dates. Month by month lists the bible's dates on their days ("Maren born", "Maren dies", an event's name, "Name: label"), each opening its entry; gathered again when `changesMade()` moves.
- Tested: studiocore 1936 checks (dated facts of each kind, a birthday with no year left out, a book's span from its cards and events, ages through a book, none when dead before or born after, off again keeping the start). In Wine: a birth date picked from the little calendar on Ada Wren's page (the edit kept while picking), "Born on a …" and her age in The Grey Wanderer; that book's timeline switched to calendar dates, a chapter given 10 January 2026 at 2:30 pm, the ticks, the moon and the card.

## 0.74.0: the calendar maker (23 Nov 2026)

The second part of CJ's request: a calendar per world (an independent book has its own; a book may have its own), with an option for a month 0. This release makes the calendar and its page in the bible; 0.75 puts dates on bible entries and Planning's timeline.

- **studiocore `studio/calendar.hpp`** (namespace `studio::cal`, tested in `testCalendar`): `Calendar` = name, `MonthZero` (none: months 1..n; count: numbered 0..n-1; extra: a month 0 of its own before month 1, the same numbering, said differently), months (name, days), weekdays, `firstWeekday` (the weekday of day 0), `LeapRule`s ({every, offset, month, add}: in years where (year - offset) is a multiple of `every`, `add` days (may be negative) go to that month; Gregorian is every 4 +1, every 100 -1, every 400 +1), eras ({name, abbr, start}: year 1 of the era is plain year `start`) with a before-name counting back, moons ({name, cycle, offset}), seasons and holidays (month index, day; a holiday may name a bible entry and have notes), hours per day and minutes per hour, and the date order (dmy, mdy, ymd).
- Days are counted from the first day of the first month of plain year 1 (day 0); years 0 and below come before it. `daysBeforeYear` is closed-form (floor division over each leap rule), `fromDay` estimates from `meanYear` and corrects. `formatDate` / `formatYear` write a date with its era; `parseDate` reads "3 Frostmoon 1204 AE", "Frostmoon 3rd, 1204", "Month 0 2, 12", numeric dates in the calendar's order (a first number over 31 is a year), month names by a unique start of 3+ letters, eras by abbreviation or name; it refuses days the month doesn't have. `ageAt`, `moonPhase` (0 new, 0.5 full) and `phaseName`, `seasonOn` (wrapping from the year before), `holidaysOn`, `formatTime` / `parseTime` (12-hour "pm" for 24-hour days), `problems` (no months, a year with no days, a leap rule taking a month below none, a rule naming a missing month, seasons and holidays on days that don't exist).
- Kept as JSON in the setting `calendar:world:<id>` or `calendar:book:<id>` (`calendarOfBook`: the book's own, else its world's). `toText` / `fromText`: a plain-text form (Calendar:, Month zero:, Months: with "- Name: days" lines, Week:, Day 0 falls on:, Leap:, Era:, Before the first era:, Moon:, Season:, Holiday: "Name on 3 Frostmoon | notes", Day: "24 hours of 60 minutes", Dates:), lines naming months read after the months are known, anything else reported as a warning. The Gregorian calendar's moon is set from the new moon of 6 January 2000; 23 November 2026 comes out a Monday.
- **App** (`studio_calendar.cpp`): Bible tools › Calendar (`wb_.calendarPage`). With no calendar: Start from the Gregorian calendar, Start blank, Import from a text file. Otherwise tabs Month by month (`calMode` 0: ‹ › through the months, Go to a date or year…, the season, the month's number and the year's length, `drawMonthGrid` big: weekday heads, a cell per day with holidays (a click opens the linked entry; notes as a tooltip), the season's first day, and each moon drawn lit row by row for its phase with its name as a tooltip; then the year's holidays) and Make the calendar (`calMode` 1, with `drawCalendarPanel` as the world card: the chosen month drawn small, live, with ‹ › and its facts). The form: name, month numbering (choosing an extra month 0 inserts one and moves leap rules, seasons and holidays along), date order with an example, months (number, name, days, Up, Remove; removing one takes the rules, seasons and holidays on it), the week (Add a day, Remove, which weekday year 1 begins on), leap rules (every N years add n days to a month, counting from another year), eras and the before-name, moons, seasons, holidays (notes, an entry), and the day's hours and minutes. Every value is one edit target (`Focus::Calendar`, id the setting key, contextSeries such as `m:2:name`, `leap:0:every`, `hol:1:notes`, `goto`) edited with FWhen in place (`calGet` / `calSet`; a number that doesn't parse is refused with a note); a change to the calendar's shape ends the edit first. Calendar tools: Copy as text, Export as a text file… (UTF-8 with a BOM, CRLF), Import from a text file… (UTF-8 or UTF-16; lines not understood listed), Start again from Gregorian or blank and Remove the calendar (both with Undo).
- cjui: a calm button whose label is only "‹" keeps it (it was taken off as the Back icon's mark, leaving nothing).
- Tested: studiocore 1921 checks (Gregorian year lengths, round trips over ±2000 years, real weekdays, dates read six ways and refused, moons, seasons, ages, times; an invented calendar written as text with an extra month 0, a five-day week, a leap rule, two eras and a before-name, two moons, a holiday with notes, a 20-hour day: read, written and read back; problems; kept per world and per book). In Wine: starting from Gregorian, January 2026 beginning on a Thursday with the full and new moons in the right places, Go to, a month renamed and its days changed with the preview following, the extra month 0.

## 0.73.0: book types and sub-books (23 Nov 2026)

CJ's request (project doc `studio-series-calendar-plans-answers-2026-11-23.md`): sub-books set between or during a series' books, book types (novel, novella, novelette, short story...), a calendar maker with a month 0, and plans in the bible's export. This release is the first part.

- **Library**: columns `books.type`, `memberships.role` and `memberships.during_book` through the `adds[]` list (no schema bump, older builds keep working). `SeriesRole` (main, between, during). On load a membership with no role is `between` when its old kind was companion; a book with no type takes novella, short-story or collection from an old kind. `saveMembership` still writes `kind` (companion for any sub-book).
- **Reading order** (`booksInSeries`, not chronological): a book set during another of the series follows it (and books set during that one follow it in turn); a loop keeps its books at the end. `setSeriesRole` refuses a book set during itself or one outside the series, and turns the other book of a during-each-other pair into `between`.
- **Numbers**: `autoNumbers(series)`: main books 1, 2, 3; one sub-book after Book N is N.5, several N.1, N.2...; before the first main book they count from 0. `usesAutoNumbers` accepts those or plain 1..n (older series). `reorderSeriesBooks` and `setSeriesRole` renumber (`renumberTx`) only a series using them; own numbers are left alone.
- **Book types**: `builtInBookTypes()` (novel 40,000+, novella 17,500–39,999, novelette 7,500–17,499, short story 1,000–7,499, flash fiction under 1,000, collection or anthology, serial or episode); the author's own in the setting `book-types` (`[{id, name, min, max}]`, ids `own-<name>`, never a built-in id). `suggestedBookType(words)`: the narrowest range holding the words.
- **App** (`studio_booktypes.cpp`): a book's page has Type of book in The book card (`chooseBookType`: the types, the one fitting its length marked, Not chosen, Your own book types… to Settings); the type heads the gold kicker; the Series card has, per series, the number (a box that takes `FNumber` when that series is `focus_.contextSeries`, else a click sets it) and the place (`chooseSeriesRole`: Main book, Set between books, Set during › each other book). Shelf cards read "Book 2.5 · Novella" (the type unless novel); a series' list indents sub-books under the book before them with an elbow and says where they're set. Settings › Book types lists the built-in ones with their ranges and the author's own (`Focus::BookType`: FName, FTarget at least, FStoryDay at most; Done, Remove with Undo). The Settings page loads the fields itself, having no panel. The old kind menu (`popupKindMenu`) is gone.
- Tested: studiocore 1856 checks (`testSubBooks`: 2.5, during placing and 1.5, 1.1/1.2, 0.5, a during pair, own numbers kept, suggestions, own types with a clashing id, kept after reopening). In Wine: a type chosen and shown in the kicker, The Grey Wanderer set during The Envoy of Telvana and numbered 1.5, following it on the shelf and indented in the list, an own type made with a range.

## 0.72.0: speed (23 Nov 2026)

Measured with `studio_bench_seed <library> --book` (600 entries, and an 80-chapter "Bench book" of about 220,000 words naming them) and `--time` (the library calls, timed); in the app with `NORTHRAY_FRAME_LOG` and the new `NORTHRAY_TIMING` (`StudioTimer`, scoped: a named part's milliseconds appended when over 2). The debug build has the sanitisers, so library timings come from a release build (`build/native-rel`).

- `tidyBible` (every open): entries grouped by `nameKey` first, so only same-named entries are compared (600 entries: 1.4 s in the debug build, now under 10 ms).
- `kindSuggestions` (the bible's first frame and every change): the "Race:" values read once into a map (221 ms to 0.7 ms in release).
- `appearancesIn`: a chapter's ASCII words are collected once (`asciiWords`) and an entry is counted only if every ASCII run of one of its names is among them (`mayAppear`, a safe filter); the per-chapter cache is kept between sessions in `<library>/cache/appearances-<book>.json` (names signature, and per node length, words, modified and the counts), read once per book per session and written when anything was worked out again. Not in the database, so never synced or backed up. The bible's first frame with the bench library: 939 ms the first time, 157 ms after.
- Corkboard: the cork and grain are a 256 px tile (`drawPixels`, per theme, wrapping), not 900 circles a frame; `drawCard` returns early for cards off screen (recording the selected card's rect first, for its pop-over). The 80-card board: 540 ms a frame in Wine to 94.
- cjui: the stars' ambient frame is every 200 ms (was 83) and only while the window is active.
- Tested: studiocore 1814 checks (the cache file written, read in a second session, and ignored when the names change); the tour in Wine twice.

## 0.71.0: the redesign, part 4: Review, Typesetting, Preview and Publishing (23 Nov 2026)

- `bookWs` (those four, not focus mode): no sidebar, no panel. `bookCard`: Review on Snapshots with one chosen or on Goals; Typesetting while `settings_.typesetDesign`; Preview while `settings_.previewChoices` (both kept in settings.json, default on); Publishing always. `rightCard(fn)` in `drawFrame` draws any of them at the right edge with `panelAsCard_` set (the old panels and the two sidebars skip their own background then; the sidebars skip their title, and Preview's its chapter list).
- `workspaceHeader(m, kicker, title, tabsId, tabs, toolsLabel, tools, sub)`: gold kicker, the book's title, a tools `menuButton` at the right, `pageTabs`, the part's line. `reviewHeader(m, sub)` replaces Review's and Comments' `pageHeader`s (tabs Changes, Snapshots, Names, Comments, Goals → `showReviewSection`; Review tools: `makeReviewCopy`, `importReaderComments`, Writing, the book's page). Publishing's page uses it with the editions as tabs (`chooseEdition`) and Publishing tools (`addEditionMenu`, `openCoverDesigner`, Typesetting, Preview, the book's page).
- `viewerHead(r, kicker, title, note)` (`kViewerHeadH` 64, over the viewer; `pageRect_` moves down before the pages are drawn or the preview's WebView is placed) and `toggleButton(id, right, y, label, on, flip, tip)`. `drawTypesetHead`: Export PDF… (disabled until set), Design (toggles the card), Contents (chapter openings and part titles with page numbers → `showPage`), Typeset tools (Publishing, Preview, the book's page, then the setting's page size and text width and the warnings as disabled items). `drawPreviewHead`: ‹ Back / Next › (`turn`), Reader's settings (toggles the card), Contents (`goto` each chapter, ticked where you are), Preview tools (`sendPreview`, Publishing, the book's page); the note gives the chapter and screen.
- Settings › Appearance's row is now Chapter details in Writing (`writingDetails`); the top bar's sidebar and panel buttons show only in Writing; the shortcut sheet says F3 and F4 are Writing's outline and chapter details. `showPanel` is still read and saved but no longer drawn anywhere but the import preview.
- Tested in Wine: each workspace's header, tabs and tools; Review's Goals with the goal in the card; Typesetting's Design card and buttons; Preview's head (its WebView isn't in Wine); Publishing's edition tabs and card.

## 0.70.0: the redesign, part 3: Writing (23 Nov 2026)

- `writeLayout` (Writing with a book, not focus mode): the outline is `kWriteSideW` (230) wide, still hidden by F3 (`showSide`); no panel. `writeCard` (focus Picture or Comment, or `settings_.writingDetails`) narrows the centre by `kPanelW + 34` and draws `drawPanel` as a card at the right, with a cross (`wr:details:close`) when it's the chapter's details. `writingDetails` is kept in settings.json (default off); F4 (`CmdPanel`), the editor's `togglePanel` and the top bar's details button toggle it in Writing (they still toggle `showPanel` elsewhere).
- `drawWritingBar` (`kWriteBarH` 52, over the page; `pageRect_` moves down before `placeEditor`, and the editor-missing note follows it): the kind in gold, the name as an edit in place (`wr:title` on FName, focus set to the node and its fields loaded first, reverting with `updateNode(before)`; the Enter-to-text rule for FName in Writing still runs first), a status chip with a `showTools` menu of the four statuses, the chapter's own words (`liveWords_`, else `wordCount`), Details (`wr:details`) and Chapter tools ▾ (`chapterTools`).
- `panelField` leaves a field being edited in place elsewhere unplaced ("Being edited above"), so the bar's rename and the details card don't fight over FName. `inlineBox` draws no hint for `wr:` keys.
- Tested in Wine (where the editor itself can't run): the bar on a chapter, Details opening and closing the card, renaming in the bar with Enter and with Esc, the status menu, Chapter tools. A picture's and a comment's card need the editor, so Windows only.

## 0.69.0: the redesign, part 2: the Library and Planning (23 Nov 2026)

- **Library** (`drawFrame`): `libLayout` (Library, not Settings) has no sidebar and no panel; `libCard` (focus World, Series, Artwork or Picture, not on a book's page or From GitHub) narrows the page by `kPanelW + 34` and draws `drawPanel` in a card at the right (`panelAsCard_`, the panel's own background skipped). `libraryTabs(page)` (Your worlds, All books, Independent books, Artwork, Trash, with counts; a world, or a series in one, keeps Your worlds chosen) and Library tools ▾ (`lib:tools`: newWorld, newBook in the world on screen, newSeries, startImport, From GitHub, backupNow, exportLibrary, chooseLibraryFolder) head every Library page but a book's, Settings and From GitHub. `drawSidebar` stays for nothing in the Library (the drag targets onto worlds and series are on the pages: world cards, the independent card, series heads). `bookCard`/`bookRow` open the book's page (`goTo(View::Book)` then the focus with the series it was clicked in).
- **A book's page** (`pageBook`): a warm gradient band, the cover, a gold kicker (`seriesLine`, else "A BOOK OF <world>" or "AN INDEPENDENT BOOK"), title, subtitle, by-line, words (of the target, with a bar), chapters, `statusTag`; Open in Writing (or "Continue writing · <chapter>" when `settings_.lastBook` is this book and `lastNode` is live), Plan, The bible, Book tools ▾ (Review, Typesetting, Publishing, Import into this book, Design a cover, Move to Trash). `bookTab_` picks: Overview (the synopsis as an edit in place `book:syn` on FSynopsis, reverting with `updateBook(before)`; the manuscript with status dots and words), Book settings (four cards drawn behind their contents at last frame's height from `areaH_`, repainting when it changes; `pageField` for FName, FSubtitle, FTags, FAuthor, FPenName, FGenre, FLanguage/FEdition, FIsbn while there are no editions; `panelChoice` for status, format, trim; `panelImage` for the cover with Undo; each series it's in with Book N and kind, Change opening the series with the book in focus), Editions (a card per edition), Import & export (rows: import a manuscript, import planning; Publishing, Typesetting, a review copy with `rv_.book` set, export the plan), History (last changed, `takeSnapshot` named by the local date and time, Compare in Review, `snapshotsOf`).
- **Planning** (`planLayout`): no sidebar, no panel. `drawPlanSidebar` is gone; `planHeader(m, sub)` replaces each view's `pageHeader`: gold PLANNING, the title, words against the target (with a bar; `pl:target` opens the target), + Chapter, Plan tools ▾ (`planTools`), `pageTabs` of Corkboard, Timeline, Structure and Threads (`pl_.view` 3, with the thread count) and filter menus (`pl:fstatus`, `pl:fpov`, `pl:fthread` set `pl_.status`, `pl_.pov`, `pl_.thread`), then the view's line. `drawPlanThreads`: a card per thread (colour band, name, card count, what it's about or its first chapters); `selectThread` on click; `emptyState` with + New thread. `newThread` now sets `focusFieldSoon_ = FName`.
- **Planning's details**: with a live card selected on the corkboard, `drawPlanPanel` is drawn in a 340 × up to 600 pop-over beside `pl_.selCard` (recorded by `drawCard`; right of it, else left, else centred, kept on the page), lifted by a deep shadow; otherwise, when a card, thread, beat or structure is in focus or `pl_.targetOpen` (Plan tools › Set the book's target, or the progress), it's a card at the right and the view is narrowed. A `pl:details` hit with no action keeps clicks on it; a cross (`pl:details:close`) and Esc call `selectCard({})` and clear `targetOpen`; `targetOpen` also clears when the focus leaves the book.
- `PageTab::hasDot` (the default colour was opaque black, so every tab had a dot). `hideUnplacedFields` focuses `focusFieldSoon_` once the field is placed, for any page.
- The top bar's sidebar and panel buttons are shown only where those exist (Writing, Review, Typesetting, Preview, Publishing).
- Tested in Wine: the Library's tabs and tools, a world with its card, Dragonfall's page and each tab, a synopsis written in place (Ctrl+Enter), the Book settings fields; Planning's header and tabs, the pop-over beside Chapter 2, a thread made and named from the Threads tab with its card, the timeline with the filters.

## 0.68.0: the second redesign begins, with Worldbuilding (23 Nov 2026)

CJ's second UI/UX round (project doc `studio-uiux-pass2-answers-2026-11-23.md`): still too busy, hard to find things, plain, and "the sidebars are dumb". His picks from the mock-ups: no left sidebar (a tab row along the top of each page and one "tools ▾" menu per workspace; Writing keeps a narrower, hideable outline), editing in place (a pop-over card on the corkboard), a book page with tabs, Planning's views as tabs, and the look as drawn (warm paper, cards with soft shadows, serif headings, gold kickers). This release does the foundations and Worldbuilding; the other workspaces follow.

- **Look.** `applyTheme` warms the shared NorthRay palette for the Studio: light paper #F4F1EA, surface #FFFDF8, sunken #EBE6DA, rule #DDD6C6, ink #1E2433, inkFaint #5F687B (4.9:1 on the paper); dark paper #12141B, surface #1B1E28. `gold_` (#7F6129 light, 5:1; #D6B677 dark) colours `pageHeader`'s kicker everywhere.
- **Helpers** (studio_pages.cpp): `card(r, radius, lift)` (softShadow + surface); `pageTabs(id, x, y, right, tabs, more)` (`PageTab`: label, count, dot, on, act; tabs that don't fit go under a "More" menu with the chosen one kept in view; the underline slides); `ToolItem` (item, line, heading, submenu) with `showTools(items, x, y, right)` over `cjui::showMenu` (a heading after a line drops the line); `menuButton(id, x, y, label, items)` (a drawn chevron; on the right half of the page its menu opens leftwards).
- **Editing in place** (generalising Planning's card edit): `ie_` {field, key, placed, focused, big, revert}. `startInline(key, field, revert, big)` commits what's open and starts; `inlineBox(r)` draws the box (a ribbon outline and halo) and places the field in it (a name uses `titleFont_`, Georgia at the title's size); `settleInline()` (run from `hideUnplacedFields`) focuses a new box once and ends the edit (kept) when the focus leaves or the box wasn't drawn. In `preTranslate`, Enter (Ctrl+Enter in a multi-line field) keeps it and Esc calls `endInline(false)`, which stops the save timer, runs `revert` and reloads the fields. `editableArea` is the hover frame, sized from `areaH_` (each piece's height last frame) and added before the text so links in it still win. `inlineHeight` sizes a multi-line box by `EM_GETLINECOUNT`; EN_CHANGE repaints while an edit is going on.
- **Worldbuilding** (`drawFrame`): no sidebar and no panel. `drawWorldSidebar` is gone: `bibleTools()` is its menu, and the cards' header is a gold kicker, the world's name, + New entry (primary) and Bible tools ▾, then `pageTabs` of Everything and the kinds (empty kinds under More) with the find box at the end of the row, then facet chips (the old sidebar's gender/race/realm lists and creature roots; past eight values, seven and "N more"), a "Grouped by" menu for characters and Cards/List. The bible's tool pages (boards, languages, share, sync, relationships, fonts, family tree, map, glossary, checks) are drawn 44 DIPs lower under `drawWorldStrip` (‹ The bible, Bible tools ▾); those with a details column draw it as a card (`panelAsCard_`, the panel's own background skipped).
- **An entry's page**: `drawWorldPanel` keeps only the tool pages' dispatch. The entry choosers became functions (`entryKindChoice`, `entryKindOfChoice`, `entryFacetChoice(key)`, `entrySpoilerChoice(key)`, `trashOpenEntry`), and `entryTools(e)` is the ⋯ menu. `startEntryEdit(key, field)` picks the section or book (`sec:<title>`, `bn:<book>`, `template`), reloads the fields and starts an edit whose revert restores the entry as it was (and the kind's template for `template`). Keys: name (FName, big), said (FAlt), aliases (FTags), summary (FDescription), details (FSynopsis), sec:* (FSection, with a choice section's options as chips above the box; a chip commits, sets the option and restarts the edit), bn:* (FBookNote), notes (FNotes), caption (FCaption, in a card under the gallery), template (FTemplate, in a card). The entry page consumes `focusFieldSoon_` by starting the matching edit (so `newEntry` now sets `focusFieldSoon_ = FName`); elsewhere `hideUnplacedFields` focuses the asked-for field once it's placed. Spoilers are a card at the top (`wb_.spoilersOpen`). The picture is a clickable, droppable area (an empty one invites a picture).
- **Cards** have radius 10, a resting shadow and more lift when pointed at.
- The layout buttons in the top bar (F3/F4) are hidden in Worldbuilding.
- Tested in Wine: the tabs, chips, Grouped by and Bible tools menus; Languages with its card; renaming in place and Esc putting it back; the summary kept by a click elsewhere; a choice section (Status) picked by chip; a new entry named in place and moved to the Trash from ⋯.

## 0.67.2: big worlds to GitHub (23 Nov 2026)

CJ's Alvora (217 entries) failed with GitHub's 422 "Sorry, your request timed out… your input was too large… Consider building the tree incrementally", after the page had sat on "Checking the repository…".

- `GitHubRemote::commit` builds the tree in batches of 100 entries, each `POST /git/trees` with `base_tree` the previous batch's tree; a batch refused with 422, 5xx or no answer is retried at half the size (down to 5). Deletions (sha null) go in batches like the rest.
- `GitHubRemote::onProgress(done, total)` is called before each file; the app keeps `syncSent_`/`syncToSend_` (atomics) and repaints every 10 files; the Sync page reads "Sending to GitHub: n of m files…" when more than 20 go. After a successful check the note becomes "The repository is ready. Sending the world…".
- Tested: studiocore 1806 checks (the fake GitHub refusing trees over 7 entries: a 40-entry world sent in batches, every file and the README in the commit, opened on a second library). In Wine against a stand-in for GitHub's API (refusing trees over 50 entries, with a README already there): Alvora's 129 files sent, one refusal, four tree requests, the count shown while sending.

## 0.67.1: the website from every app (23 Nov 2026)

- cjui `northray::kWebsite` (https://northraysoftware.github.io/NorthRaySoftware/) and `openWebsite(page)` (ShellExecute "open" on the site plus a page path). Settings › About has Visit the website (`set:website`, opening `writing-studio/`). The Launcher's side menu has Website at its foot (`nav:website`, a link icon and an outward arrow) and its Settings › About a button; Capture's Settings › About opens `capture/`; Files' menu opens `files/`; the Browser's menu opens `browser/` in a new tab of its own. `iconFor` gives "website" the Link icon.
- Tested in Wine: each one handed the right address to the system's browser (the Browser opened its tab).

## 0.67.0: UI pass, part 4: Review and Publishing (23 Nov 2026)

- `chooserBox(id, rect, value, act)` (studio_pages.cpp): radius 7, surface fill, the value left-aligned, a drawn chevron. `panelChoice` draws through it; Review's chapter and version boxes, Typesetting's trim and typeface, the series' kind and Share's `chooser` call it in place of `button` plus a filled triangle.
- `panelField`, `pageField`: radius 7 frames; the membership number box too.
- Typesetting's bar: `leftEnd` after the Spreads/Page switch and `rightStart` before Guides; the page label is centred between them and gets "(a of n)" only when it and the arrows fit.
- Typesetting's designs: only the chosen preset (`ts_.presetId`) is tall with its description; the others are 32 px rows with the description as a tooltip.
- Panel notes in one line: Review (Changes, Snapshots, Names, Comments), Preview (turning pages, about ebooks), Publishing (editions and ISBNs, before you upload; "Where the files go" is in the manual).
- Removing a snapshot or an edition still asks: both are deleted for good.
- Tested in Wine: Review with the new boxes, Typesetting's bar at 1280 × 800 and the design list, Publishing's panel.

## 0.66.0: UI pass, part 3: Library and Planning (23 Nov 2026)

- `fallbackBook()`: a series view's first book (`booksInSeries`), a world view's first book, `settings_.lastBook`, else the latest `modified`. `openTab` uses it for Planning, Review and milestones 5-7 when the book in hand is missing or trashed; `worldbuildingScope` ends with it. The flashes now only say to make a book.
- `viewSwitch(id, left, x, y, right)`: Bookshelf / List at `right - 180`, or at `left` one row (38) lower when that would overlap `x`; returns the extra height. `toolbar`, the world page and the series page use it; the series' order switch is measured (at least 260) and wraps too.
- Find boxes (`toolbar` FSearch, Worldbuilding FFind): radius 7, `Icon::Search`, field placed 28 in.
- `pageTrash`: kicker AUTHOR LIBRARY, one-line note, `emptyState` (icon only) when empty, `smallButton` for Empty Trash, Restore drawn only for the row under the pointer or with focus (hit always added), no flash.
- `pageAllBooks` first run: `actionRow` (Import, New world, Open a world from GitHub) and `emptyState(Book, …, "+ New book")`; the tips list is gone (the manual has it).
- The sidebars of Planning, Preview, Publishing, Review and Typesetting lose `‹ Library`.
- Planning: one-line panel notes per view and for the book's target; the timeline subtitle and Counts in note are one line.
- cjui: `calmFace` gives a one-character label (+, −) no icon. `Gfx::arc` draws cubic Béziers of at most a quarter turn (k = 4/3·tan(θ/4)) instead of `AddArc`, which Wine's Direct2D doesn't draw.
- Tested in Wine: Planning from a series page opening its book, the series and All books rows wrapping, the Trash with Restore on the pointed row and the Undo icon's arc, the timeline's zoom buttons.

## 0.65.0: UI pass, part 2: Worldbuilding (23 Nov 2026)

- `quietEdit(id, section, x, y, label, act)` (studio_pages.cpp): draws a small link only while the pointer is in `section`, the link is hovered, or it has keyboard focus; otherwise it only adds the hit, so it can be clicked and tabbed to. Entry sections and notes per book use it (drawn after the text so the section's height is known).
- `emptyState` for an empty kind (`+ New <kind>`) and no languages; boards' empty note is one line. Page subtitles in Checks, Glossary, Languages, Relationships, Fonts and boards are one line.
- The sidebar's `‹ Library` is gone (the rail). Kind rows stay selected while an entry is open (`wb_.entry` no longer clears `sel`); facet rows and Preview's chapter rows use `sideRowFrame`; every sidebar's hover fill is radius 8.
- `drawKindSuggestions` closed: a 3 px dot, muted words and an ink "Check ›", a faint fill on hover, no box.
- Sections still to write are `button`s (calm faces with the Plus icon), the chosen one stroked in the ribbon.
- Undo in place of questions: language removal (`saveConlangs(before)`), board deletion (`saveBoards(before)`), map removal and kept book notes (`updateEntry(before)`), each through `flashUndo`. Font removal, Reset the bible and Import many pages still ask (files deleted, or many changes with their own backup and Ctrl+Z).
- Tested in Wine: Alvora's list and cards, an entry page with Edit following the pointer, Things empty with + New thing, a language removed and brought back with Undo.

## 0.64.0: UI pass, part 1: Writing and the shared pieces (23 Nov 2026)

CJ asked for a UI/UX pass: not too many things taking his attention, and everything consistent. His answers (project doc studio-uiux-answers-2026-11-23): keep panels but quieter, one button style with icons and words, neutral colours with one accent, a side rail, the details panel in one place, one sidebar style, a top-bar search, livelier motion, fewer notes, one-line empty pages, Undo instead of asking, comfortable density, light and dark equal, accessibility. Four releases, one per area; this is Writing plus what every area shares.

- cjui `icons.hpp/.cpp`: `Icon` (48 line icons on a 16-unit grid, drawn with Gfx lines so they follow the palette) and `iconFor(label)`, which picks one from a command's words.
- cjui `AppWindow::setCalmControls(true)`: `button`, `disabledButton` and `linkText` draw `calmFace` (radius 7, hover lift and shadow, icon from the words, dropped when there's no room); `segmented` radius 7; focus ring radius 9; pages rise 26px; the note is bottom-right and `flashUndo(message, undo)` puts an Undo hit (`#toast:undo`) in it.
- Studio: `kRailW = 76`; `drawRail` (ids `nav:<i>`, `nav:settings`, sliding pill, tooltips with Ctrl+N), the tab code split into `tabActive`/`openTab`. Top bar: where you are, then the `FTopSearch` pill; `studio_search.cpp` (`searchHits` matches every typed word over commands, workspaces, the book in hand's nodes and bible with aliases, else every world's bible, books, worlds; 12 at most; `searchKey` from preTranslate; results card with `search:<i>` hits taken first in onMouseDown). `actionRow` wraps buttons; `sideRowFrame`/`sideSection` draw every sidebar's chosen row and headings; `emptyState(area, icon, line, label, act)`.
- Trash without asking: nodes, artwork, books, series and worlds go at once with `flashUndo` (restore). Routine success notes removed (moved, added to series/board, restored, first/last chapter). inkFaint raised for contrast (dark #7D889E, light #677185; light ribbon #0B7A5E).
- Tested in Wine: the rail and Ctrl+N, search ("maren" finding bible entries), wrapped actions, the outline's three buttons with icons, trash and Undo of a chapter, the shorter panel hints.

## 0.62.0: a plan replaces the book's plan; sexuality like gender (22 Nov 2026)

CJ imported a plan with plain titles into Shards of Light, whose chapters are "1. 🗡 Steel and Snow" and the like: nothing matched, so every chapter (and the part) was added again, and thread descriptions doubled.

- planning: `matchKey(title)` = `titleCore` with leading and trailing punctuation and symbols (U+2000-2BFF, U+1F000-1FAFF, private use, variation selectors, CJK punctuation) taken off, repeated so "13. Chapter 13" is "#13" like "Chapter 13". `importOutline` matches by exact title or key, preferring the candidate with most words (subtree), then the number fallback. It now replaces: the book's thread tags and beats are cleared first; each planned node's synopsis, target, viewpoint, place, cast and timeline entry are set from the plan (blank clears), status only when given, title kept. Afterwards `moveNode` puts planned nodes in the plan's order under their parents; unplanned nodes with no words in them (and holding nothing planned) are trashed (`OutlineImport::trashed`), written ones kept (`keptWithWriting`). `importThreads(..., chapterLists)`: `importPlanning` skips a thread's Chapters list when the outline had Threads lines; a thread's description is replaced on its first line in the text, and a line repeating it isn't added.
- App: Import planning asks first when the book has nodes and the text has an outline; the note says what was replaced, trashed and kept.
- Sexuality (`studio_world.cpp`): Group by has Sexuality (`wb_.groupBy == "sexuality"`, sub-headings with the mark); list rows include it; cards draw `drawSexualityMark` (three bands from `sexualityBands`, grey for other words) left of the gender sign, with a tooltip.
- Suite 0.132.0 republished 0.61 under a new suite version: installers take the suite's version, which NorthRay Launcher compares, so every app release raises VERSION (0.60 and 0.61 had gone out as 0.131.0). This release is suite 0.133.0.
- Tested: studiocore 1799 checks (keys, CJ's case: written chapters matched past empty copies, the copies and second part trashed, a written chapter outside the plan kept and named, threads from the outline not the old numbers, descriptions once, a second import changing nothing; the 0.54 tests updated to replacing). In Wine: Dragonfall with "✧ The Storm Wall" in the plan (the question, then the note: 2 replaced, 3 empty trashed, Night watch kept, the plan's order); Characters grouped by sexuality as cards and list, marks and the sidebar filter.

## 0.61.0: Sync with GitHub (22 Nov 2026)

CJ asked to save each world to a GitHub repository he provides and work on it from another device, pictures included. Choices: a pasted token, automatic syncing, everything in the world.

- **A world as files** (`Library::worldFiles`, `applyWorldFiles`, `reload`; format in FORMAT.md): every row of the world's tables as JSON, generic over columns (`PRAGMA table_info`), so columns added later travel without code here. Applying is one transaction with deferred foreign keys: upserts by primary key (never INSERT OR REPLACE, which would cascade-delete children), "" in reference columns bound as NULL, ownership checked (rows must be the world's; settings must name it), comments and links after what they point at, deletions children first, the world itself never deleted. New dangling references (beyond any the library already had) fail the sync with the row named. Pictures are verified against their SHA-256 names; fonts go to the world's font folder.
- **Sync** (`studio/sync.hpp`): `syncWorld(Local&, world, Remote&, State&, Report&)`. Three states per path (base at the last sync, here, there) by git blob SHA-1 (`sha1Hex`, `gitBlobSha`, written here); objects keep their base SHA (content-named, so unchanged). One side changed: taken. Both: `resolve` (chapters: newer `modified` wins, the other text kept as a node version "From another computer"; links: union; writing log: max per day; other rows: newer; settings: this computer's). Deleted on one side and changed on the other: kept. Local changes are applied first (all or nothing), then one commit; a moved branch reruns (four tries). Opening (`world` empty) reads `world.json`'s id and refuses a world already here. `Local` lets the app run the network on a thread and the library steps on the window's thread (`LibraryLocal` does them directly).
- **GitHub** (`GitHubRemote`): REST git data API through an `Http` function: repo info (private, default branch), ref, commit, recursive tree (truncated refused), blobs (base64, SHA checked), new blobs, tree on `base_tree`, commit, ref update with `force: false` (422/409 = moved). An empty repository gets a README through the contents API first. Errors are worded for writers (token refused, permission, not found, rate limit) and never include the token.
- **App** (`studio_sync.cpp`): `cjui::httpRequest` (WinHTTP, any method, headers zeroed after sending); the token in Credential Manager (`CRED_PERSIST_LOCAL_MACHINE`); `syncThread_` runs one `SyncJob` at a time (Check, then Sync), `SyncLocal` hops to the window with `WM_APP_SYNC_CALL` (SendMessage), results come back as `WM_APP_SYNC_DONE`. Applying commits the panel's fields first and reloads the chapter open in Writing if it changed. Syncs: on opening a library (`syncAllSoon`), `kSyncTimer` each minute (`syncTick`: changed since the last sync and two minutes since the last try, or ten minutes anyway), and `finishClosing` (pumps messages while the last changes go, up to two minutes, then stops). Worldbuilding › Sync with GitHub (`wb_.syncPage`, `Focus::Sync`): three steps with links to GitHub's pages, fields `FRepo` and `FToken` (`ES_PASSWORD`), a public repository asked about; when set up, the repository, last sync, Sync now, Stop syncing (forgets the token), what came and went, conflicts, files too big, and a new token. Library › Worlds (and the empty library page) › Open a world from GitHub (`View::FromGitHub`). `NORTHRAY_GITHUB_API` (only `http://127.0.0.1:` addresses) points it at a stand-in server for testing.
- Tested: studiocore 1780 checks (hashes, base64, links and paths; a world's files; up, opened on a second library, changes both ways, a chapter changed on both with the other kept as a version, links from both, an entry deleted, another computer syncing mid-sync, a foreign or misnamed repository refused with nothing written; through a fake of GitHub's API: an empty repository started, a world sent and read back, a wrong token refused without the token in the message). `studio_sync_dump` (tests/sync_dump.cpp) round-trips a real library both ways: CJ's test library (129 files, which found two bugs: "" references and comments before their chapters) and the 600-entry one (1329 files). In Wine against a stand-in GitHub server (WinHTTP, Credential Manager): setting up and sending Alvora, a wrong token, a public repository refused, opening it in an empty second library, a change there sent on closing and fetched by the first library on opening. Not tested against GitHub itself (not reachable from the build machine).

## 0.60.0: sexuality, From, one Pictures area, series numbering, a fuller bible (22 Nov 2026)

- **Sexuality** is a facet like gender (`studio_world.cpp` facets): a "Sexuality:" detail line with the listed options or your own. `facetsFor(character)` = gender, sexuality, race, realm. Cards and list rows don't show it (as gender isn't spelt out on cards). Imports keep the line as it is; `blankPage` writes it after Gender.
- **From / Hometown of** is a built-in pair (`entries.cpp`), offered to characters (to places and realms) and to places and realms. `relationFor` now takes the first table row whose relationship the kind offers, so "from" is From for a character and Comes from for a race.
- **One Pictures area**: the entry page's gallery and its boards are one section. `DragState::Picture` is armed from `wb:gal:<i>` hits. Drops: `Drop::MainPicture` (the picture at the top and the tile marked Main) calls `makeMainPicture`, which sets `imageBlob` and swaps the two tiles; `Drop::PictureToBoard` (each board tile) calls `addPictureToBoard` (`studio_boards.cpp`), which appends the picture below the board's items with its caption.
- **Series numbering**: a membership's `number` was already per series. `paste::bookForLabel(books, label, lib)` reads a series named in the label (its name, or its core without "series/chronicles/saga/cycle/trilogy" and "the") and picks that series' Book N; with no series named, it's the book only when exactly one series has that number; else the old reading-order fallback for unnamed "Book N".
- **The bible holds everything** (`bible_export.cpp`): `boardsOf` reads the world's (or book's) boards setting for an entry's boards; `appearsIn` walks each book's manuscript for nodes whose Who's there includes the entry; later-book notes (`title:` keys) come from `paste::laterBookNotes`. Website and PDF both add them, plus the main picture's caption; the PDF lists a map's pins under it. Notes, later-book notes and Appears in stay out of a reader's guide.

## 0.59.0: who's there, big bibles, creature families (22 Nov 2026)

- planning: `nodeCast` / `setNodeCast` (setting "nodecast:<book>": node -> entry ids, in order, no repeats) and
  `castOf(book, node)` (the node's, then its scenes' depth first; deleted entries left out). Outlines: "Characters:"
  (also "Characters present", "Present", "Cast", "Who") read into `OutlineItem::cast`, matched like viewpoints (name,
  other name, a first name only one has) to characters or creatures; unmatched go to `OutlineImport::unknownCast`;
  `outlineText` writes the line.
- App: the planning panel's WHO'S THERE under Where it happens (`cardCast`, `addToCast`: a menu with the text's names
  first, "All of these", then everyone else; Remove; a chapter also lists its scenes'). The corkboard card's line uses
  `castOf` when set. summary.json's `cast` comes from `castOf` (and `castChosen`), else the old appearances.
- Speed: `Library::entry` looks up an id index (`entryAt_`, rebuilt when entries_ grows or on a miss); `linksOf` uses
  `linksAt_` (entry -> positions in links_, rebuilt after `linksChanged()`, called at every change to links_);
  `entriesOf` sorts on lower-case names made once. Worldbuilding draws only the cards on screen (the rest only add to
  the height), caches the kind suggestions and the families by `changesMade()`. Measured with `studio_bench_seed`
  (tests/bench_seed.cpp: 600 entries, ~900 links) and `NORTHRAY_FRAME_LOG` (cjui: each frame's milliseconds
  appended to a file): 3.6 s a frame to ~0.11 s in Wine; the remaining time is drawing (Wine's Direct2D runs on the
  processor).
- Crowding: `Settings::entryList` (Cards / List beside the find box; one 44 px row per entry); families shown are the
  eight biggest of this kind (characters or creatures) with All N; a facet's values past six show the five with most
  entries (and the one being looked at) and "N more" (`wb_.facetsOpen`).
- Creatures: `families()` includes creatures; the bible's family lists (PDF and website) and `relationsOf` treat a
  creature's family links like a character's (same-kind links in Family, not under Relationships).
- Tested: studiocore 1656 checks (cast order, outline round trip and unknown names, deleted entries, creature families
  and the PDF's creature Family). In Wine: the 600-entry library (timings above, Cards and List, eight families of 47
  with All 47), Who's there on Dragonfall's Chapter 1 (Maren only; the card said "with Maren"; summary.json's cast was
  [Maren], castChosen true).

## 0.58.0: Jump back in for NorthRay Launcher (21 Nov 2026)

- `Settings::recentBooks` (book id, chapter id; newest first, eight at most, in settings.json; cleared with the library
  folder). `noteRecentBook()` runs with every summary tick: while the Writing workspace has a book, that book and the
  chapter in the editor go to the front, and books gone from the library drop off. summary.json gains `library` and
  `recent` (up to six: book id, title, series line, cover path, chapter id and label, words).
- `--open-book <id> [--chapter <id>] [--library <folder>]` on the command line (`handleCommandLine`), or, when the
  Studio is already running, the second launch sends the same as JSON in WM_COPYDATA (`kOpenBookMessage`, "NRBK") before
  bringing the window forward. `openFromOutside` refuses a book from another library with a note, opens Writing on the
  book and selects the chapter if it's still the book's.
- Tested in Wine: summary.json listing Dragonfall at The Storm Wall; the Launcher's card opening a closed Studio at The
  Storm Wall (with the Studio's own last place cleared), and switching a running Studio from the Library to it.

## 0.57.0: family and relationships (21 Nov 2026)

CJ's requests 8-13.

- Relations: "Engaged to", "Former partner of" and "Triplet of" (each its own reverse) and "Used" / "Used by". `relationsFor`
  offers Founded / Founded by, Used / Used by, Mentor of, Scene of and Origin of for more kinds (group, race, realm,
  thing, lore, magic, event), and creatures get Sibling, Twin, Triplet, Half-sibling, Partner and Former partner.
  `isFamilyRelation(label)` replaces the four copies of the family label set (app relationships list, chip menu, bible
  export). `customRelations` leaves out a label that is now built in, so an old world-made "Used by" goes quietly.
- `Family` gains `formerPartners` and `partnerHow` ("married", "engaged", ""). "Engaged to" is a partner link (a couple
  in the layout); "Former partner of" isn't, so the other parent of a child hangs from the dashed parents-not-partners
  line and its in-law `joined` is "former". A triplet's own "Triplet of" links are followed one step, so Zia linked to
  Jimmy and Johney makes them triplets of each other (`how` "triplet", beating the "" a shared parent would give).
  Layout keeps twins and triplets adjacent; both renderers bring a group of twins or triplets down from the mean of
  their centres.
- Import words: "ex-/former/one-time/estranged" + a partner word, "ex", "divorced from", "separated from" -> Former
  partner of; fiancé(e), betrothed, engaged to, intended -> Engaged to (no longer Partner of); triplet words; "mate" ->
  Partner of; "uses" -> Used. `Import::noGender`: characters among the made, updated and extra entries with a family
  link to another character and no gender/sex detail line; the import note lists them.
- App: the Family section (and its tree panel) on creature pages too, listing and making creatures; a Former partners
  row; + Partner asks partner / married / engaged / former; partners read wife, husband, fiancé, fiancée; the tree's
  in-law line says Engaged or Ex-partner; "triplets" over triplets with no parents drawn.
- Tested: studiocore 1641 checks (the ex-husband case, an engaged pair, triplets through one linked triplet laid out
  together, twin wyverns, the gender list, the wordings built in and the old custom one dropped, the import words).
  In Wine: a file of those pages imported (the note named Emma Test), Lysa Test's page and tree (Ralos Test under Former
  partners and as Ex-partner beside Lyra, the triplets from one point), Ra'min's Family part with K'alis as twin
  sibling, Elliot Test with Emma Test engaged.

## 0.56.0: notes per book (21 Nov 2026)

CJ's import requests 5-7.

- entry_paste: `bookForLabel` (the old matching, now public: title, title in the label or the label in a title of 4+
  characters, "Book N" in reading order when the label isn't a title). In `apply` a book whose title has a colon is
  tried first: the parser reads "Alvora: The Fall of Valona: text" as the label "Alvora", so a book whose title's part
  before the colon is the label and whose rest begins the text is the hit (the rest, a "(Book 4)" and punctuation are
  taken off the text); this runs before `bookForLabel`, whose containment rule would otherwise give the book to
  "Alvora" with the wrong text. A label that isn't `looksLikeBookTitle` (sentence openers, or a word of 4+ letters in
  lower case) after a matched note is more of that note ("Later: ..."). Other unmatched labels are kept as book notes
  keyed `kLaterBook + label` ("title:..."), reported in `unmatchedBooks`, instead of going to the notes. Each line in a
  Notes per book block is a paragraph ("\n\n").
- `laterBookNotes(entry)` and `claimLaterBookNotes(lib, world, book, booksInOrder)`: kept notes whose label now names
  a book move onto it (after any note it has). No schema change: the keys live in the page JSON's `bookNotes` like book
  ids, and everything that lists notes per book goes through the books, so they're ignored there.
- App: the entry page shows kept notes after the books' ("IN SHARDS OF LIGHT", a line saying why, Remove);
  `drawWorldPage` claims whenever `changesMade()` has moved (`wb_.claimedAt`); the paste note says the notes are kept.
- Tested: studiocore 1564 checks (paragraphs and "Later:" kept with the note, a colon title, two later books kept and
  then claimed by title and by number, sentence starts not taken for books; the Tom and odd-title fixtures now keep
  their notes for later). In Wine: a page imported onto Ada Wren with paragraphs and a note for "Shards of Light";
  after renaming Dragonfall to Shards of Light in the library file, the note had moved onto it.

## 0.55.0: pictures, renames, removes and merges in imports (21 Nov 2026)

CJ's import requests 2-4 (claude/studio-import-family-requests-2026-11-21.md).

- entry_paste: `Page` gains `picture`, `gallery` (path, caption), `formerly`, `mergeFrom`, `mergeInto` and `remove`, from
  new slots (Picture/Main picture/Image/Portrait; Gallery/Pictures/Images as a block or "a.png; b.png | B" on one line;
  Formerly/Former name(s)/Previously/Renamed from/Old name; Remove/Delete with yes; Merge into/Merged into/Merge with;
  Merged from/Merge in). Gallery lines are "path | caption", taken only while they look like paths (a folder separator,
  or an extension of up to five letters or digits), and a known "Label: value" or a marked heading ends the block, so
  "Appearance" after a gallery is still a section. `blankPage` has Picture and Gallery lines.
- `apply(..., baseFolder)`: each path (relative ones from `baseFolder`) read if it's a regular file under 80 MB that
  `imageInfo` recognises, added with `addArtwork(..., "Bible")`; Picture sets `imageBlob` and joins the gallery; Gallery
  pictures are added (or take the caption) and the first becomes the main picture when there's none. Paths that fail
  go to `Report::missingPictures`.
- `importPages(..., baseFolder)`: pages parsed once; an entry is found by name (kind, then any), a `Formerly` name, or a
  unique other name (renamed by `apply`, recorded in `Import::renamed`). Remove and Merge into pages are handled first
  and skipped after: `trashEntry` (`removed`), `mergeEntries(into, it)` (the merged entry and its links kept in
  `mergedAway`/`mergedAwayLinks`; the kept one noted as updated), or a rename when nothing has the Merge into name.
  "Merged from" names are merged into the page's entry before pages are applied. Unmatched names go to `notFound`.
  `Import::words` adds renamed, merged, removed and pictures.
- App (`studio_paste.cpp`): a file's folder is passed as `baseFolder`; the confirmation counts renaming, merging and
  removing pages; with renames, merges, removals, unmatched names or unreadable pictures the result is a message box
  listing them (else the flash as before). Undo restores merged-away entries (`restore`, then their text and links)
  and removed ones.
- Tested: studiocore 1547 checks (parsing each line, a blank page leaving them empty, a heading after the gallery;
  an import renaming by Formerly and by other name, a picture and a captioned gallery picture from relative paths, a
  missing one reported, Merge into and Merged from with a link moving, Remove, two unmatched names, the same import
  again changing nothing, Merge into a new name renaming, a single paste with a picture). In Wine with a file and two
  PNGs beside it: Maren renamed and pictured with her gallery, New place merged into Akunda, Demon removed, the missing
  picture listed.

## 0.54.0: plans fill in the chapters a book has (21 Nov 2026)

From CJ's import requests (claude/studio-import-family-requests-2026-11-21.md, item 1): Shards of Light's chapter
details couldn't be imported without duplicating all 23 chapters.

- planning: `importOutline` matches each item to a node the book has before making one. A part by title; a chapter by
  title, then by `titleCore` (the title without a leading "Chapter 3:" / "3." / "Ch. 3", lower case), then by
  `titleNumber` among the story's chapters (matter 0; front and back matter match by title only), unless the title's
  core names another chapter; a scene by title within its (matched or new) chapter. Each node matches once. A matched
  node gets the plan's synopsis, status, target and viewpoint only when given, its place and when replaced, threads and
  beats added; its title is kept. `OutlineImport` gains updatedParts/Chapters/Scenes and `updated`; `PlanningImport::any`
  counts them. `parseOutline` starts a chapter at a numbered line (`numberedChapter`: "Chapter 3", "Chapter 3: Ashes",
  "Chapter 12 - The Wall", not a sentence), keeping the line as its title.
- The app's import note: "Filled in 3 chapters already in the book, matched by title or chapter number."
- Tested: studiocore 1520 checks (number and core parsing; a book with a part, a numbered chapter, a titled one with a
  scene and a front-matter prologue: matched by core title, by number, by scene title; untouched fields kept; threads
  added; a new scene under its chapter and a new chapter under its part; exporting and re-importing adds nothing; a
  number naming another chapter's title goes to that chapter). In Wine on The Grey Wanderer: a plan with "Chapter 1",
  "Chapter: Ashes and Embers", "Chapter 3: The Storm Wall" and a new chapter: three filled in (the third by its title,
  not its number), one added.

## 0.53.0: more for NorthRay Capture (20 Nov 2026)

- `writeSummary` adds the chapter's id, status, target, viewpoint and place (name and picture path; a place's map when
  it has no picture), story day (from the timeline), cast (characters from `appearancesIn`, up to six, with pictures;
  `castCache_` when Planning hasn't worked them out), the world's accent, the workspace, and the sprint.
- The editor sends `{type: "sprint", running, end, minutes, words}` while a sprint runs (when its words change) and
  `{running: false, finished, words, minutes}` when it ends; the app keeps `sprint_` and writes the summary at once.
- Capture's side is in apps/capture/docs/ARCHITECTURE.md, section 59.

## 0.52.0: the timeline (20 Nov 2026)

- Core (`planning.hpp`): `nodePlaces`/`setNodePlace` (setting `nodeplaces:<book>`, node -> place or realm entry);
  `timelineEvents`/`setTimelineEvent` (`timeline:<book>`'s new `events` object, entry -> {day}). Outlines read and write
  `Place:` (also Where/Setting/Location), matched to places and realms by name or other name; unknown ones reported.
- App (`drawPlanTimeline`): a toolbar with Lanes (`planPref` "lanes": viewpoint, thread, place, one) and zoom (- Fit +;
  Ctrl+wheel through `zoomTimeline`, keeping the day under the pointer still; `pl_.tlZoom` pixels per unit, 0 to fit).
  Tick steps 1-2-5. With thread lanes a card is drawn in each of its threads' lanes (the reading line uses its first).
  A strip of Story events (the bible's `event` entries placed for this book) with dashed lines through the lanes; a
  flag's menu opens the entry or takes it off. Cards and events not placed wait below as chips.
- Dragging (`planMouseDown/Move/Up`, `pl_.tlDrag.kind`): 0 a card along (whole units from where it started), 1 a card
  chip onto the timeline (day from the pointer, `tlX0`/`tlDay0`; dropped only inside `tlDropArea`, shown with a guide
  and a day pill), 2 an event along, 3 an event chip onto it. The panel's "Where it happens" (`choosePlace`).

## 0.51.0: the corkboard (20 Nov 2026)

- Board preferences in `plan:<book>` beside the target (`planPref`/`setPlanPref`): `layout` rows|columns, `cardSize`
  small|medium|large (190/232/300 wide; Ctrl+wheel), `colourBy` viewpoint|thread|status, as segmented controls under the
  header. `drawPlanBoard` draws every card with one `drawCard` lambda; heights follow the size, and the who line, tags
  and length are placed from the card's foot.
- Editing on the card: `pl_.cardEdit` (FName or FSynopsis) places that field over the title or synopsis of the selected
  card (loading the fields first), focuses it once, and ends when focus leaves it (Enter or Esc, or a click elsewhere),
  committing. `panelField` leaves a field being edited on a card unplaced ("Being edited on the card"). The status word
  and the viewpoint line open menus (`chooseViewpoint`, shared with the panel). The card's parts are hit ids
  `pl:card:<id>|title` etc., so dragging from them still moves the card.
- Columns: a column per part (and one before the first part), scrolled with Shift+wheel (`pl_.boardX`, `boardW`).
  Cards drop above or below each other (`horizontal = false`); a part's head and the rest of its column are `Drop`s with
  the new `into` flag (always inside). The drag indicator follows the drop's orientation.

## 0.50.0: Plot threads, structures and planning as text (20 Nov 2026)

- New portable module `studio/planning.hpp` (src/planning.cpp, tested in `testPlanning`): story structures (eleven built in,
  plus the author's own per world or independent book in setting `structures:world:<id>` / `structures:book:<id>`), the
  book's structure (`structure:<book>`: a beat now holds a list of chapters, the old single id is still read, and `notes`
  per beat), plot threads (`threads:<book>`: threads with id, name, colour, about; and node -> thread ids), and text
  formats for all three with `importPlanning` / `planningText` (one text: "Structure:" blocks, "Thread:" blocks and the
  outline with "Book structure:", "Part:/Chapter:/Scene:" or Markdown headings and the fields Viewpoint, Status, Target,
  Threads, Beat, When). Structures import first, then the outline, then threads, so chapter numbers count new chapters.
- The app's old in-file templates and `structureOf`/`setStructure` are gone; studio_plot.cpp uses the module. New focus
  kinds Thread, Beat and Structure (contextSeries = the book) load and save through `loadPlanFields`/`commitPlanFields`;
  your own structure is edited as text in the panel (FTemplate).
- `nodeShown` applies the status, viewpoint and thread filters on the corkboard, the timeline and the structure bar.
- Cards grow a row of thread tags when the book has threads. Before there's text, chapters without a target count as
  long as the average target on the structure bar.

## 0.49.2: Planning (20 Nov 2026)

- `selectCard`: a second click on the selected card within 450 ms opens it in Writing.
- Structure: the length bar draws "N  Title" where a segment is over 90 px (number only over 26 px) with a tooltip;
  each beat's chapter is a field-like box (surface, rule, drawn chevron, "N · Title" or a faint "Choose a chapter...")
  opening the same menu. Checked in Wine.

## 0.49.1: sprints and targets in the outline (20 Nov 2026)

- Editor: `sprint` {end, minutes, done, base}; `#count` is a button opening `#sprintmenu` (10/15/25/45 minutes, or
  stop); a 1 s tick redraws "mm:ss · +N words"; words are the chapter's now less its words when the sprint reached it,
  plus `done` from earlier chapters (kept when `load` brings another, `base` reset after the new state). The end (or
  stopping) gives a `notice`. Nothing is stored. Tested in the harness across two chapters (+5, then +8).
- Outline (`drawBinder`): a 2 px line under a chapter or scene with `targetWords`, filled towards it (gold at 100%),
  with a tooltip of the numbers. Checked in Wine.

## 0.49.0: writing, calmer (20 Nov 2026)

CJ: too many underlines, typing feel, moving around, the page look. Checked with tools/editor-harness.cjs.

- `writingView` v3: hints default "quiet"; settings below v3 move from "full" to "quiet" once (sent back so the app
  keeps it). `hereLook` puts a node decoration `here` on the top-level block holding the selection; CSS hides style
  hints (not spelling) inside it, so nothing appears under the cursor while typing. Hints are 1 px.
- The load message carries `chapters` (every node of the book in manuscript order with title, kind, depth and words);
  `#chapname` is a button opening `#chapmenu`, which sends `openNode` (the app checks the node is the book's and
  selects it).
- `spacing` (close 1.45, normal 1.65, open 1.9, double 2.2) as `--line`, in Aa.
- `savedText` keeps the last "Saved ..." while a save is pending (only "Saving..." before the first).

## 0.48.5: nested places on the cards, into Writing, an editor harness (20 Nov 2026)

- Cards (Places, and Everything) with nothing found and no type filter: only places whose direct place parent
  (`placePath(...).back()`, a place) is the one looked into (`wb_.facet = "under=<id>"`, roots when none) are shown;
  `wb_.placeKids` counts children for an "N inside ›" button on each card (detail chips leave it room); a path (All
  places › ... › here, and "Open X's page") heads the cards when inside one; `newEntry("place")` while inside adds
  "Located in" it.
- `openLastWriting()`: the Writing tab or Ctrl+W with no book chosen opens `settings_.lastBook`, else the most recently
  modified live book.
- `tools/editor-harness.cjs`: Writing's editor in Chromium with a stand-in WebView2 host (`window.chrome.webview` with
  postMessage recorded and messages delivered), sending `view` (names, book font) and `load` (a chapter from the paste
  fixtures), then screenshots: the page, typing, the Aa menu and the hints list. The native parts of Writing are
  checked in Wine, where WebView2 isn't available.
- The style select is 140 px wide.

## 0.48.4: entry pages (20 Nov 2026)

- `wb_.anchors`: each section of an entry page records where it starts (content y) as it's drawn (Family, In this
  place, Map, Gallery, Members, Relationships, Notes, Appears in); the next frame draws an "On this page" row of links
  under the details (when three or more) that scroll there.
- Relationships: a character's family links to other characters (Parent of ... Foster child of) are left out (they're
  under Family, where the chip menu changes or removes them); the rest sorted by how they read from this entry, then
  by name, the label shown once per group with a rule between groups. Tested in Wine on Ada Wren.

## 0.48.3: the places outline (20 Nov 2026)

- Places' cards view has Cards / Outline (`wb_.placesOutline`). `drawPlacesOutline`: places and realms by their
  `placePath` parent, realms first then A to Z, rows indented 26 px a level with a drawn chevron (`wb_.collapsed`), the
  type facet and the count inside. Rows are `wb:tree:` drag sources and `Drop::KindOf` targets; while dragging, a strip
  at the foot takes the place out of everything. `setKindOf` hands places and realms to `setPlaceIn`, which refuses a
  loop (`placePath` of the new parent), removes the place's up-links (Located in / Part of, and Contains / Includes to
  it) to places and realms, and makes "Located in". Tested in Wine (Akunda dragged into Highcliff and back out).

## 0.48.2: the same on the website (20 Nov 2026)

- `familyLines(lib, view, entry)` (bible_export) builds the labelled lines once; the PDF's Family and the website's
  family box both use it (the website's names are links). Tested on Tom's and Ralph's pages.

## 0.48.1: family by kind in the bible's PDF (20 Nov 2026)

- `printableSource`: a character's Family lists each relative under what they are (from `kinWord` and the gender
  line): Mother / Father / Parent, Wife / Husband / Spouse for a "Married to" link and Partner otherwise, Twin sister,
  Half-brother, Stepson, Adoptive mother, Foster child...; relatives of one kind share a line with a plural label
  (Daughters, Wives, Children). Tested (Tom: Twin sister, Half-sister, Adoptive sister, Father; Ralph: Wives, Stepson,
  Adopted daughter; Lillia: Adoptive father and mother).

## 0.48.0: places and maps (20 Nov 2026)

- **Map viewer** (`studio_world.cpp`: `openMap`, `drawMapView`, `mapMouseDown/Move/Up`, `mapWheel`; state in `wb_.map*`):
  the map fitted to a board under a header (back, "Up to the map of ..." for a place pinned on another map, + Pin,
  Replace), `mapZoom` 1-8 about `mapCX/mapCY` (the map's point at the board's centre, clamped so a zoomed map covers
  the board); the wheel zooms keeping the pointer's point still; dragging the background pans; a pin pressed and moved
  is dragged (saved on release), pressed and released opens `pinMenu`; while pinning, a click places it. Labels are
  placed greedily without overlap (the hovered or dragged one first, always shown); a ring marks a pinned entry with
  its own map. The page's map, its "Open the map" link and the Places list's map cards open it.
- `pinMenu` offers "Open the map of ..." for entries with a map; `pinOnMenu` (the pin chooser) is shared.
- **Place pages**: `placePath` (Located in / Part of / Contains / Includes up through places and realms; Kind of for
  creatures) drawn as links beside the back link; `drawPlaceSection` ("In this place": places inside, Lives in /
  Home of, Born in / Birthplace of, Based in / Base of, Took place in / Scene of; + Place inside makes a place Located
  in this one).
- Tested in Wine: the Highcliff map opened from its card and page, zoomed with the wheel, panned, a pin dragged and
  kept, Fit; a place page's section and a new place inside it with its path.

## 0.47.0: one tree per family, how people joined, replace-all import, the bible site (20 Nov 2026)

From CJ's own Alvora bible PDF: the Smiths shown twice (from Iris through Violet, and from Maria), the Crystallines
twice (from Mah'los, Zah'ra's brother, and from Kion), and partners labelled "married in".

- `families()`: every possible founder (no parents; children or brothers and sisters; not married in) gets a
  bloodline layout; candidates are taken biggest first and one whose own people are more than half in a family already
  taken (or whose founder is) is dropped. Bloodline founders now include each parentless founder's parentless brothers
  and sisters.
- `FamilyLayout::Person::joined` for in-laws: "married" (a "Married to" link to one of the family), "partner", or
  "parent"; the app's cards say Married in / Partner / Other parent, the picture married in / partner / other parent,
  and its key "from another family".
- `paste::clearEntryText` (other names, pronunciation, summary, details, sections, book notes, notes, spoilers, every
  link; name, kind, picture, gallery and map kept) and `importPages(..., replaceAll)`, which clears the matched entries
  before applying any page. App: a choice menu before the import's confirmation when pages match entries, and "Replace
  all its text with what you've copied" (`pasteFromClipboard(true)` -> `pasteEntryPage(..., replaceAll)`); undo as
  before (the entry and links as they were).
- Bible website: `kind-<kind>.html` per kind (A to Z; characters grouped by their gender line when most have one), the
  nav and crumbs pointing there; the home page shows 8 per kind (pictured or summarised first) and "All N ...";
  `kinWord` in the family box; `Site::treeOf` (person -> their family's tree anchor and title, in-laws to their
  partner's) for a "see the tree" link; families.html with chips, anchors and trees at their own width in a
  scrolling frame; the entry's name block (`header.ehead`) above the layout; the phone nav one sliding row.
- Typesetting: a picture that doesn't fit the room left on a page but would at 70% or more is shrunk to stay (a family
  tree under its chapter heading).
- `studio_bible_dump <repo> <out>` (tests/bible_dump.cpp): CJ's paste fixtures plus a family, places and a language,
  shared as a site in every theme and a PDF, for looking over.
- Tested in core (1442 checks: Smith and Crystalline shapes give one family each, partners and marriages labelled,
  replace-all import clearing text and links but keeping the picture, site page counts with kind pages).

## 0.46.0: kinds of family, more typefaces, tidier cards (20 Nov 2026)

CJ: the world bible stays the focus; sibling kinds in the tree and relationships; every part of the bible must import
from the templates; more built-in fonts.

- **Relationships** (`entries.cpp`): "Twin of", "Half-sibling of", "Step-sibling of", "Adoptive sibling of", "Foster
  sibling of" (each its own reverse), and "Adoptive parent of"/"Adopted child of", "Step-parent of"/"Stepchild of",
  "Foster parent of"/"Foster child of"; offered for characters and in the bible export's family box. `relationFor` maps
  the wordings (twin sister, half-brothers, stepmother, stepson, adoptive father, adopted daughter, foster brother...)
  and no longer strips "adoptive"/"step" as prefixes. `blankPage("character")` has a Family line per kind.
- **Family** (`family.cpp`): `Family::how` per relative: "" (birth / full), "adoptive", "step", "foster", "twin",
  "half". A linked sibling takes its link's kind; one found through a parent is half when the birth parents differ, or
  the shared parent's kind; the closest kind wins across parents. `FamilyLayout::parentHow` per (parent, child) and
  `siblings` ({a, b, how, sharedParents}) for twins and brothers and sisters joined only by their own link. Units with
  a person holding two or more partners put them in the middle; twins' units are moved side by side. Bloodline
  founders are followed from founder to founder (partners and other parents with no parents), and `families()` skips a
  founder whose children are already in a family, so a man with two wives gives one family. `FamilyGroup::name` tells
  same-surname families apart by the founder's first name ("The Smith family (Hal's)"); `familytree::title` uses it.
- **Drawing** (app and `family_tree.cpp`): a child hangs from their main parents (birth, else adoptive, foster,
  step); other parents get a dotted elbow line; adopted/step/foster lines are dotted with a small label; twins come
  down from one point (the line runs to that point); unparented sibling pairs get a bracket labelled by kind; each set
  of parents over a row has its line at its own height (`busShift`); key: "adopted, step or foster" (the picture adds
  it only when used, and is at least 700 pt wide with a key).
- **App**: `kinWord` ("twin sister", "stepfather", "adopted son") on the Family section's chips and the tree panel;
  `familyChipMenu` (open, change kind, remove the link: every family link between the two goes, then the chosen one
  is made); `addFamilyMember` asks the kind first.
- **Cards**: the cards view is up to 1,640 px wide (an entry's page keeps 980); columns of at least 290 px; summaries
  through `linesOf(gfx, text, width, font, lines)` (cut at a word with an ellipsis by DirectWrite's own measure, cached)
  under a clip, so they can't run under the detail chips on Windows. Tree card names use it too.
- **Fonts**: 14 more families in `apps/studio/fonts` from Google Fonts (via the @expo-google-fonts packages; OFL, Special
  Elite Apache 2.0; fsType 0): EB Garamond, Libre Baskerville, Lora, Alegreya, Spectral, Source Sans 3, IM Fell English,
  Cinzel, Uncial Antiqua, MedievalSharp, Caveat, Dancing Script, Special Elite, Noto Sans Runic, each with `name.txt`.
  They appear wherever the app's fonts are listed (Typesetting, covers, EPUB); the bible website's `fontDefs`/`fonts()`
  gain them (the @font-face family is the stack's first name). The editor's typeface list adds "Built in" (handwriting,
  typewriter, runes, old print, display) from the app folder on `fonts.nrstudio.localhost` (now in editor.html's
  font-src); words marked with them resolve through `familyFolder` across the app and world folders.
- Tested in core (1430 checks: kinds both ways, half/step worked out, layout kinds, twins adjacent, a filled blank page
  pasted making every kind, wordings, two Smith families named apart, the picture, the built-in families and a site
  with Cinzel and EB Garamond copied in) and in Wine (cards at full width, a sibling changed to Twin from its chip and
  drawn from one point, the founder's tree).

## 0.45.0: family trees reworked, and printed (20 Nov 2026)

- `studio/family_tree.hpp` (`studiocore`, portable, tested): `familytree::title` names a family ("The Yerasuun family" by the surname most of its people share, else "Tobias's family"; "…'s family tree" for one person's own tree). `familytree::render` draws `Library::familyLayout` to a PNG for paper: cards 196 × 80 (picture through `stbi_load_from_memory` or initials, a two-line name in Gentium Book Plus through FreeType, a vector gender sign and one detail), partner lines (double for a marriage), a dashed line joining co-parents who aren't partners, child buses, "married in" for in-laws, an optional heading and key, and `turnWide` turning a tree wider than 1.3 × its height a quarter for a book page.
- `bible_export`: `Options::treeFonts` and `treeFolder`. The printable PDF gets a "Family trees" part (one tree a page at scale 3, turned when wide) when family is included and it isn't a reader's guide (trees show later births); the website gets `families.html` and `images/familytree-<root>.png`, linked from the nav and home page.
- App: the tree sits on a sunken dotted board with a picked-person bar (name chip, + Parent / Partner / Child / Brother or sister), own-tree/whole-family links, Save as a picture… (`IFileSaveDialog`, scale 2), a key and a floating zoom cluster; the same card design as the printed tree; co-parents in a row are always joined.

## 0.44.0: the Library polished (20 Nov 2026)

- `bookStatusColour(BookStatus)` (a colour per status, light and dark) and `statusTag(x, y, status, maxW)`: a
  tinted pill with a dot. `wordsText(n)` ("12,340 words", "No words yet").
- **Shelf** (`bookCard`, rows now cover × 1.5 + 84): the series number, the title, the status tag, the word count,
  and a 3 px bar under the cover towards `bookTarget` (in the ribbon colour once reached).
- **List** (`bookRow`): Title (centred when there's no subtitle), Series (the name, "Book N" beneath, "and N more"
  for a book in several), Status (tag), Words, Changed. `seriesLine` reads "Name · Book N".
- **World and series pages**: `booksTotals` under the description or header: books, words, last changed.
- **Book panel**: an at-a-glance box (words, chapters, last changed; with a target, a bar and "N% of …").
- `panelImage`: an empty picture is a 48 px (wide) or 96 × 60 box reading "No picture yet".
- Tested in Wine: a world page with totals and the list, All books as list (series and numbers, words, tags) and
  shelf (tags, words, the target bar on Dragonfall), the book panel's box, the shorter empty picture boxes.


## 0.43.0: Worldbuilding polished (20 Nov 2026)

CJ asked for the same polish as Writing's bar for each part of the Studio, one at a time; Worldbuilding first.

- **Find in the bible**: a new field `FFind` (cue "Find in the bible: a name, a word"; Esc clears; not committed,
  pasted pages or cleared with the others), `find_`. The cards view filters on every typed word appearing in the
  name, other names, summary or details; while finding, the kind check, family trees, maps and the creature tree are
  hidden and an empty result says so. The box has a drawn magnifier and clear cross.
- **Cards** (250 px minimum, 118 tall): a 72 × 90 picture or a 64 px initials ring; the kind and facets (not gender,
  which is the drawn sign `drawGenderSign`: ring and cross, ring and arrow, or ring and stroke); the name; two lines of
  summary (wrapped, trimmed); up to three detail chips (label faint, value ink) from the first non-facet "Label: value"
  lines that fit.
- **Sidebar**: "ENTRIES" and "THE WORLD" headings; kinds with no entries drawn in the muted ink and without a count.
- **Kind suggestions**: a one-line note ("2 entries may be filed under the wrong kind. Check ›") until opened
  (`wb_.kindsOpen`), with Hide on the open card.
- **Overview panel** (no entry open): the world's name and count, a bar per kind in use (click to filter), the five
  most recently changed entries, and actions (new entry, Import many pages, `copyBlankPageFor(kind)` with the world's
  template, Share the bible). `copyBlankPage` and it share `copyBlankPageText`.
- **Entry panel**: "Undo the paste" stays at the top after a paste; Fill this page and Copy a blank page moved to a
  "PAGES FROM ELSEWHERE" section at the foot. "A creature? (a named one)" became "Kind of creature (for a named
  creature)" with "Not a creature".
- **Everywhere**: `panelChoice` draws a field-like box (surface, rule, hover) with the value left-aligned and a drawn
  chevron, instead of a centred button.
- Tested in Wine: the overview with the summary panel, Characters with the drawn signs and grouping, the find box
  narrowing to two entries and clearing, the kind note opening and hiding, an entry page with the new panel.


## 0.42.0: the writing bar, like a word processor's (20 Nov 2026)

CJ: the bar at the top when writing needed a lot of work, and the font choice smoothing out, based on Word.

- **editor.html**: `#bar` is a ribbon of `.grp` groups (`data-group`, `data-prio`, `data-label`), each a `.row` of tools
  and a `.cap` caption: Style (the paragraph-style select in `.select-wrap` with a drawn chevron), Font (the typeface box
  `#fontbtn.combo` with `#fontname`, B, I, U, Sc, and a new Link button), Paragraph (quote, bullets, numbers), Insert
  (scene break, picture), Review (comment, other words), Edit (undo, redo), View (Aa, and `#morebtn`); on the right
  Chapter (`#hints` as a pill, ‹ `#chapname` ›) and the status (`#count` over `#saved`). Icons are inline SVG drawn
  for the Studio (stroke `currentColor`), so they follow the theme; every tool has `data-label` and `data-key`.
- **editor.css**: the ribbon's look (30 px tools, 6 px radius, pressed tools in the accent tint), the styled select and
  combo, the pill, `#moremenu` and the typeface list (`.fm-item`, `.mm-head`, `.fm-add`), all from the palette
  variables (light, dark, warm night).
- **editor.js**: `fitBar()` (on a ResizeObserver) folds groups below priority 9 from the least used until
  `scrollWidth` fits; `buildMoreMenu()` lists the folded groups' tools by name, icon and shortcut, and runs the hidden
  tool's own mousedown. `selectionFont`/`updateFontBox` show the selection's typeface by name, in its font ("Several
  typefaces" when mixed, the book's typeface by name from the view message's `bookFont`). The typeface list: "This
  book" (the book's typeface), "This world's fonts" (each in its own font, or a note when there are none), and "Add
  fonts to this world…" (`openFonts` to the app, which opens Worldbuilding › Fonts). `setChapName` from load and title.
- **App**: `sendView` adds `bookFont` (the Typesetting design's family name); `openFonts` is handled in Writing.
- Tested in Chromium at 1200 and 760 px, light and dark: the groups and captions, folding into More and a tool run
  from it (a list made), the typeface box naming the selection's font, the list in each font, a font set from it.


## 0.41.0: words in a world's fonts (20 Nov 2026)

CJ: the world's fonts are for use within chapters, for runes, symbols or handwriting.

- **Document**: a `font` mark, `attrs.family` = a world family's id (`[a-z0-9-]{1,64}`, checked by the sanitiser;
  one per text run).
- **Typesetting**: `Span::font`; `Shaper` takes the font folders and opens a marked family once (`familyFor`), picking
  its style by bold and italic; a family that isn't there falls back to the book's and is reported in
  `Book::warnings`. The PDF embeds and subsets whatever faces the display list uses, so nothing else changed.
- **Ebook**: marked words become `<span class="ff ff-<id>">`; `ebook::fontsUsed(src)` lists the ids;
  `ebook::worldFontCss(folders, id, url)` writes an @font-face per style ("NR F <id>") and the class rule. The EPUB
  embeds each under `fonts/<id>/` with its licence when `fontMayBeEmbedded` allows (a note otherwise);
  `EpubOptions::fontsFolder` is now always set by the app. The ebook preview adds the same CSS with URLs from
  `fontUrl()` (the library's fonts host).
- **Editor**: the `font` mark (`span.ff.ff-<id>[data-font]`); the view message carries `fonts` (`editorFonts(book)`:
  id, name and each style's URL on `worldfonts.nrstudio.localhost`, now in editor.html's font-src); `setWorldFonts`
  loads them with the FontFace API and adds a class rule with CSSOM (the CSP keeps out inline styles, not these). The
  toolbar's Ff button (shown when the world has fonts) opens `#fontmenu`: "The book's own typeface" and each family,
  named in its own font; the selection gets the mark (or the stored mark, for what's typed next). `textBlocks` blanks
  marked words, so spelling and hints skip them; marked words have a faint dotted underline while writing.
- Tested in core (1317 checks: the mark kept and a bad id dropped, a page set with the world face in its fonts, the
  missing-font warning, the ebook span and CSS, an EPUB with only the words' font and its licence) and the editor in
  Chromium (the button and menu, the mark applied, the font loaded and used, spelling marks cleared). Inside the app
  the editor needs WebView2, so on Windows.


## 0.40.0: a world's own fonts (20 Nov 2026)

- **studiocore/fonts** (`fonts.hpp`, `fonts.cpp`): font folders are a list, "app fonts|world fonts" (`folders`,
  `joinFolders`, `familyFolder`: the first folder holding a family; ids with path separators refused). A world's own
  live in `<library>/fonts/world-<id>/` (`book-<id>` for an independent book: `scopeFolder`), one folder per family
  with `<Name>-<hash8>-<Style>.ttf` files (the hash keeps the process-wide font cache from serving an older file),
  `name.txt` and `OFL.txt` or `LICENSE.txt`. `inspect(bytes)` reads family (typographic name 16, else the face's),
  style (OS/2 weight 600+ is bold, fsSelection or the face flags for italic), variations (`fvar`), and refuses CFF
  (`OTTO`), WOFF, collections, files without `glyf`, and fsType restricted or bitmap-only. `importFiles` groups by
  family, keeps the weight nearest 400/700 when two files want one style (reporting the other), uses the first style as
  regular when a new family has none, replaces styles of a family already there, never takes a bundled id
  (`crimson-text-2`), and copies a licence beside the font. `familiesIn`, `renameFamily`, `removeFamily`, and
  `sample()` (a line rasterised with the typesetter's shaping into straight RGBA, for previews).
- Everything that sets type takes the list: `openFamily` and `fontFamilies` (name.txt names; duplicates by id once),
  the symbols fallback from the first folder (typesetting and covers), the EPUB's embedded typeface (with
  `LICENSE.txt` when there's no OFL), and the bible website, where `Look.headings/body` may be `family:<id>`: copied
  into the site as `"NR <id>"` with an @font-face per style.
- **App**: `fontFoldersFor(book)` (its world's, or its own when independent), `worldFontFolders(world, book)`;
  `typesetResources(book)`; Typesetting, Publishing (edition typesetting, EPUB, the ebook look), the cover designer and
  Share the bible use them. Worldbuilding › Fonts (`studio_fonts.cpp`, `Focus::Font`): Import fonts (multi-select file
  dialog), a card per family with its styles, licence, and samples (regular, italic, bold) drawn with
  `Gfx::drawPixels` from `fontSamples_` at twice the size; the panel renames (FName), imports more, or removes (listing
  books whose typesetting or cover uses it). The ebook preview serves the library's fonts from
  `worldfonts.nrstudio.localhost` (mapped beside the objects folder; ebook.html's CSP and ebook.js allow full URLs).
  Typesetting's typeface became a list (`side:ts:font`) instead of buttons; the cover's typeface list maps by id.
- Tested in core (1304 checks: inspecting styles and refusals, importing a family of four with its licence beside the
  bundled one, the lists, a cover and the bible website in it, samples, re-import, renaming, removing, two files for
  one style, an EPUB with a world font and a non-OFL licence) and in Wine (importing Gentium's four files and a CFF
  .otf through the dialog, the refusal note, renaming, the samples, the typeface in Typesetting's list and the book
  set in it).


## 0.39.0: many pages at once, templates for every kind (20 Nov 2026)

- **studiocore/entry_paste**: `kindNamed` (kind words and plurals: Characters, people, Bestiary, Magic systems...);
  `splitPages(text, defaultKind)` -> `Batch {kind, name, text}`: a page starts at a `Name:` line or a `# Title` line
  (a `Name:` straight after a title joins it); a kind heading (`# Characters`, `**Places**`, `== Creatures ==`,
  `Realms:`, PLACES) counts when a page follows it or it's a top-level `#` heading, so a page's own "## Magic" stays
  a section; `Kind: X` above or in a page sets that page's kind. With no `Name:` lines at all, headings carry the
  names: the shallowest heading level that isn't a kind or a part of a page is the pages' titles (deeper headings
  become the page's sections). Preambles and rule lines are left out. `looksLikeManyPages`, and
  `documentPagesText(sections)` for Word and OpenDocument files (the importer's sections with `doc::outlineText`,
  new: headings as Markdown, one level deeper than stored, list items as "- "; the importer's "Front matter"
  title dropped).
- `importPages(lib, world, book, pages, order, Import&)`: every page's entry found (name and kind, then name) or made
  first, then each page applied like a paste, so pages naming each other link. `Import` keeps the entries made, those
  updated with their earlier state and links, the entries made for other names, links and unchanged pages.
- Parser: a second "Details" heading is a section (Lore's template has a Details part and a Details section).
- **App** (`studio_paste.cpp`): "Import many pages…" at the foot of the Worldbuilding sidebar (a file: .txt, .md,
  .docx, .odt, UTF-8 or UTF-16; or the clipboard), and Ctrl+V on the cards with several pages. Pages with no kind get
  one asked for once; a confirmation counts pages by kind and those matching existing entries; a backup (and its
  copy) first; `wb_.importUndo` and Ctrl+Z restore updated entries with their links and trash what was made.
- The manual prints `blankPage` for every kind with a `Kind:` line; a test splits all ten joined together.
- Tested in core (1275 checks: every kind's blank page filled and read back, the joined templates, mixed pages with
  headings, Kind: lines, a repeated import changing nothing, Markdown and Word-style heading pages) and in Wine
  (four pages pasted on the cards, the confirmation, the Vale family appearing, Ctrl+Z taking it back). Word
  documents were checked through the importer with python-docx files in both styles.


## 0.38.3: family trees that keep families apart (20 Nov 2026)

- **Library** (`family.cpp`): `familyLayout(root, limit, bloodline)` returns each person with `inLaw`. A person's own
  tree is their ancestors straight up, their brothers and sisters, and the descendants of that generation; a whole
  family (`bloodline`) is its founders (the root, their brothers and sisters, and parentless partners or other parents
  of their children) and everyone descended from them. Partners and other parents who come from elsewhere are added
  as in-laws and never expanded, so two families joined by a marriage stay two trees. `families()` starts a family
  only from founders whose children's other parents have no parents of their own, names it by the surname most of
  its blood members share, and drops one-person groups. Tested in `studiocore_tests` (1164 checks).
- **App** (`studio_world.cpp`): `openFamilyTree(root, bloodline)`; the tree view has a toolbar (open the picked
  person's page, add a parent, partner, child or brother or sister to them, zoom out, fit, zoom in), a link between the
  person's tree and the whole family, in-law cards marked "Married in" with a link to their own family, the picked
  person's lines drawn in the ribbon colour, animated zoom and pan (`famtree:zoom`, `famtree:x`), click to pick and
  double-click (450 ms) to re-root. `drawFamilyPanel` shows the picked person's summary and close family as links.
  Keys while a tree is open: arrows look around, + and − zoom, 0 fits, Esc returns to the root's page.
- Tested in Wine: Alvora's two families shown apart, picking, double-click re-rooting, zoom buttons and the panel.


## 0.38.2: relationships that fill in, your own kinds of relationship, things made, a blank page (19 Nov 2026)

- `relationFor` strips "former", "ex-", "late", "step-" and the like, and knows more wordings (grandparents and other
  relatives as Family, crew of / part of / house / clan as Member of, instructor and tutor as Student of); a wording's
  relationship the kind doesn't offer falls back to the label itself ("Related to" for places).
- Finding a pasted name: by name or other name with "the" ignored, then a fuller form (an entry's whole name of two or
  more words among `nameParts` of the pasted one), never guessing between two.
- Names in Family and Relationships the bible lacks become entries of the relationship's first target kind (a person
  by default) and are linked; Race/Species and Realm/Plane detail values the bible lacks become Race and Realm
  entries. `Report::created` lists them, and the app's `PasteUndo::made` trashes them on Undo. (`others` is looked up
  again after each entry is made: the entries vector moves.)
- `blankPage(kind, sections, books)`: Name, Other names, How it's said, Summary, Details with suggested labels per
  kind, the world's sections, a line per book, Family (characters), Relationships with suggested labels, Notes,
  Spoilers. The parser ignores its blanks: a blank "Name:" doesn't take the next part's line, "Label:" lines without a
  value are skipped in Details, Family and Relationships, headings straight after blank parts still count, and an empty
  Spoilers leaves nothing. "Copy a blank page to fill in" in the entry panel puts it on the clipboard (CRLF).
- **The world's own relationships**: `CustomRelation {label, reverse}` kept as `relations:world:<id>` (or `:book:`).
  `guessReverseRelation` words the other side ("Admires" -> "Admired by" through a participle with irregular verbs;
  "Haunted by" -> "Haunts"; "Guardian of" -> "Has guardian"; otherwise the same both ways). `ensureRelation` adds one
  unless a built-in or existing label (or its other side) matches; `relationReverse(world, book, label)` reads the
  world's own first, then `reverseRelation`, and replaces it in the entry page, the bible export and the paste;
  `renameRelation` changes the list and every link of the world's entries in one transaction; `relationUses` counts.
  A pasted Relationships line `relationFor` doesn't know becomes one (and links like any other).
- Worldbuilding › Relationships (`studio_relations.cpp`, `Focus::Relation`): the world's own kinds with their other
  side and link counts, New kind of relationship, the built-in ones listed for reference; the panel renames (FName) or
  rewords the other side (FAlt), or removes it with its links after asking. Add a relationship lists the world's own
  after the built-in ones, and "A new kind of relationship…".
- Name parts leave out forms of address ("Her Highness" never makes "Her" a name), in the core and the editor.
- Tested in core (1157 checks: the Aaliyah page, a blank page pasted unchanged and partly filled, reverse wordings,
  renaming) and in Wine (Aaliyah pasted with Admires linked; renaming a kind with its link following).

## 0.38.1: pasting replaces, Reset the bible (19 Nov 2026)

- `paste::apply` replaces instead of merging: each part the page has replaces the entry's (name, other names,
  pronunciation, summary, all the details, each section and each matched book's notes, the notes); several headings
  for one template section are still put together. Relationship kinds the page lists (after `relationFor`) lose their
  old links (either direction) and take the pasted ones; kinds it doesn't list are kept. The app's `PasteUndo` keeps
  the links removed as well as added, so Undo puts them back.
- `Library::resetBible(world, book, everything, BibleReset&)`: every live entry trashed in one transaction; with
  `everything`, the settings `conlangs:`, `boards:`, `bible-share:`, `checks-ok:`, `kind-ok:` and each kind's
  `entry-template:` are cleared, their old values kept in the `BibleReset`; `undoBibleReset` restores both. The app
  (`resetBible` in studio_paste.cpp): "Reset the bible…" at the foot of the Worldbuilding sidebar, a choice of entries
  only or everything, a confirmation, a backup (and its copy to the backup folder) first, then Ctrl+Z
  (`wb_.resetUndo`) to take it back. Tested in core (1132 checks) and in Wine (both ways, and undone).

## 0.38.0: sharing the bible, more covers, worlds first (19 Nov 2026)

CJ asked for a nicer bible website with styling chosen before export, languages in the website and PDF, more cover
layouts, worlds on the start page, and races, realms and the like only from what he adds.

- **bible_export**: `Options` gains `pictures`, `family`, `languages`, `glossary` (website and PDF). `Look` (theme,
  mode auto/light/dark, accent, heading and body typefaces, title, tagline, cards, search, kindColours) with
  `toJson`/`lookFromJson` (unknown themes and bad colours fall back). Five themes (`themeDefs`: a light and dark
  palette, default typefaces, capitals for Grimoire; Night sky is dark either way, with a CSS star field) and eight
  typefaces (`fontDefs`: system stacks, and Crimson Text, Gentium Book Plus and Courier Prime copied from the app's
  fonts folder with their OFL and `@font-face`). `websiteCss(look)` builds the stylesheet from CSS variables (kind
  colours as `--k-<kind>`; a custom accent is mixed towards white in dark mode). The site: a sticky header with kinds,
  glossary, languages and a search box (`search.js` holds the names, other names, kinds and summaries; `site.js`
  filters them as you type, arrow keys and Enter, `/` to focus, and filters dictionary tables); the home page's hero
  (banner or an accent gradient), description, kind chips and cards (picture or initials, summary clamped); entry
  pages with a breadcrumb, sections (bulleted lines become lists), notes per book, map with pins, gallery, notes, and
  an infobox aside (portrait, details, family, relationships grouped by label), previous and next of the same kind;
  a glossary with a letter bar; `languages.html` (a section per language, columns only when used, a filter box).
  Responsive below 860 px; print styles. `languagesOf` reads `conlangs:world:<id>`/`conlangs:book:<id>`.
  `printableSource` adds a Languages part (a chapter per language: notes, then each word with pronunciation, part and
  meaning, letter headings over 30 words) and leaves out what's switched off.
- **App** (`studio_share.cpp`): Worldbuilding › Share the bible is a page (`wb_.share`, `Focus::Share`), choices in
  `ShareState` kept as `bible-share:world:<id>` (or `:book:`). Make (segmented), who it's for (chooser: you, or a
  reader's guide per book), what goes in (tick chips), theme cards drawn from `themeColours`, light/dark, colour
  swatches (theme's, world's, eight more; own colour typed in the panel's FAccent), heading and text typefaces, cards
  or lists, search and kind colours; a sketch of the site (`drawSharePreview`: header, banner with the world's banner
  picture, chips, character cards with their pictures) beside the choices when wide, below them otherwise. The panel
  edits the title (FName) and tagline (FDescription). For a PDF: the typesetting preset and typeface.
- **Covers** (`cover.cpp`): seven more layouts (arch, medallion, sidebar, stacked, starfield, ornate, modern), with
  `Canvas::disc`, `ring` (also an arch's straight sides), `diamond`, `glow`, and `drawPicture` taking an `inside`
  mask (arch and circle). The designer lists layouts two to a row for any number.
- **Start page**: `View::Worlds` (`pageWorlds`) is the default view and the first sidebar row: a card per world
  (banner or accent with bands, logo, name, counts of series, books and bible entries, three covers, the description,
  Worldbuilding and Open links) and one for independent books. `restorePlace` reopens Writing only; otherwise the
  library opens on worlds.
- **Facets**: realm and type of place have no built-in options (like race since 0.32.1): the bible's Races and Realms
  and values already written. "New realm or plane…" creates a Realm entry; "Write a new one…" adds a "Type: " line to
  the details and focuses it.
- Tested: core (1120 checks: themes, looks round-tripped and repaired, the site with languages, bundled fonts, search
  data, cards and the tagline; a plain site without the optional parts; the PDF's Languages part); the five themes
  rendered in Chromium at 1280 px light and dark (home, entry, search, languages) with no script errors; all eleven
  covers rendered with and without a picture; Studio in Wine (Your worlds, Share the bible's choices, the sketch
  following theme and tagline).

## 0.37.0: pasting, and choice sections (19 Nov 2026)

CJ asked for better pasting, for world bible sections that can be text or buttons, and to paste a whole character
sheet (his Tom, Sarrah, Light Magic and Telvana pages are test fixtures in `tests/fixtures/paste/`) so the parts go to
the right sections.

- **studiocore/entry_paste** parses pasted text into a `Page` (name, other names, pronunciation, summary, details,
  sections, book notes, relations, notes) and `apply`s it to an entry. Headings: Markdown, a whole line in bold, a
  known word on its own (`slotOf`), "Label:" with nothing after, or a short capitalised line after a boundary (a
  blank line, a sentence's end, a field or another heading), so pages with no blank lines still split. Text before
  the first recognised part (a chat's preamble) is dropped. `looksLikePage` needs two parts, one with a known name, so
  lists and sections with subheadings aren't taken for pages. Applying merges: empty fields filled, text added after
  what's there unless already present, details replaced by label, sections into the template section with that title
  or a part of it ("Appearance" -> "Appearance & personality"), book notes by title, else "Book N" by reading order
  when no title is given (a title that's no book's goes to the notes), Family/Relationships lines into links via
  `relationFor(kind, label)` when the named entry exists (by name, or an other name only one entry has), the rest
  into details. A second paste of the same page changes nothing.
- **Choice sections**: a template line "Title: A | B | C" (`sectionSpec`), with "(any)" after the title for several.
  The section is still keyed by its title and holds text, so changing the options never loses writing;
  `toggleSectionOption` keeps written words that aren't options. `entrySections` maps template lines to titles.
- **App** (`studio_paste.cpp`): every panel box is subclassed for WM_PASTE: a page onto the open entry, else the text
  cleaned (`cleanPastedText`: no-break and zero-width spaces, line breaks to the box's kind, one-line boxes join lines,
  other names with commas). Ctrl+V on an entry or the cards (new entry of a chosen kind), "Fill this page from what
  you've copied", and `PasteUndo` (the entry before, links added, or the entry made) for Ctrl+Z / "Undo the paste".
- **Editor** (`editor/src/paste.js`): `cleanPastedHTML` (Word markup, Google Docs' bold wrapper, and inline styles
  turned into tags, since the page's CSP stops `style` attributes being applied, so ProseMirror's style rules never
  matched pasted bold), `tidySlice` (curly quotes using the character before the cursor, dashes, ellipses, blank
  gap paragraphs and indents gone, "***" lines to scene breaks), `textParagraphs` for plain text. Pasted pictures go
  to the app as base64 (`pasteImage`, 40 MB limit) and into the artwork library, then the text.
- Tested: core (1088 checks: the four fixtures parsed and applied, links made to existing entries by name and other
  name, a second paste changing nothing, choice toggling); the editor's paste in Chromium (Google Docs' wrapper and
  span styles, Word markup, plain text, quotes and scene breaks); Studio in Wine (Ctrl+V on the cards making a
  character from Sarrah's page, a page pasted into a panel box with a link made, Undo the paste and Ctrl+Z, lists
  pasted into one-line boxes, choice and several-choice sections). Pasted pictures and the editor's paste inside the
  app need WebView2, so Windows only.

## 0.36.0: constructed languages (19 Nov 2026)

CJ asked for conlangs to be imported and exported, and for their words not to be marked as misspellings unless they're
misspelt.

- `studio/conlang` (studiocore, tested): `Language` (id, name, notes, words) and `Word` (word, meaning, part,
  pronunciation, notes). Kept per bible scope in the library's settings, `conlangs:world:<id>` or `conlangs:book:<id>`,
  as JSON (`toJson`/`fromJson`: nameless languages and empty words dropped, duplicate ids renumbered; at most 50
  languages, 50,000 words each). `importFile` reads NorthRay's .nrlang (JSON, one language or a "languages" list),
  CSV/TSV/semicolon files (quoted fields; a header row's columns recognised by name: word/conword/lemma/headword,
  meaning/gloss/definition/english/translation, part of speech/pos/class, pronunciation/ipa, notes; otherwise word,
  meaning, part), SFM/MDF lexicons (\lx, \ge/\gn, \de, \ps, \ph, \nt; sniffed in files without an extension) and plain
  lists (`word = meaning`, `word - meaning`, `word: meaning`, tab, or a word alone; a heading line skipped), from UTF-8
  (BOM or not) or UTF-16 with a BOM, up to 32 MB. `exportJson` (.nrlang) and `exportCsv` (UTF-8 with a BOM, CRLF).
  `merge` adds new words and fills gaps in existing ones (matched ignoring ASCII case). `spellData`: whole words,
  hyphenated and multi-word entries also split into parts, and affixes (`-in` an ending, `ve-` a beginning).
- Worldbuilding › Languages (studio_languages.cpp): a sidebar item under Glossary; the page has Import / New language,
  a tab per language, Add a word / Export / Name and notes / Remove, and the words like a dictionary (only rows on screen
  are drawn). Focus::Language (contextSeries "w:<word>" for a word) edits a language (FName, FNotes) or a word (FName,
  FDescription meaning, FGenre part, FAlt pronunciation, FNotes) in the right panel, saved through the usual
  commitFields. Saving sorts words alphabetically and calls sendView so Writing's checker updates at once. Parsed
  languages are cached against the stored JSON (asked for every frame).
- The editor: sendView adds `style.languages` ([{name, words: [{word, meaning} | part], prefixes, suffixes}]).
  spell.js `setConlangs`: a word of a language is known as it is or with one known beginning and up to two endings;
  `conlangNear` finds the nearest language word within 1-3 edits (by length) for a misspelling, and the hint then
  reads "... isn't in the British English dictionary or in Telvani. Did you mean the Telvani word "veyth'ar" (light)?";
  language words near a misspelling join the suggestions.
- Tested: core (1022 checks: every format, round trips, merge, spell data); the editor in Chromium (veyth'ar,
  sel-amar, veveyth'ar and veyth'arin accepted; veythar marked with veyth'ar suggested first; English misspellings as
  before); Studio in Wine (CSV import of 6 words with accents and affixes, editing a word's pronunciation, adding a
  word, a plain list merged into the language, CSV and .nrlang export, everything kept after a restart). Writing's
  spell marks themselves need WebView2, so in the app on Windows only.
