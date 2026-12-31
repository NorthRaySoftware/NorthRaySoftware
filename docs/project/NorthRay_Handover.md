# NorthRay Development Handover

**Written:** 26 November 2026. Last updated 31 December 2026 at suite **0.286.0** (Writing Studio 0.190.0, Browser 0.9.6, Files 0.9.5, Capture 0.28.2, Glyph 0.4.0, Conlang 0.1.4, Drawing 0.1.1).

**Purpose:** everything needed to resume NorthRay development in a fresh conversation, with no access to earlier chats.

---

## 1. NorthRay in one paragraph

NorthRay Software is a suite of native Windows creative apps:
- **Launcher**
- **Writing Studio**
- **Browser**
- **Files**
- **Capture**

They are written in C++20 on Win32 and Direct2D, with a shared toolkit (cjui) and a shared look (night sky and aurora). There are no accounts, no telemetry and no subscriptions. Releases are built by cross-compiling with MinGW, packaged as per-user NSIS installers, and published to GitHub Pages, where the Launcher reads a checksummed catalogue. The project director is CJ Philip; the development partner (Claude) is called Claw.

## 2. Applications and status

| App | Version | Status | Health |
|---|---|---|---|
| NorthRay Launcher | 0.212.0 | Preview, released | Stable. Tray and notifications not checked on real Windows |
| NorthRay Writing Studio | 0.190.0 | Preview, released | Very active. Core tests 4,180 pass and editor tests 54 pass. Editor features need checking on Windows |
| NorthRay Browser | 0.9.6 | Preview, released | Stable. Engine-dependent features need checking on Windows. 315 tests pass |
| NorthRay Files | 0.9.5 | Preview, released | Stable. 373 tests pass |
| NorthRay Capture | 0.31.0 | In development | Feature-rich. **Recording and streaming are unverified on real hardware or platforms.** 0.24 speeds up the Writing card and has 40 scene layouts; 0.25.1 scrolls its cast row on the graphics card (the director said 0.24 was still slow); 0.25 adds free music for streams (30 tracks, CC0 and CC BY 4.0, downloaded inside Capture). capturecore tests pass |
| NorthRay Glyph | 0.4.0 | **In development**, released 30 Nov 2026 | A symbol designer whose sets are fonts the other apps pick up by themselves; 0.2 adds SVG import, tracing, symmetry, combining, lines, templates, previews and the print check; 0.3 works with Writing Studio (where used, books keeping their copy, Edit and Done, world sets); 0.4 picks with a dragged box and scales by handles. Core tests 161 pass. Runs in Wine; Windows: the window shows (0.3.1), the rest unconfirmed |
| NorthRay Conlang | 0.1.4 | **In development**, released 29 Nov 2026 | Constructed languages kept in the Writing Studio library: sounds on an IPA chart, syllables, spelling systems, pronunciation guides, a generator, inflection tables, sound changes; recordings are the writer's own for now. Logic tested in studiocore (`testConlang01`). **Not yet run on Windows** |
| NorthRay Drawing | 0.1.1 | **In development**, released 29 Nov 2026 | Painting and map-making by hand: layers, blend modes, masks, pressure brushes, selections, shapes, unlimited undo, timelapse; map brushes, curved labels, roses, scale bars and the bible's map pins; saves into Writing Studio. Core `drawcore_tests` 195 pass. **Not yet run on Windows** |
| SkillSwap | none | **Abandoned** (26 Nov 2026) | Dormant rules and metadata only; delete when agreed |
| Community launcher and radio app | none | Removed in 0.131 | History only |

## 3. Important file locations

| What | Where |
|---|---|
| Project instructions (for Claw) | `docs/project/CLAUDE_PROJECT_INSTRUCTIONS.md` |
| Suite manual | `docs/project/NorthRay_Suite_Manual.md` |
| App manuals | `launcher/MANUAL.md`, `apps/studio/MANUAL.md`, `apps/browser/MANUAL.md`, `apps/files/MANUAL.md`, `apps/capture/MANUAL.md`, `apps/glyph/MANUAL.md`, `apps/conlang/MANUAL.md` |
| Architecture (suite, Launcher) | `docs/ARCHITECTURE.md` |
| Architecture (per app) | `docs/studio/ARCHITECTURE.md`, `apps/browser/docs/ARCHITECTURE.md`, `apps/files/docs/ARCHITECTURE.md`, `apps/capture/docs/ARCHITECTURE.md` |
| Writing Studio library format | `docs/studio/FORMAT.md` (needs a refresh; see the issues list) |
| Roadmaps | `docs/ROADMAP-2026-11.md`, `docs/studio/BIBLE-ROADMAP.md`, `docs/project/Roadmap_and_Outstanding_Work.md` |
| Decisions | `docs/project/Decision_Log.md`, plus the director's request documents (archive `07_Decision_Logs/`) |
| Issues and gaps | `docs/project/ISSUES_AND_MISSING_INFO.md` |
| Design | `docs/project/NorthRay_Design_Guidelines.md` (current); `docs/DESIGN.md` (outdated) |
| Shared code | `docs/project/Shared_Infrastructure.md` |
| Setup | `docs/project/Environment_and_Setup.md` |
| Versions and release notes | `VERSION` (suite); `apps/*/VERSION` (Browser, Files, Capture); `shared/metadata/releases/*.json` (Writing Studio's version is the top entry of `writing-studio.json`) |
| Writing Studio user manual | Claude Doc "NorthRay Writing Studio Manual" (artifact `5c5e6e8b-fabc-4a0c-aca9-4b42c7ca40dd`); latest PDF in the archive's `02_Application_Manuals/` |
| Live website | https://northraysoftware.github.io/NorthRaySoftware/ |
| Repository | `github.com/NorthRaySoftware/NorthRaySoftware`, branch `source` (development) and `main` (site) |

## 4. Current development priorities

1. **Real-hardware verification of Capture**: recording, streaming, multistreaming, per-program audio, cameras. The director tests builds on Windows; plan a test session with a checklist.
2. **Windows verification of Writing Studio's editor features** added since 0.34: the 0.92 chapter openings, the right-click additions, pasted pictures.
3. **Housekeeping:**
   - Rewrite `docs/DESIGN.md`.
   - Refresh `docs/studio/FORMAT.md`.
   - Update `writing-studio.json` (description, features, version).
   - Delete the stray `ed1.png`.
4. **The Writing Studio user manual:** replace the personal-world examples with generic ones (NorthRay independence).
5. **UI Automation**, which affects every app. Code signing when the director decides on a route (undecided).
6. **Feature work**, in each app's agreed priorities (`Roadmap_and_Outstanding_Work.md`).

## 5. Outstanding tasks

Writing Studio 0.94.0 (phase 1 of the director's combined request of 26 Nov) and 0.95.0 (the bible and plan as Markdown) are released. Interface zoom (phase 2a, suite 0.172.0) is published, but **hasn't run on Windows yet** (Wine wouldn't start in the build environment); the director tests it from the Launcher or `H:\NorthRay_Project\Test_Builds\0.172.0`. Standing instruction (26 Nov): every release is published (steps 6 and 7), not only pushed. Phase 2b, the writing page's own zoom and Auto width, is 0.97.0; since 0.98.0 (suite 0.174.0) interface size changes only what's between the bars, at the director's word. Phase 2c (responsive layouts) started with Writing Studio 0.99.0 (suite 0.175.0): on a narrow window or a large interface size the outline is a drawer behind an Outline button and details cards sit under the page; the Library's shelves widen on a wide screen. Suite 0.176.0 finishes 2c: Capture 0.22.0 puts its panels in rows on a narrow dock (the rule is `Layout::arrange`, unit-tested), the Launcher's banner and app page stack when narrow, Browser 0.9.5's Bookmarks actions go under the title; Files already gave way. None of 2c has run on Windows. Phase 3 is Writing Studio 0.100.0 (suite 0.177.0): a one-row toolbar per workspace built from its tools list (`studio/toolbar.hpp`, tested), pinned / hidden / moved / regrouped by right-click, hideable per workspace, Show tools as Menus in Settings, and Ctrl+K finding the page's tools. Not run on Windows. Phase 4a (the bible's character icons: colour, picture or typed symbols, badges, Small/Medium/Large) is 0.101.0 (suite 0.178.0), also not run on Windows. Phase 4b (the same icons over the text in Writing, on name cards and the corkboard) is 0.102.0 (suite 0.179.0). Phase 4c (the viewpoint icon in the printed book and the ebook, the key of viewpoints, the missing-symbol and soft-picture checks) is 0.103.0 (suite 0.180.0); the director asked for DOCX icons with that export. The **DOCX export** is 0.104.0 (suite 0.181.0): laid out as the typeset book, with the viewpoint icons; read back by the Studio's Word import and opened in LibreOffice, not yet in Word. Phase 5a, chapter dates as formatted text (`studio/chapter_dates.hpp`, one line for Writing and every output), is 0.105.0 (suite 0.182.0). Phase 5b (the date's look per part, alignment, place, scene dates at breaks) is 0.106.0 (suite 0.183.0). Phase 5c (typed date lines into chapter dates, with a preview and Undo) is 0.107.0 (suite 0.184.0): the director's combined request of 26 Nov is complete. None of phases 2c–5 has run on Windows yet; the director's checks there come first.

**Suite 0.185.0 (27 Nov, done unattended overnight at the director's request):** Writing Studio 0.108.0 finishes his three outstanding requests:
- **1.7:** bible quotes skip typed scene-break marks, headings typed as paragraphs and title repeats.
- **2.1:** Interface size's "Also scale the top bar, rail, menus and messages", off by default, in cjui for every app. Capture and the Launcher show it in Settings, Browser and Files in their Interface size menus.
- **Scene dates:** right-click a break › Set this scene's date…; the date under the break; typed lines after breaks converted; asked once to print; scenes in the outline; "Scene 2 of …".

Decisions I made without him (he was asleep), for him to confirm or change:
1. **The scene's date lives on the break itself** (`scene_break` attrs `sid`, `day`, `time`/`part`), not on Planning's timeline. It moves, copies and undoes with the text; the timeline doesn't show in-text scenes yet.
2. **"The same date picker as a chapter's"** is the details card, with the same Date and Time of day boxes, headed "Scene 2 of [chapter]". The chapter has no separate picker window.
3. **Ask once rather than turn on silently.** The first time a scene's date differs from its chapter's, a Yes/No box asks whether to print scene dates. Either answer is remembered per book, and Typesetting › Chapter dates keeps the setting.
4. **Writing shows a scene's date under its break even when it equals the chapter's.** Print shows it only when it differs.
5. **The outline shows scenes by default** for chapters with breaks: Scene 1 is the chapter's opening, and each row has a date when it differs. "Hide scenes" turns them off.
6. **Quotes skip "heading-like" lines**: short lines starting Chapter/Prologue/Part…, short all-caps lines without a sentence end, short all-bold lines, and the chapter's title. A one-word shout such as "THEY RAN." is kept because it ends a sentence.
7. **Browser and Files** got the whole-window option in their Interface size menus, as they have no Settings page for it.

Not run on Windows: the right-click item, the scene details card, the outline rows, the ask-once box, and whole-window scaling in every app. The editor side was run in Chromium, and printing was checked in the tests.

**Suite 0.186.0 (28–29 Nov), the director's picks given in the question box:**
- **Writing Studio 0.109.0:**
  - **Viewpoint scene-break marks:** a viewpoint's symbol, or a mark chosen on their page. A scene can set its own viewpoint on its break, else it's the chapter's. Off until Typesetting turns it on.
  - **Named scenes** in Writing (break menu, under the break, the scene's card, outline rows) and Planning (Scenes in the text cards). Names are never printed.
  - Glyph's symbols are everywhere symbols are chosen, shown and printed.
- **NorthRay Glyph 0.1.0 (new, `apps/glyph`, `libs/glyphcore`):** draws symbols and saves each set as a font into `%LOCALAPPDATA%\NorthRay\Symbols`. That folder is the sync, which the director asked to happen automatically: Writing Studio checks its stamp every two seconds, and Capture 0.23.0 adds the fonts to its text fonts.
- **cjui:** `Gfx::path` and `Gfx::setExtraFonts` (a process-wide DirectWrite fallback).

Decisions I made within his picks:
1. Scene 1's name is kept with the book (setting `scenes:<book>`), since it has no break.
2. New symbols take private-use characters from U+E000.
3. Glyph's library is the shared folder itself, so the copies never drift.
4. One copy of Glyph runs at a time.
5. Capture shows a symbol only in a text set in its set's font, as DirectWrite won't fall back to private fonts there. Copy in Glyph is how symbols get pasted.

None of 0.186 has run on Windows. Wine crashes on start in this environment.

**Suite 0.191.0 (29 Nov): Glyph 0.3.1.** The director found Glyph ran as a background process with no window: `GlyphWindow::create` never called `ShowWindow` (cjui's `createWindow` leaves that to the app). Fixed, and a second launch shows an unseen earlier copy. First real Windows report on Glyph; nothing else of it is confirmed yet.

**Suite 0.194.0 (29 Nov evening): NorthRay Drawing 0.1.0 (new, `apps/drawing`, `libs/drawcore`) and Writing Studio 0.115.0.**
- Drawing 0.1 is the core plus map mode, as the director chose; see `apps/drawing/docs/ARCHITECTURE.md`.
- Writing Studio gained Edit in NorthRay Drawing (pictures and maps) and `Library::changedElsewhere` (it reloads when another app writes the library).
- cjui gained `Gfx::updatePixels` and `drawPixelsPart`.
- The director said at 19:42 that the session can reach any site, so the IPA recordings for Conlang can be fetched next. Wikimedia answered 429 (rate-limited) at first.
- **Nothing of Drawing has run on Windows.** Touch should work on his touch screen; there's no pen to test pressure.

**Suite 0.193.0 (29 Nov evening): Conlang 0.1.1, the director's feedback on 0.1.** He sent four documents: "outstanding requests" (Writing Studio: none outstanding), "Glyph feature suggestions" (a status check; nothing new asked), "Conlang feature suggestions" (a status check) and "Conlang feedback on 0.1" (eight points). He chose all eight now, before Drawing. Built:
- word lists brought in (sounds suggested from letters, pronunciations read from spellings);
- changes checked before words break;
- making words again keeps hand edits (`Word::made`, `planDerive`);
- antepenult and weight stress;
- infixes, vowel change, doubling and vowel harmony;
- generator weights, banned runs and "not one sound away";
- guide styles;
- stressed/unstressed rules, metathesis and Try;
- docs.

See `apps/conlang/docs/ARCHITECTURE.md` (0.1.1). Tested in `testConlang011`; not run on Windows. Drawing 0.1 followed as suite 0.194.0.

**Suite 0.192.0 (29 Nov): NorthRay Conlang 0.1.0 (new, `apps/conlang`) and Writing Studio 0.114.0.** Conlang 0.1 is the starred points of the director's 20 (below). Its logic is `studio/phono` plus extended `studio/conlang` in studiocore, so Writing Studio keeps every new field. Conlang edits the same library setting (`conlangs:world:<id>` or `conlangs:book:<id>`), reading it fresh before each change. Writing Studio's 2-second tick refreshes the spell checker when that text changes, and a language's panel has Open in NorthRay Conlang (`--library … --open <key> <id>`). No recordings are bundled: Wikimedia is still blocked here, so a sound plays only the writer's own recording (microphone or file, kept as a library blob). See `apps/conlang/docs/ARCHITECTURE.md`. **Nothing run on Windows.**

**The plan for NorthRay Conlang** (the director's 20 points, 29 Nov). He chose: stars first (0.1: sounds, syllable rules, spellings, pronunciation guides, word generator, inflection tables, sound changes, sync with Writing Studio); languages stay in the Writing Studio library and Conlang opens the same library; audio from openly licensed recordings (CC BY-SA allowed for audio only, credited), replaceable by the writer's own. Fetching recordings needs `upload.wikimedia.org` and `commons.wikimedia.org` allowed for the session.

**Suite 0.190.0 (29 Nov): Glyph 0.3.0 and Writing Studio 0.113.0, working together** (the director's points 10–14). He chose: ask once when a symbol books use changes, published books ticked to keep the old version; short codes both as a list and as a whole `:name:`; a set's world chosen in Glyph.
- **Books' own copies:** each book keeps a copy of every Glyph set it uses, in the library's file store. A copy follows Glyph unless it's kept; a missing set is said once and the book still prints. Typesetting › Symbols from NorthRay Glyph switches keeping.
- **Glyph and Studio talk through files in the shared folder:** `usage.json` (Studio writes, Glyph reads) and `requests\` (Glyph writes, Studio acts on and deletes).
- **In Glyph:** Where it's used under each symbol; the first change to a used symbol waits for the answer, saving only the drawing until then; a set's World.
- **From Studio:** Edit in NorthRay Glyph from the chooser (Glyph opens on the symbol; Done comes back); Insert a symbol from NorthRay Glyph; `:short-codes:` with a list.
- **A set is kept or followed as a whole**, because it's one font.
- **Tested:** glyphcore 139, studiocore 2,866 (including a published book's EPUB keeping the old symbol), editor 39, short codes in Chromium. **Nothing run on Windows.**

**Suite 0.189.0 (29 Nov): NorthRay Glyph 0.2.0 and Writing Studio 0.112.0.** The director's "Making symbols" list (16 points); he chose three releases (0.2 = points 1–9 and 16; 0.3 = 10–14; made-up alphabets after), scans traced and kept as guides, books keeping their own copy (0.3), and colour later.
- **Glyph 0.2:** SVG import; tracing a scan (kept as a guide); mirror and radial symmetry; Join, Cut out and Overlap (Clipper2 2.0.1, Boost licence, vendored); a Line tool and Outline lines; templates; real-size previews; the print check (0.25 pt rule of thumb, a setting); descriptions, tags and search; PNG and whole-set export. New symbols get a character no other set uses: before this every set started at U+E000, so two sets' symbols clashed, and a clash is now pointed out.
- **Writing Studio 0.112:** the EPUB never carried Glyph's fonts (symbols showed as boxes). It now embeds the ones used, and names each symbol for screen readers by its Glyph description.
- **Tested:** glyphcore 124 checks, studiocore 2,835, ctest 6/6. **Nothing run on Windows** (Wine crashes on start, Glyph included). See `apps/glyph/docs/ARCHITECTURE.md`.

**Suite 0.188.0 (29 Nov): Writing Studio 0.111.0, viewpoint marks in Writing.** The director reported breaks in Writing kept `* * *` with Each viewpoint's own mark on. Cause: a viewpoint with a drawn (`icon:`) symbol or none had no mark and Writing showed the placeholder rather than the book's own mark, without saying why; and the editor heard of design changes only when the Writing bar redrew. Now Writing shows the viewpoint's mark or the book's, with a tooltip saying whose eyes and why; it follows the design at once; and Aa › Show viewpoint marks on scene breaks shows them for writing alone (following Typesetting by default). The Aa panel scrolls on short windows. Tested in core and the Chromium harness; **not run on Windows**.

**Suite 0.187.0 (29 Nov): Writing Studio 0.110.0, the director's outstanding requests.** He confirmed scene dates work on Windows (a typed date line after a break was converted and printed).
- **Pasted text keeps straight quotes (fixed).** A paste of words only (no paragraph around them) skipped the tidying. Also new: Paste as plain text (Ctrl+Shift+V and the right-click menu), and Review › Quotes with Fix all.
- **Bible import without the header line (fixed).** The two real causes:
  1. The export's "Realm or planes" and "Magic or power" headings weren't known kind names, so they became entries.
  2. "Replace all their text" removed links other entries make to the entry.

  Now header-less exports are recognised (the import asks), kind headings are left out, incoming links are kept, the preview lists links lost on other entries, and Undo restores every link.
- **Plan scenes in the text.** Scenes made by scene breaks are matched by Position:, name or order, and take the plan's name, viewpoint and date. They're exported with Position:. The import's question lists them, scenes with no room (not added), and written chapters getting new scene pages.
- **Docs:** the developer manual's header now gives 0.110.0, "last checked" on 29 Nov. The guide says a bible file needs the header line to be read as an export.

The paste fix was run in Chromium. The rest is tested in the core; not yet run on Windows. The per-app "Planned" lists are in each manual and in `Roadmap_and_Outstanding_Work.md`.

## 6. Important technical decisions (summary; full list in `Decision_Log.md`)

**Platform and code**
- Native Win32, Direct2D and DirectWrite through cjui for every app. Writing Studio's editor, the Browser's pages, and the ebook and review-copy views use WebView2.
- Portable cores (`libs/cjcore`, `libs/studiocore`, `apps/*/core`) hold the logic and are unit-tested on Linux.
- Permissive licences only.
- **Examples come from the demo world, never a user's library.** The user manual, the developer manuals, the apps' own hints, templates and placeholders use the invented Lantern Coast world of `studio_seed_demo` (Isla Merrow, Tomas Reed, Harrow Point, Saltmarket, the Coast Reckoning calendar) or generic examples. Nothing from the director's own books or anyone else's (director, 30 Nov 2026).

**Data and secrets**
- Integration between apps is one-way files plus command-line hand-offs. No app links to another.
- Secrets only in Windows Credential Manager. No accounts, no telemetry.

**Releases and interface**
- Every release bumps the suite `VERSION`. Push to `source`; only `publish-site.sh` updates `main`.
- No menu bars, scroll bars or status bars.

**Writing Studio**
- No AI. Rule-based checks only.

**Capture**
- Pasted stream keys, not sign-in.
- No game hooking.
- No virtual camera.

## 7. Known problems

See `ISSUES_AND_MISSING_INFO.md`. The main ones:
- Verification gaps (Capture hardware; Writing Studio editor; Browser engine).
- Outdated `DESIGN.md` and `FORMAT.md`.
- Stale Writing Studio metadata.
- Unsigned installers (route undecided).
- No UI Automation.
- No legal pages yet. The legal owner and operator is CJ Philip.

## 8. Dependencies and setup

See `Environment_and_Setup.md`.
- **Toolchains:** MinGW-w64 GCC 13 with CMake and NSIS for Windows builds; GCC or Clang for native tests; Node ≥ 22 for the editor and website; Wine and Xvfb plus Playwright Chromium for UI checks without Windows.
- **Bundled:** all third-party C and C++ code is vendored.
- **Run time:** the WebView2 Runtime (included with Windows 11).

## 9. Recommended next steps

0e. **Writing Studio 0.186.0, suite 0.275.0 (24 Dec): Milestone 10 begun.** Screen readers: UI Automation in cjui (the director's choice: shared code, every app), with the Studio's main pages named; checked with a UI Automation client in Wine, not yet heard through Narrator or NVDA. Performance timed on a large library and crash recovery tested (see the architecture notes). Still to do for Milestone 10: names for the corkboard, bible cards, maps and family tree; menus and message boxes; a run with Narrator and NVDA on Windows. The 0.185 arcs drag and place-in-series menu were clicked through in Wine and work. The status page's Maps "tilt and fading" item is dropped (it was for the removed globe).
0f. **Writing Studio 0.187.0, suite 0.276.0 (24 Dec): Milestone 10, screen readers continued.** Names for Planning (cards, timeline, threads, parts, structures, beats), the bible (cards, lists, links, mentions), family trees (people, unnamed generations), map pins, the Maps page's layers and buttons, image boards and relationships; menus and message boxes speak through `cjui::speak` (UI Automation notifications from the window's host element). The Wine UI Automation client that worked for 0.186 now stalls in `ElementFromHandle`, with 0.186's own build too, so names were checked with a new diagnostic: `NORTHRAY_ACCESSIBILITY_DUMP=<file>` writes what a screen reader is given each frame (`tools/wine-survey.py` step `names:<tag>`). 12 pages checked, every exposed control named. Not checked in Wine: the Maps page (the demo has no world map) and unnamed-generation cards. Still to do: Narrator and NVDA on Windows. Published 24 Dec with the director's OK.
0g. **Writing Studio 0.188.0, suite 0.277.0 (24 Dec): time spent not ageing** (the director's request of 24 Dec). "Not ageing: A to B | why" lines on a character's page (several, "birth" start, open end, years alone); `cal::livedBirth` moves the birth on by the gaps so every worked-out age is the age lived, with "(born N years ago)"; a reader's guide hides gaps that start after its book (`bible::View::detailValue`). Proposed for later, not built: a rate instead of a full stop (half speed, or a realm's "Time there").
0h. **Writing Studio 0.189.0, suite 0.285.0 (31 Dec): books as one PDF, card choosers, book by book** (the director's requests of 25 Dec). Several books into one PDF, each in its own design, with a bookmark per book (All books and series pages); every chooser is a pop-up window of cards (covers, portraits, marks; several can be ticked); character pages have a section per book (age, note, that book's versions) and name cards in Writing say how they are in the book being written. Still open from the director: ageing at a rate, timeline scenes from breaks, silent key sounds, iPad sketches, numbering past Z, the 30 Nov list.
0i. **Writing Studio 0.190.0, suite 0.286.0 (31 Dec): author profiles** (the director's request of 31 Dec). Library-wide profiles (name, own name, photo, bio, website) each set to the worlds that author writes; a book chooses one (its world's authors first) and its names follow; profiles made from existing names; an About the author page in the typeset book, ebook and Word file. Not yet: About the author on the bible website.
0j. **Capture 0.31.0, suite 0.280.0 (24 Dec): web pages as sources and Send to Capture** (0.31 of the agreed plan). ARCHITECTURE §84. A page renders off screen in WebView2 (composition controller into a visual of Capture's own) and Windows Graphics Capture takes its pictures, keeping see-through parts; its sound plays on the speakers, is muted, or gets its own mixer channel (process loopback, Windows 11). `--add-web <url> [--name] [--size]` adds a page after asking; NorthRay Browser's button isn't built (Browser's thread). OBS pages now import working. Unit-tested and the menus and Send to Capture checked in Wine; **no page has been drawn yet**, since Wine has neither WebView2 nor WGC: ask the director to try an alert page with a see-through background on a real PC. Not yet: clicking into a page (sign-ins). Next: 0.32, vertical canvas. Suites 0.278.0 and 0.279.0 were waiting for the director's OK to publish when this was built.
0k. **Capture 0.32.0, suite 0.281.0 (25 Dec): the vertical canvas** (0.32 of the agreed plan). ARCHITECTURE §85. A second, portrait canvas (1080×1920 or 720×1280) from the same scenes; each item follows the main layout (fitted and centred) until moved on the vertical canvas; Main | Vertical under the preview; each destination chooses its canvas; recordings can record it as its own file. Also fixed: a new canvas size wasn't saved until the next scene change. Unit-tested and checked in Wine; a vertical stream or recording hasn't run (no H.264 encoder in Wine). Next: 0.33, camera background blur/removal and auto-framing. Suites 0.279.0 and 0.280.0 were waiting for the director's OK to publish when this was built.
0n. **Capture 0.35.0, suite 0.284.0 (25 Dec): WebM export of designs** (the last of the agreed plan). ARCHITECTURE §88. Designer › Save animation… › WebM video: full size, 30 fps, see-through parts as a VP9 alpha stream, made on a worker thread. libvpx v1.17.0 (BSD) built by `tools/capture/build-libvpx.sh` and kept as static libraries in `libs/third_party/libvpx`. Checked with ffmpeg and Chromium; not yet in a Windows video editor or OBS. All of the director's remaining Capture requests from the 24 Dec plan are now built; Do not disturb stays a reminder (Windows limits Focus).

0m. **Capture 0.34.0, suite 0.283.0 (25 Dec): NorthRay's Stream Deck plug-in** (0.34 of the agreed plan; WebM export split off to 0.35). ARCHITECTURE §87. A local control pipe in Capture (off by default, this Windows user only) and a no-packages Node plug-in shipped beside Capture as `NorthRay-Capture.streamDeckPlugin`, installed from Settings › Hotkeys. 11 keys with live state. Unit-tested on both sides, run against a fake Stream Deck app, pipe checked in Wine; **not yet tried with a real Stream Deck**. Next: 0.35 WebM export (libvpx; audio needs Opus or Vorbis, not yet approved). Suites 0.279.0 to 0.282.0 were waiting for the director's OK to publish when this was built.

0l. **Capture 0.33.0, suite 0.282.0 (25 Dec): camera background blur or removal, and auto-framing** (0.33 of the agreed plan). ARCHITECTURE §86. Google's MediaPipe Selfie Segmenter (Apache 2.0) converted to Capture's own file and run by Capture itself on the processor (not Windows ML, which MinGW and Wine lack; tell the director), checked against TensorFlow Lite. Right-click a camera › Background (keep, blur, see-through) and Auto-framing. Also a shared cjui fix: "Background" no longer gets a back-arrow icon. Unit-tested and checked in Wine with a drawn figure (`NORTHRAY_TEST_CAMERA=1`); **not yet tried with a real camera**. Next: 0.34, Stream Deck plug-in and WebM export (libvpx). Suites 0.279.0 to 0.281.0 were waiting for the director's OK to publish when this was built.
0i. **Capture 0.30.0, suite 0.279.0 (24 Dec): replay buffer and drawing on the stream** (0.30 of the agreed plan). ARCHITECTURE §83. Unit-tested and the drawing checked in Wine; a real replay needs a PC with an H.264 encoder (Wine has none). Next: 0.31, web page sources and Browser's Send to Capture. Suite 0.278.0 (Capture 0.29) was waiting for the director's OK to publish when this was built.
0h. **Capture 0.29.0, suite 0.278.0 (24 Dec): the first of Capture's remaining requests** (plan agreed with the director on 24 Dec, in this order: 0.29 backup, OBS import, colour correction; 0.30 replay buffer, draw on the stream; 0.31 web page sources and Browser's Send to Capture; 0.32 vertical canvas; 0.33 background blur/removal and auto-framing (bundling an Apache 2.0 person-segmentation model, approved); 0.34 Stream Deck plug-in and WebM export (bundling libvpx, approved). Performance against OBS (Milestone 12) is dropped: the director finds it fine. Do not disturb stays a reminder: Windows lets only approved apps turn Focus on.) Built: back up everything to one .zip and restore after a restart (`ncap::backup`), import an OBS scene collection (`ncap::obs`), colour correction per source on the GPU (`ncap::grade`), screen-reader names for Capture's own controls. ARCHITECTURE §82. Tested by capturecore and in Wine (import, editor, backup, restore); ask the director to try a real OBS collection, a real camera's colour, and Narrator on Windows. Under Wine, an imported camera that isn't present crashes inside Wine's Media Foundation stub (0x80000100), not in Capture.
0d. **Writing Studio 0.185.0, suite 0.274.0 (24 Dec):** the director's handover of 23 Dec. The user manual (Claude Doc) is caught up on 0.161 to 0.184, with a review list of what changed. Built: page targets for the book and chapters from the real typeset pages, beside word targets; an estimated spine width on Typesetting (paper, binding, mm and inches); optional major arcs in a series; and supplementary works in five kinds (x.1 immediately before, x.2 during, x.3 immediately after, x.4 alternate perspective, x.5 between), numbered by the main book (the director's choice: Book 3's are 3.1 A, 3.5 A). Past Z in one category a work is left unnumbered; a scheme for that is still to be discussed with the director. Tested: core tests, ctest, editor tests, and Wine runs of the page rings, chapter page, spine card and the series page with arcs. **Needs a Windows PC:** all of it; dragging books between arcs and the role menu were not clicked through in Wine. Still open from the handover: other Writing Studio requests on the status page, then Capture in its own thread.
0c. **Writing Studio 0.184.0, suite 0.273.0 (17 Dec):** the last of the 8 Dec read-aloud answers are built: a voice per character (dialogue tags, the one character named nearby, turn-taking; Who says this line on right-click; Voice when read aloud on the character's page), the moving sentence highlight, skipped Conlang words underlined and listed (Left out), and On the map from place pages. With them, the director's 17 Dec asks: more partner kinds and ex-relationships, and family trees as "tree plus free arranging" (his choice): drag cards (remembered, Tidy), unnamed generations and unnamed people. Tested: core tests, editor tests, a Chromium check of the highlight, underlines and speaker attribute, and a Wine run of the family tree, dragging, unnamed cards and On the map. **Needs a Windows PC:** the character voices actually speaking (SAPI), the highlight keeping pace with the voice in WebView2, and the right-click Who says this line menu. The user manual (Claude Doc) now has Reading aloud and the family and map parts; much of 0.161 to 0.183 (the Maps page, text folders, typing shortcuts) is still missing from it.

1. **Menus into the page, less text, last place, imports, emulator checks (request and answers of 30 Nov, `claude/studio-panel-visual-import-answers-2026-11-30.md`), five releases:** (1) reopen exactly where you left off + the Wine survey of every page (`tools/wine-survey.py`): **0.129.0, suite 0.217.0, released**; (2) the side panel on bible pages: **0.130.0, suite 0.218.0, released**; (3) the panel everywhere else: **0.131.0, suite 0.219.0, released**, with the recorded typing sounds (`claude/studio-sounds-import-answers-2026-11-30.md`); (4) less text; (5) every export gets an import, now merged with the director's later request: one import that adds or replaces, with a preview, one Undo, export dates and rename detection (bible pages, plans, calendars and languages first). Bible pages: **0.132.0, suite 0.220.0, released** (`paste::reviewPages`, `cjui::reviewBox`); languages and calendars: **0.133.0, suite 0.221.0, released** (`conlang::replaceParts`, `cal::parts`/`applyParts`); plans: **0.134.0, suite 0.222.0, released** (`plan::PlanMerge`, `plan::reviewPlan`). (4) less text: **0.135.0, suite 0.223.0, released** (`helpText`, tab icons, drawn empty pages, `chipFlow`). Then the director's request of 30 Nov 19:03 (`claude/studio-book-sections-signs-pptx-answers-2026-11-30.md`), in his order: book-specific sections (**0.136.0, suite 0.224.0, released**: `Entry::versions`, `studio/asof.hpp`, Show as of), the bible as PowerPoint (**0.137.0, suite 0.225.0, released**: `publish::biblePptx`). Then the request of 19:49 (`claude/studio-inner-text-colour-animations-answers-2026-11-30.md`): the World button and colour wheel (**0.138.0, suite 0.226.0, released**: `cjui::colourBox`), inner-text styles (everything at once: **0.139.0, suite 0.227.0, released**: `studio/innertext.hpp`, Review › Inner text; paste conversion still to do), then the card fix for custom Glyph symbols (**0.140.0, suite 0.228.0, released**: the editor's CSP blocked Glyph's fonts; **0.141.0, suite 0.230.0**: the name card's badge was a dot) and Glyph 0.4's click-and-drag selection and scaling (request of 20:10; **Glyph 0.4.0, suite 0.229.0, released**), book versions in the shared bible (request of 21:01; **0.142.0, suite 0.231.0, released**; the PowerPoint deck too: **0.143.0, suite 0.232.0**), animations and speed (**0.144.0, suite 0.233.0, released**: refresh-paced frames in cjui, page fades, sliding panels, fading menus, soft press), then book versions in imports matched by title (request of 21:31) and PowerPoint on the Share page (**0.145.0, suite 0.234.0, released**); then the director's outstanding list of 21:44 (calendar eras counting from 0, developer manual housekeeping, two user-manual fixes, colour palettes on bible pages, signs in Conlang, sixteen new features across the suite, inner-text convert on paste), chosen order: small first (user-manual fixes and developer-manual housekeeping: done 30 Nov; convert on paste: **0.146.0, suite 0.235.0, released**), then book numbering by series (request of 21:58; **0.147.0, suite 0.236.0, released**), year-0 eras per era (**0.148.0, suite 0.237.0, released**), colour palettes (Writing Studio side: **0.149.0, suite 0.238.0, released**), two-way relationship wording (request of 23:11: **0.150.0, suite 0.239.0, released**), palettes shared with Drawing (**Writing Studio 0.151.0, Drawing 0.1.1, suite 0.240.0, released**; Drawing's window hasn't run anywhere yet), then the name clash finder (**0.152.0, suite 0.241.0, released**; then Planning in calendar dates by default, **0.153.0, suite 0.242.0, released**; script versions, screenplay and start-the-plan-again, **0.154.0, suite 0.243.0, released** then TV script, stage play and audio drama, **0.155.0, suite 0.244.0, released**, then in-app guidance for prose to script, **0.156.0, suite 0.245.0, released**, then a whole world as a ZIP (export and import), **0.157.0, suite 0.246.0, released** (`claude/studio-script-versions-answers-2026-12-03.md`), then a general bug-fix run, **0.158.0, suite 0.247.0, released** (the library JSON export now names the book a script belongs to), then word recordings (**0.159.0 with Conlang 0.1.2, suite 0.248.0, released**), then read aloud and word-recording polish (**0.160.0 with Conlang 0.1.3, suite 0.249.0, released**), then the microphone fix (**0.161.0 with Conlang 0.1.4, suite 0.250.0, released**), then read aloud speaking the text (**0.162.0, suite 0.251.0, released**), then apostrophes in read aloud (**0.163.0, suite 0.252.0, released**), then several language files at once (**0.164.0, suite 0.253.0, released**), then choosing your own bible quotes, release 1 of 2 (**0.165.0, suite 0.254.0**: choosing, the Quotes part, modes, limit) and release 2 (**0.177.0, suite 0.266.0**: Markdown and the plan scene card), then world maps part 1 of 4 (**0.166.0, suite 0.255.0**: pictures side by side, views; part 2 **0.167.0, suite 0.256.0**: layers, maps in maps, a map per realm; part 3 **0.168.0, suite 0.257.0**: the globe, jigsaw placement, attached layers; part 4 **0.169.0, suite 0.258.0**: rebuilt Maps page with PowerPoint-style selecting, labels, sharp pictures, maps in Markdown/ZIP/website/PDF; then the Measure tool, globe rotate and Edit in Drawing for map pictures (**0.178.0, suite 0.267.0**, not run on Windows); then the flowing bookshelf (**0.179.0, suite 0.268.0**; the director's 8 Dec list is in order: shelf, remove the globe, Ctrl+Backspace/Delete and key sounds, symbol auto-replace, whole-book font, conlang read aloud and voices; answers saved in project memory); then the globe removed (**0.180.0, suite 0.269.0**); then word delete in every text box, keyboard sounds with a per-world switch, typing symbols, a whole-book font, and Conlang words read from their sounds with a voice list (**0.181.0, suite 0.270.0**, not run on Windows); then key sounds and word delete in popup boxes (**0.182.0, suite 0.271.0**; then a world kept as a folder of text files, two-way, on the world's page (**0.183.0, suite 0.272.0**, not run on Windows); the director reported silent key sounds in text boxes, not reproduced; to do, answered 8 Dec: per-character voices by dialogue tags with a manual override, set on the character's bible page; skipped Conlang words underlined in the text and listed; a moving sentence highlight while reading); still to do: an On the map jump from place pages), then the dropdowns-to-visible-controls pass merged with the book bookmarks (request and 20 answers of 7 Dec, `claude/studio-dropdowns-bookmarks-answers-2026-12-07.md`): **0.170.0, suite 0.259.0**: type bookmarks, size rules, type key and filter, `AppWindow::chips`, segmented in the ribbon colour; **0.171.0, suite 0.260.0**: the searchable picker (fonts, link-a-character; there is no language or calendar list to convert), then Share, Publish and Review settings (**0.172.0, suite 0.261.0**: `choiceList`, `panelChips`), then the Maps page as a full-page globe viewer with floating controls, full screen, an eased camera and one-row shrinking page tabs (**0.173.0, suite 0.262.0**, not run on Windows; tilt, fading controls and a rotate control not done), then more pickers for bible, Planning, cover and Maps choices (**0.174.0, suite 0.263.0**); remembered panels (**0.175.0, suite 0.264.0**); month pickers (**0.176.0, suite 0.265.0**), which finishes the dropdown pass (the group-members list and short menus stay); still to do in this pass, in order: Share/Publish/Review settings, world and bible pages, Planning, Maps menus, remembered collapsible panels; the director's full request file for the sixteen features is needed for the rest), signs, the sixteen features; then then signs in Conlang (2D signer first). Imports for the remaining exports after that.
2. **Dictionary, coloured bible names, typing sounds (request and answers of 30 Nov, `claude/studio-dictionary-names-sounds-answers-2026-11-30.md`), three releases:** (A) the size-70 British-first dictionary: **0.126.0, suite 0.214.0, released**; (B) bible names in colour in Writing: **0.127.0, suite 0.215.0, released**; (C) typing sounds made in code: **0.128.0, suite 0.216.0, released**. Ask the director to listen on Windows (WebView2's audio latency) and to check the coloured names against his own entries' colours.
3. **Writing Studio's 18 Nov features (chosen 29 Nov), in five releases:** (1) deadline, heatmap, revision checklist: **0.116.0, suite 0.203.0, released**; (2) set-ups and pay-offs, compare two characters: **0.117.0, suite 0.204.0, released**; (3) series-wide find and replace, charts: **0.118.0, suite 0.205.0, released**; (4) manuscript format, query letter and synopsis: **0.119.0, suite 0.206.0, released**; (5) Word round trip: **0.120.0, suite 0.207.0, released**. All five done.
4. **Import-friendly features (request of 29 Nov, chosen 30 Nov), in four releases:** (A) set-ups, goals, revision checklist in the plan file: **0.121.0, suite 0.208.0, released**; (B) scene-break marks in the bible, synopsis/query in and out, comments from text/Markdown, and one Undo for the whole plan import: **0.122.0, suite 0.209.0, released**; (C) calendars (text import/export already existed; now a preview of changes) and typesetting designs: **0.123.0, suite 0.210.0, released**; (D) the full conlang format (recordings and parent in .nrlang, a Markdown language file, replace with preview and Undo): **0.124.0, suite 0.211.0, released**. The import-friendly request is complete.
5. **Name ideas** (chosen 30 Nov): **0.125.0, suite 0.212.0, released**. Set-ups the file doesn't mention are kept; set-ups go in the plan file. Not chosen: ambience sounds, split view, scratchpad, USB export. User guide (Claude Doc) updated per release.
6. **Suite 0.202.0 (Capture 0.28.1, 29 Nov):** the free music moved to the repository's `music` branch (read via raw.githubusercontent.com), off the Pages site. New music: `tools/make-music.py`, then `tools/publish-music.sh <clone> --push`; the website publish no longer carries music. ARCHITECTURE §80.
7. **Suite 0.201.0 (Capture 0.28.0, 29 Nov):** chat and camera on the streamer's own screen while live (click-through, excluded from capture), media keys for the music, 181 free tracks. ARCHITECTURE §79. Ask the director to check on Windows: that the overlays don't appear in the stream or a recording of the whole display, Arrange and Done, the camera picture, and the media keys (with and without another player open). Music hosting: done in 0.28.1 (the `music` branch, tools/publish-music.sh).
8. **Suite 0.200.0 (Capture 0.27.0, 29 Nov):** a gallery for new scenes, 80 layouts (each with what's playing, checked for overlaps), music by genre (ticks, a genre as its own source; free music updates its source in place). ARCHITECTURE §78. Ask the director to look at the gallery on Windows (pictures, filters, preview, double-click) and the Genres menu on the free music after choosing it again.
9. **Suite 0.199.0 (Capture 0.26.0, 29 Nov):** free music grows to 93 tracks in nine moods (Kevin MacLeod's classical recordings replace the blocked Wikimedia ones), and the world colour is stronger in themes (richer colour, edges and frames, skies, a Subtle–Strong slider per theme). ARCHITECTURE §77. Ask the director to check on Windows: fetching the new tracks, and a theme with the world colour on at a few slider positions, with a deep and a pale world colour.
10. **Suite 0.198.0 (Capture 0.25.2, 29 Nov):** the director's Start streaming failed: Twitch and YouTube hung up about a second after connecting, on every try (his log, 29 Nov 21:09–21:15). Streaming code unchanged since it worked on 17 Nov, so most likely the keys; he's been asked to paste both again (and to check YouTube's live streaming is enabled). Capture now says so instead of retrying forever (ARCHITECTURE §76). Follow up: did fresh keys fix it? If not, his next log will say at which step the server hung up.
11. **Suite 0.197.0 (Capture 0.25.1, 29 Nov):** the director reported the Writing card still ran at a low frame rate after 0.24. Its cast row is now drawn once as a strip and slid by a pixel shader on every frame (ARCHITECTURE §75). Ask him to check on Windows that the row scrolls smoothly, looks the same as before (edges, shadows, the loop's seam), and that the card's other parts still update (word counts, the sprint timer). If it's still slow, run `capture_design_render_bench.exe` there.
12. **Suite 0.196.0 (Capture 0.25.0, 29 Nov):** free music for streams. 30 tracks (12 CC0 by Holizna, 18 CC BY 4.0 by Kevin MacLeod) are on the website under `music/` with `music.json`; one file was downloaded from the live site and its size and sha256 matched. Ten classical public-domain tracks from Wikimedia Commons are listed in `tools/music/tracks.json` but not published: Commons answered every download with 429. Retry later (or find another verified source), rebuild with `tools/make-music.py` as catalogue version 2, and publish; Capture downloads only what's missing. Ask the director to try on Windows: the Writing card's smoothness (0.24), New scene's 40 layouts, and Sources › Free music for streams… (the download, the library folders, the credits file, playback with auto-duck).
13. Ask the director to try NorthRay Drawing 0.1 on Windows with touch: painting, layers and masks, selections, map brushes and labels, a place's map with pins saved to Writing Studio, Edit in NorthRay Drawing from Writing Studio, and the timelapse GIF. Then bundle Conlang's IPA recordings (the network is open now), then Drawing 0.2 (character sheets, reference boards).
0b. Ask the director to try NorthRay Conlang 0.1 on Windows: opening his Writing Studio library, building a language's sounds, adding and generating words, a table, sound changes from a parent, recording a sound, and Open in NorthRay Conlang from Writing Studio with both apps open. Next: NorthRay Drawing 0.1 (core plus map mode), then Conlang 0.2. Bundle the IPA recordings once Wikimedia is allowed.
0a. Ask the director to try NorthRay Glyph 0.2 on Windows: drawing, the new tools (Line, Join/Cut out/Overlap, symmetry), importing an SVG, tracing a real scan, the previews and print check, and the symbols turning up in Writing Studio (choosers, marks, the text, print, an ebook) and Capture. Then 0.3 with Writing Studio: Edit in NorthRay Glyph from a chooser and Done back, changing a symbol a published book uses (the question), Typesetting's Keep this version, Insert symbol and `:short-codes:`, and a set's World. Next for Glyph: made-up alphabets (point 15). Also ask him to check 0.185.0 on Windows (scene dates end to end, and Interface size with the new option on and off in each app) and to confirm or change the seven decisions under section 5.

14. Start a fresh conversation in the Claude project, with `CLAUDE_PROJECT_INSTRUCTIONS.md` as the instructions and this archive attached or extracted.
15. Choose: a Windows verification pass (Capture and the Studio editor), housekeeping, or the next feature round.
16. If continuing Writing Studio: the next unbuilt items the director said yes to on 18 Nov are ambience sounds, a deadline goal, a heatmap, set-ups and pay-offs, a revision checklist, character comparison, charts and manuscript format. Ask him which to do first.
17. If continuing Capture: browser sources (WebView2) were promised "soon" on 15 Nov and are the most requested missing source.

## 10. How to resume development from this archive

1. Extract `NorthRay_Complete_Project.zip`.
2. Read `00_Project_Overview/README.md` (the contents guide), then this handover.
3. Give the new conversation `08_Claw_Instructions/CLAUDE_PROJECT_INSTRUCTIONS.md`. Paste it into the project instructions, or attach it.
4. **To work on code:**
   - Either clone the GitHub repository (branch `source`), which is the live copy,
   - or restore `10_Git_History/northray.bundle` with `git clone -b source northray.bundle NorthRay`.
   - `03_Application_Projects/NorthRay-source/` is the same tree without history or build outputs, for reading.
5. Follow the continuity procedure in the instructions: identify the app, read its manual, check the roadmap and issues, inspect the source, confirm the state (`VERSION`, release notes, run the tests), then continue.
6. At the end of the session, update the manuals, the architecture document, the release notes and this handover.
