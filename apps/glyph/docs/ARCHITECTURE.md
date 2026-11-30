# NorthRay Glyph: architecture

Developed by the NorthRay Software project. Started 29 November 2026 (suite 0.186.0, Glyph 0.1.0).

## Decisions (the director, 28 Nov 2026)

1. **Symbols first, fonts later.** The first release draws vector symbols (ornaments, scene breaks, character symbols) and packs each set into a symbol font. Full alphabets, kerning and metrics come in later milestones.
2. **Name:** NorthRay Glyph.
3. **"Glyph should auto sync to all relevant apps."** One shared folder, saved to as you draw, that the other apps watch (below). No import step and no setting.

## Shape

```
libs/glyphcore     portable C++ (no Windows code), tested on Linux with FreeType reading the fonts back
  glyph.hpp        Set (name, unitsPerEm 1000, ascent 800, descent 200), Glyph (name, code, advance, contours),
                   Contour (points: x, y, on-curve), shapes, JSON (.nrglyph), SVG, TrueType, the shared catalogue
apps/glyph         the Windows app (cjui, Win32 + Direct2D)
  glyph_window     sets, symbol tiles, canvas with tools, details and previews, export
libs/cjui          Gfx::path (filled or stroked outlines of lines and quadratic curves) and Gfx::setExtraFonts
                   (an app's font files as DirectWrite fallback for given characters, process-wide)
```

- **Outlines are TrueType's:** quadratic curves, on- and off-curve points, and an implied on-curve point between two control points. The canvas, the SVG and the font all read the same contour. Fills use the non-zero rule. `addContour` turns a filled outline clockwise (y up) and a hole the other way, so a hole drawn either way still cuts.
- **The font (`glyph::ttf`):**
  - Tables: `cmap` (format 4 for the BMP and format 12), `glyf`/`loca` (long), `head`, `hhea`, `hmtx`, `maxp` 1.0, `name` (Windows, en-US), `OS/2` v4 (Basic Latin and Private Use bits, vendor NRSW, fsType 0) and `post` 3.0.
  - Glyph order: .notdef (an empty box), the space, then the set's glyphs in code order.
  - No hinting. Checksums are computed, including `checkSumAdjustment`.
  - `problems(set)` refuses a shared code, the space, surrogates and codes above U+10FFFF.
- **Codes:** new symbols take the next free private-use code from U+E000 (`nextCode`); Character… may choose any other.

## Sync (the shared catalogue)

- **The folder:** `%LOCALAPPDATA%\NorthRay\Symbols` (`glyph::sharedFolder`).
- **Saving:** Glyph publishes every set 700 ms after a change (`publish`). It writes `<slug>.ttf` and `<slug>.nrglyph` through a temporary file and a rename, then updates `catalogue.json` (`{format: "nrglyph-catalogue", sets: [{name, family, font, source, glyphs: [{name, code}]}]}`). A renamed set's old files are unpublished first. The folder is also Glyph's library: it loads its sets from the catalogue's sources.
- **Readers:**
  - `catalogue()` ignores entries that name files outside the folder or fonts that are missing.
  - `fontFiles()` gives the fonts' paths.
  - `stamp()` (the modification times and sizes of the catalogue and every font) changes whenever Glyph saves.
- **Writing Studio (0.109):** `refreshSymbols()` runs on the two-second tick and when the editor starts.
  - When the stamp changes, it calls `typeset::setSharedSymbols(files, stamp)`. The typesetter's fallback fonts become the book's `symbols` folder, then the Glyph fonts, opened under a key with the stamp, so a redrawn symbol is read afresh.
  - The interface's text gets `gfx_.setExtraFonts(files, the sets' codes)`.
  - The editor gets `symbols` (FontFace from `https://symbols.nrstudio.localhost/<font>?v=<stamp hash>`, a host mapped to the folder, appended to the text's font stack through `--symbol-fonts`).
  - An open Typesetting is set again. The choosers offer "A symbol from NorthRay Glyph…" (`pickGlyphSymbol`).
- **Capture (0.23):** `withSymbols()` adds the fonts, and a `#stamp` entry, to the files its DirectWrite font collection is built from (checked at most every two seconds). The sets' families appear in its fonts and its text draws with them.
- **One copy at a time:** a mutex (`NorthRay.Glyph.Running`). A second launch brings the first forward, so two copies never write the folder at once.

## Tested

- `glyphcore_tests` (64 checks):
  - shapes and orientation, flips, bounds;
  - JSON round trip and rejecting bad input;
  - problems with codes;
  - SVG path data, including a contour made only of control points;
  - the font: the whole-font checksum, family and style names, metrics, cmap lookups, outlines' contour and point counts, an advance and a box read back with FreeType, and a ring rendered with ink round a hole;
  - the catalogue: publish, update, a second set, entries pointing outside the folder or at missing files ignored, unpublish, the stamp changing.
- `studiocore_tests`: a Glyph set published, given to the typesetter, and its private-use symbol printed as a viewpoint's scene-break mark, with its font embedded in the book.
- The app, Writing Studio's and Capture's wiring, and cjui's `path` and `setExtraFonts` are cross-compiled. **None has run on Windows.** Wine crashes on start in this environment.

## 0.2.0: making symbols (suite 0.189.0, 29 Nov 2026)

The director's "Making symbols" list (16 points). He chose (AskUserQuestion, 29 Nov): three releases (0.2 = points 1–9 and 16; 0.3 = 10–14, the Writing Studio link-up; made-up alphabets after); scans traced and kept as a guide; books keep their own copy of symbols (0.3); colour later.

### Core (`glyph/tools.hpp`; `src/shape.cpp`, `svgin.cpp`, `raster.cpp`; tested on Linux)

- **Data (`.nrglyph` version 2, still reads 1):**
  - `Glyph` gains `lines` (`Line{points, width, round}`), `description`, `tags`, `kind` (`Kind::Any/Break/Inline/Icon/Ornament`), `symmetry` (`Symmetry{mirror 0–3, radial 1–24, cx, cy}`) and `guide` (`Guide{file, x, y, width, opacity, shown}`).
  - A guide's file is a bare name in `<Symbols>\guides\`; one with a path or `..` is dropped on reading.
  - The catalogue's items carry `description` and `tags`.
- **`outlines(g)`** is what every output uses (font, SVG, PNG, previews, the check, `bounds`):
  - the contours exactly as drawn;
  - each line outlined (`outlineLine`: Clipper2 `InflatePaths`, round or mitred joins, round or butt ends, a loop joined);
  - with symmetry, `symmetryCopies` of all of it. Mirrors reverse the point order so fills stay fills; turns are clockwise about (cx, cy).
  - The copies overlap rather than being merged (non-zero fill), so the drawn curves are kept exactly. `bake` merges them (Make it plain shapes).
- **Curves:**
  - `flatten` (quadratics split by their deviation).
  - `fitCurves`: corners where the edge turns more than 35°, judged over a span of 2.5× the tolerance (noise and chords don't count); a sharp single-point turn is always a corner. Straight runs become lines; the rest are Schneider cubics, split into quadratics within half the tolerance. Implied on-curve points are dropped.
- **Combining (`combine`, `merged`):**
  - Clipper2 2.0.1 (`libs/third_party/clipper2`, Boost licence; `-w`), `ClipperD` at 2 decimals, non-zero fill, a `PolyTreeD` so outer edges are made clockwise and holes anticlockwise, refitted.
  - A contour whose box meets nothing on the other side is kept exactly (Join, Cut out) or dropped (Overlap, and Cut out's cutters).
- **SVG import (`importSvg`):**
  - A small tag reader; `defs`, `clipPath`, `mask`, `symbol`, gradients, `style` and `title` are skipped; `image`, `text` and `use` are counted as notes.
  - Inherited fill, stroke, stroke-width, fill-rule, display and transform.
  - Path commands M L H V C S Q T A Z (arcs to cubics, cubics to quadratics within 0.4 font units); rect (with rx/ry), circle, ellipse, polygon, polyline and line.
  - Even-odd: orientation by nesting depth. Non-zero: the largest outline made clockwise.
  - A white fill cuts out (`combine` CutOut); strokes are outlined.
  - The viewBox maps to the em square (its top at the ascent), so `svg()` output round-trips.
- **Tracing (`loadGray`, `autoThreshold`, `trace`):**
  - stb_image (static, PNG/JPEG/BMP/GIF/TGA) over white, so clear parts are paper; shrunk by a box filter to 1,200 px.
  - Otsu's threshold.
  - Marching squares with interpolated crossings; saddles settled by the cell's centre; a one-pixel paper border so every edge closes.
  - Loops smaller than the speck size are dropped; each is smoothed three times ([1 2 1]/4), placed (left, top, width), oriented by nesting depth and fitted at the smoothness tolerance.
- **Rendering (`render`):** a scanline non-zero fill, 4 sub-rows with exact horizontal coverage. `png()` writes RGBA with stb_image_write, the ink in one colour on clear.
- **The print check (`checkPrint`):**
  - T = minLine / size × em; pixels of min(max(T/6, em/700), em/120) units (at most 700 a side, so it's quick).
  - Exact distance transforms (Felzenszwalb).
  - **Thin ink:** ink a disc of radius T/2 can't reach (opening), grouped. Groups smaller than about a corner's sliver (area under 3.2r², or shorter than 3r) are let go, so sharp corners and star points aren't flagged.
  - **Gaps:** the same on the paper.
  - **Tiny dots:** pieces under 2T across.
  - **Unclosed:** contours with fewer than 3 points or no area.
  - **Outside:** Inline and Break symbols beyond the ascent or descent.
  - Each finding has a box in font units and a measured size in points (thickness about 2 × the deepest distance − ½ pixel).
  - Timing (−O2, a star and a circle): 16 ms at 8 pt, 23 at 10, 66 at 18, 180 at 36. The app runs it 350 ms after a change, and again when the size or line changes.
- **Templates:** `frameOf(kind)` and `fromTemplate(kind)`:
  - Break: 2 em wide, mirrored.
  - Inline: 0.8 em, baseline to 0.875 of the ascent.
  - Icon: the em.
  - Ornament: 3 em, mirrored.
  - `printSizeOf`: 10 pt (8 pt icons, 18 pt ornaments).
- `fileNames(set, ext)`: slugs made unique for exports.

### The app

- **Top bar:** Import ▾ and Export ▾ (`cjui::showMenu` at the pointer).
- **Side:**
  - A search field drawn by Glyph: WM_CHAR in `onMessage` while it has focus, Ctrl+F to focus it, letters kept from the tools. It matches every word against the name, description, tags, kind and set name, and lists results by set.
  - Tiles draw `outlines(g)`.
- **Canvas:**
  - The toolbar wraps into rows (`toolbarH_`). Its tools are Select, Pen, Line, Rectangle, Ellipse, Hexagon and Star; Cut a hole and Snap; Join, Cut out and Overlap; Outline lines.
  - **Select:** a point (contour or line); else a line within half its width; else the topmost contour containing the pointer (even-odd ray test). `selShapes_` is kept in picking order; drag moves what's picked; Delete deletes it.
  - **Cut out:** the highest-index picked contour cuts the rest. **Join:** `merged`. **Overlap:** an intersection folded over the picked.
  - The symmetry centre is a draggable cross; the guide is drawn with `Gfx::drawImage` (fit, at its opacity); a template's frame and the check's findings are dashed boxes (the one pointed at is stronger).
- **Details** scroll (`detailsScroll_`). Trace mode replaces them with its controls; the trace reruns on each change (`trace_` keeps the Gray).
- **Previews:**
  - Text in `Font::Serif` 15 with the symbol at 15 DIPs on an estimated baseline.
  - A break between bars.
  - Icons at 16, 24 and 48.
  - Paper at pt × 96/72 ÷ `contentZoom()`.
  - Three ebook pages.
- **Settings:** `%LOCALAPPDATA%\NorthRay\Glyph\settings.txt` (`minLine`, `lineWidth`).
- **Codes:** `freeCode()` takes a private code no set uses (new, duplicate and imported symbols); `clashOf` warns under the name when another set uses this symbol's code. Before 0.2, every set started at U+E000.

### Writing Studio 0.112 (point 9, and a fix)

- The EPUB carried no Glyph font, so Glyph symbols in ebooks showed as boxes. Now:
  - `typeset::setSharedSymbolChars` (code → font file, name, description) is filled by `refreshSymbols` from the catalogue; for a code two sets share, the first set has it, as in print.
  - `ebook::buildWith` ends with `withSymbolNames`, which wraps each such character, outside tags, in `<span class="sym" role="img" aria-label="description or name">` and collects the fonts.
  - `publish::buildEpub` wraps the book's own scene-break mark too, then embeds the fonts as `fonts/symbols/sN.ttf` (`fontMayBeEmbedded`), with `symbolFontCss` (`span.sym` in those families).
  - Preview uses the same CSS from the symbols host.
- Tested by `testEbookSymbols111`: wrapping, attributes left alone, a name when there's no description, other characters untouched, the font in the EPUB and its manifest, the CSS, the chapter's span, and the book's mark.

### Tested

- `glyphcore_tests` 124 (was 64):
  - Fitting: a circle within 2 units in 24 points or fewer; a square stays 4 corners; a D shape's area.
  - Combining: Join, Overlap, Cut out areas; a hole cut; untouched kept exactly.
  - Lines: area of round and square ends, a curve.
  - Symmetry: mirror orientation, 3 copies for Both, 5 for 6-way, 11 for mirror and 6-way; outlines in the font read by FreeType (4 contours); bake to one.
  - Templates.
  - Trace: a ring with dirt, 2 outlines, area within 3%, under 80 points; invert; PNG written and read back.
  - SVG: every element, transform, white cut, even-odd, stroke, notes, a round trip.
  - The print check: a solid square and a star clean; a 0.1 pt line found, with its place and size; clean at 40 pt; a gap; a dot; outside; unclosed.
  - Storage v2 round trip; a bad guide path dropped; v1 read; v3 refused; catalogue descriptions; export names.
- `studiocore_tests` 2,835.
- The app is cross-compiled; Wine crashes on start, so **nothing has run on Windows.**

## 0.3.0: Glyph and Writing Studio together (suite 0.190.0, 29 Nov 2026)

The director's points 10–14. He chose (29 Nov):
- **Changes to used symbols:** ask once, with published books ticked to keep the old version.
- **Short codes:** both a list after ":" and a whole ":name:".
- **A set's world:** chosen in Glyph.

### Files in the shared folder (glyphcore; tested)

- **Sets and the catalogue:** `Set::world`/`worldName` in `.nrglyph`, and the same keys in each catalogue entry. `fontFileOf(set)` (`<slug>.ttf`) is a set's key everywhere.
- **`usage.json`** (`Usage`, `usageJson`/`usageFromJson`, `writeUsage`, which writes only when the text changed, and `readUsage`):
  - Writing Studio writes it; Glyph reads it.
  - `books[]`: `{id, title, world, published, uses: [{font, code}], kept: [font]}`.
  - `worlds[]`: `{id, name}`.
  - `booksUsing(u, font, code)`.
- **`requests\<time>-<n>.json`** (`sendRequests`, `pendingRequests` oldest first, `doneWith`):
  - Glyph writes `{book, font, keep}`. Each request is a new file renamed into place, so the two programs never write the same file.
  - Writing Studio acts on the requests and deletes them. Unreadable files are listed so they're cleared too.
- **`saveDrawing(set)`:** the `.nrglyph` alone, used while a change waits.

### Writing Studio core (`studio/glyphlink.hpp`, tested by `testGlyphLink113`)

- **`usedIn(lib, book, codes)`:** looks in node titles and text, the book's world's (or its own) entries' typed `symbol` and `breakMark`, the design's `sceneBreak`, and the headers' symbols.
- **`BookCopies`** (setting `glyph:<book>`): `{font, name, blob, kept, missing, chars}`. The font itself goes into the library's file store (`storeBlob`), so it travels with the library and its sync.
- **`sync(lib, sets, requests)`:**
  1. Requests first: keep or follow; a keep request with no copy yet makes a kept copy from the current font.
  2. Then for each book:
     - codes from Glyph's sets plus its copies (the first set wins a shared code);
     - a copy for each set it uses;
     - a copy that isn't kept is updated when the font, name or characters change;
     - a set gone from Glyph is marked missing (reported once in `newlyMissing`), and the book keeps its copy;
     - an unused copy that isn't kept is let go.
  3. Returns `BookUse` rows for `usage.json`, and `changed`.
- **`symbolsFor(lib, book, sets)`:** the book's copies (blob paths) first, then Glyph's own. `typeset::snapshot` fills `Source::symbolFonts`/`symbolChars` from the copies.
  - The typesetter calls `Fonts::setBookSymbols` before its fallbacks, so the book's copies come before the Noto symbols and Glyph's shared fonts.
  - The ebook lays `src.symbolChars` over the shared map, so a published book's EPUB carries the version it kept (tested: the EPUB's font is the old bytes).
- **`setsFor(sets, world, others)`** orders the chooser. **`shortName`** gives the codes.

### Writing Studio app (`studio_glyph.cpp`)

- **`syncGlyph`:** runs when Glyph's stamp changes, when requests are waiting (checked every 2 s), or every 30 s.
  - It reads the requests, calls `sync`, deletes the requests and writes `usage.json` (with the library's worlds).
  - It flashes once per book and set for a missing set, and sets the book again if Typesetting is open.
- **`pickGlyphSymbol(title, world)`:**
  - "This world's" sets, then "Every world's"; other worlds' in a submenu.
  - Each set ends with **Edit in NorthRay Glyph ›** (its symbols, and Draw a new one in this set).
  - Last: **Open NorthRay Glyph to draw a symbol…**.
- **`openInGlyph`:** `cjui::findInstalledApp("glyph", "NorthRayGlyph.exe")`, then `CreateProcess` with `--edit "<font>" <hex>` or `--new "<font>"`, and `--back <hwnd>`; `AllowSetForegroundWindow`.
- **`insertGlyphSymbol`:** in the right-click menu and Chapter tools (rarely used, so under More); sends `insertText` to the editor.
- **`sendSymbols`:** the fonts as before, plus `chars` (`{c, n, name, set}`) for the open book's world and every world.
- **Typesetting › Symbols from NorthRay Glyph:** each copy's state, with **Keep this version** / **Follow NorthRay Glyph** (`syncGlyph` with its own request).

### Editor (`shortcodes.js`, tested by `shortcodes.test.mjs`; the list in the Chromium harness `codecheck.cjs`)

- **`codeBefore`:** a colon after a space, an opening bracket or quote, or the start, then a letter or digit and more of them or dashes. Times like 10:30 and a colon in prose don't start one.
- **`matching`:** names starting with the query, then a word starting with it, then containing it (8 at most).
- **`wholeCode`:** for the closing colon.
- **The `codes` plugin** comes first, ahead of the input rules and keymaps:
  - `handleTextInput(":")` turns a whole code into its symbol.
  - Its view keeps `#codelist` under the colon.
  - `handleKeyDown` handles ↑/↓, Enter/Tab to choose, and Esc to close for that code.
- **`insertText`** message.

### Glyph app

- **`main.cpp`:** passes its command line to `create`. A second launch hands it to the running copy with `WM_COPYDATA` (`dwData` "NRG1").
- **`openFromCommand`:** selects the set by `fontFileOf` and the symbol by code (or makes a new symbol), and keeps `back_`. **Done: back to Writing Studio** in the top bar calls `done()`: answer any waiting question, save now, `SetForegroundWindow(back_)`.
- **`loadUsage`:** reads `usage.json` every 3 s when its time changes.
- **Where it's used:** under the symbol, each book with Keep its copy / Follow Glyph (`sendRequests`, and the list updated at once).
- **`maybeHold`** (from `changed`), once per font and code per session:
  - When books that don't already keep the set use the symbol, `held_` lists them (published ones ticked) and the save timer writes only the drawing for that set.
  - `drawHeld` shows the question above the canvas.
  - `finishHeld` sends the keep requests, then saves (publishes). `onDestroy` does the same with the ticked choices.
- **World:** under the chosen set: every world, or one of `usage_.worlds`.
- **Delete…:** says how many books use the set, and that they keep their copies.

### Not verified

Everything on Windows: launching from Writing Studio, `WM_COPYDATA`, `SetForegroundWindow` back to Studio, the two apps' timing round the shared files on a real PC, and the chooser's submenus. Tested on Linux: the file formats, the copies, keeping, missing sets, the typesetter and ebook using a kept copy, and the editor's short codes in Chromium.

## 0.3.1: the window shown (suite 0.191.0, 29 Nov 2026)

The director: Glyph "starts as a background process but not the app itself". Cause: cjui's `createWindow` doesn't show the window (each app calls `ShowWindow(hwnd(), show)` after creating it; Writing Studio, Capture, Files, Browser and the Launcher do), and `GlyphWindow::create` never did, from 0.1 on. Now it calls `ShowWindow` and `UpdateWindow` at the end of `create`. A second launch that finds an unseen copy (from 0.3.0 or before) shows it rather than exiting silently. Not caught before because nothing of Glyph has run on Windows (Wine crashes on start here); the other apps' start-up was the pattern to check against.

## 0.4.0: picking with a box, and scaling (suite 0.229.0, 30 Nov 2026)

The director's request of 30 Nov, 20:10: "click and drag selection and scaling".
- **Core (glyphcore):**
  - `Part` holds the outlines and lines picked.
  - `partIn(g, box, touching)` finds what's wholly inside a box, or anything whose flattened curve crosses or enters
    it.
  - `boundsOf(g, part)` measures the drawn curves; control points don't count, and a line's half-width is added.
  - `scale(g, part, sx, sy, cx, cy)`: a flip reverses the outlines so they stay filled, and a line's width scales by
    √|sx·sy| (at least 1 unit).
  - `scalingFor(bounds, handle, u, v, keepShape, fromCentre)` works out the scales and fixed point for a handle
    dragged to (u, v). The opposite side, or the middle, stays put; a corner keeps its shape with the larger scale; the
    box is never thinner than a unit, and going past the far side flips it.
  - Tested in `testPartsAndScaling04`. glyphcore: 161 checks.
- **Window:**
  - Select on empty canvas starts a box. The box is dashed for "wholly inside" and solid with Alt, which picks
    whatever it touches; Shift keeps what was picked.
  - `selLines_` holds several picked lines beside `selLine_`, which is the one the Lines panel edits. `picked()` joins
    them, and moving, nudging, deleting and drawing all use it.
  - The handles: `handleRects`/`handleAt`, with resize cursors through `WM_SETCURSOR`. A drag always rescales from
    `scaleFrom_`, the symbol as it was when the drag started, so it never drifts. The dragged edge snaps to the grid,
    and the whole drag is one undo step.
  - `selectAll` (Ctrl+A) and `scalePicked` (Scale…, a percentage or two).
  - Alt released after an Alt+drag is swallowed (`WM_SYSKEYUP`). Without that, Windows opened the window menu and
    the next key went to it: Wine showed Ctrl+A doing nothing.
- **Tested in Wine at 1366×900** (Glyph runs there now with a clean environment):
  - Boxing the rectangle.
  - The corner handle, and Shift for keeping the shape.
  - Undo twice.
  - Alt-boxing half of a circle.
  - Ctrl+A after an Alt drag.
  - Scale… at 50%, which halved the line's width to 20, then Undo.
- **Needs a real Windows PC:** the resize cursors, touch dragging, and how it feels.
