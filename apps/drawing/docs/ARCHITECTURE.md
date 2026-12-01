# NorthRay Drawing: architecture

Developed by the NorthRay Software project. Started 29 November 2026 (suite 0.194.0, Drawing 0.1.0).

## Decisions (the director, 29 Nov 2026)

1. **Order:** after Conlang 0.1. Drawing 0.1 is the core plus map mode; 0.2 brings character sheets and reference boards; 0.3 brings covers, interior art, soft proofing and DPI warnings.
2. **Sharing:** Writing Studio keeps its cover designer, the bible's maps with pins, and the Artwork library. Drawing paints into them and doesn't duplicate them.
3. **Input:** the director's PC has a touch screen and no pen. Touch works now; pen pressure comes through Windows' pointer input and stays untested until a pen is available.
4. **Hand-made by design:** no generative AI, said plainly in the app and on the website.

## Shape

```
libs/drawcore            portable C++ (no Windows code), tested on Linux (drawcore_tests)
  draw/draw.hpp          the whole interface
  src/core.cpp           Tiled<C> copy-on-write tiles; Coverage and the scanline fill; stroke outlines; paint;
                         blend modes; the document, layers, masks, merging, canvas size; selections, flood fill,
                         moving; the composite and vector caches; History
  src/brush.cpp          Stroke (dabs, smoothing, pressure, no build-up within a stroke); map brushes' shapes
  src/shapes.cpp         vector shapes; text from font files with FreeType, laid along a path; compass, scale bar
  src/files.cpp          PNG in and out (stb), pictures as layers, .nrdraw (miniz), the timelapse and its GIF
apps/drawing             the Windows app (cjui, Win32 + Direct2D)
  main.cpp               one copy; a second launch passes its command line (WM_COPYDATA "NRD1")
  drawing_window         tools, canvas, colour, tool settings, layers; pointer input; files; the library
libs/cjui                Gfx::updatePixels and Gfx::drawPixelsPart (0.194): part of a kept bitmap updated, and drawn
                         sharp when zoomed
libs/studiocore          Library::changedElsewhere (0.194): SQLite's data_version, so Writing Studio notices
                         Drawing's (and Conlang's) writes and reloads
```

## The engine

- **Pixels** are premultiplied RGBA, 8 bits, in 64×64 tiles held by `shared_ptr<const Tile>`. A missing tile is blank. `edit()` copies a tile that's shared before changing it.
- **Undo** keeps whole `Document` copies. They share tiles, so a step costs only the tiles it changed (`History::bytes` measures it). It's unlimited.
- **Coverage:** polygons are filled by the non-zero rule, with five samples down each pixel and exact coverage across. Strokes are unions of discs and quads, all wound the same way.
- **Brushes** paint round dabs into a per-stroke strength mask (the most any dab gave each pixel; the airbrush adds instead). Each changed pixel is then recomputed from the layer as it was before the stroke, so overlaps in one stroke never darken. Smoothing is a lazy brush that catches up on `finish`.
- **Map brushes** gather the stroke's path, and on `finish` paint `mapBrushParts`: noise-shaken lines (coast, river), dashed runs (road), and stamps sorted back to front (mountains, hills, trees), whose faces are filled with the paper colour. A seed keeps them repeatable.
- **Shapes layers** hold `Shape`s, drawn into a per-layer `VectorCache` whenever their hash (`shapesVersion`) changes.
- **Labels:**
  - FreeType outlines (conics and cubics flattened) are laid along the path: each character is centred at its distance along it and turned to the path's direction.
  - Paths drawn right to left are reversed, so the text reads left to right.
  - A halo is the text's coverage grown by `dilate`.
- **Composite:** float accumulation over the paper, using the separable blend modes on premultiplied colour, with each layer's opacity and mask.
- **The .nrdraw file** is a zip:
  - `drawing.json`: format `northray-drawing` version 1, the layers, shapes and links;
  - `layers/<id>.png` (straight RGBA) and `masks/<id>.png` (grey);
  - `preview.png`;
  - `timelapse/NNNNN.png`.
- **The timelapse** keeps a picture at most once a second, at most 720 pixels a side. The GIF has a palette per frame (its 256 commonest colours at 5 bits a channel) and LZW, and loops.

## The window

- The canvas is the composite in `view_`, kept as one Direct2D bitmap. Changes update only their dirty rectangle (`updatePixels`). Undo and redo find the changed tiles by comparing tile pointers (`changedArea`).
- **Input:**
  - The mouse comes through cjui's handlers.
  - Pens and touch come through `WM_POINTERDOWN`/`UPDATE`/`UP`. A pen gives pressure (`GetPointerPenInfo`) and its eraser end. Two touches pan and zoom, and take back a stroke the first finger began.
  - Pointer messages that start outside the canvas aren't handled, so Windows turns them into mouse clicks for the panels.
- **The library:** opened like Conlang's (Writing Studio's settings, or `--library`), without backups.
  - Artwork: `addArtwork(png)`, plus the setting `drawing:art:<artwork id>`, the .nrdraw stored as a blob, so Edit in NorthRay Drawing brings the layers back.
  - Maps: the entry's `mapBlob` and `pins` (0..1 across the map), plus `drawing:map:<entry id>`.
  - Writing Studio's 2-second tick sees `changedElsewhere()`, saves what's being typed, and reloads.
- **Fonts:** seven open-licence families copied from Writing Studio's fonts into `fonts\` beside the app (by CMake), and four of Windows' own. All of them are FreeType fallbacks for each other.

## Bible palettes (0.1.1, suite 0.240.0)

From the director's Drawing suggestions 15–18 and 22 (palette check, character sheet and palette history, points 19–21, are not built).

- `draw::Document::pageIds` (up to 12 entry ids; `drawing.json` `pages`). `DrawingWindow::linkedPages()` is those plus a map's own place.
- The colour panel's BIBLE PALETTES block (`drawBiblePalettes`): per linked page its name, its swatches (click paints with it and flashes the name and hex) and a ⋯ menu (`pageMenu`): add the colour in use (asks for a name), add from a .gpl or .ase file, export as .gpl or .ase (all through `studio::palette`), unlink. "Link a bible page…" (`linkPage`) lists pages in every world.
- **Two-way sync is shared storage, not copying:** the palette is `Entry::palette`, so there is nothing to drift. Each write (`setPagePalette`) reloads the library and starts from the page as it is now, then `updateEntry`; Writing Studio sees it by `changedElsewhere`, and Drawing reloads on its own library timer, so a change in Writing Studio shows in the panel. Because each write starts from the current page, a colour added on one side is never undone by the other. There is no ask-which-to-keep box: a swatch edited in both places at once is last-write-wins, which the director's point 17 would have asked about; add it if it matters.
- `--page <entry id>` (from Writing Studio's palette, Draw with it…) links the page to the open drawing.
- Tested: `drawcore_tests` 196 (the links round-trip in the file). Both apps cross-compile. **Drawing's window didn't start under Wine here, so the panel hasn't been seen running anywhere.**

## Testing

- `drawcore_tests` (195 checks): tiles and sharing; coverage (areas, holes, clipping, pressure, halos); painting (normal, erase, alpha lock); blend modes; masks; merging; strokes (no build-up, pressure, erasing, smoothing, the airbrush, masks); every map brush; selections and moving; flood fill; undo and its cost; vector caches; canvas size; pictures; text along paths; roses and bars; the file's round trip; PNG; the GIF.
- `testChangedElsewhere` in studiocore.
- **Not run on Windows:** the window, pointer input (touch, pen), Direct2D's partial updates, and the hand-off with Writing Studio.
