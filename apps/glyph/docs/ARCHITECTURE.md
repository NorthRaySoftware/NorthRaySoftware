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
