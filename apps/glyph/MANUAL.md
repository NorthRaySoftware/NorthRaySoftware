# NorthRay Glyph: manual

NorthRay Glyph is a symbol designer for Windows, and the first step towards a full font editor. You draw symbols, ornaments, scene-break marks and character symbols. Each set of symbols becomes a font, and the other NorthRay apps pick it up as you draw.

**Status:** in development (0.1). Built and cross-compiled; **not yet run on Windows**. Its core (outlines, the font it writes, the shared folder) is tested on Linux, where FreeType reads the fonts back.

## The window

- **Top bar:**
  - Save symbol as SVG…
  - Save set as a font… (Ctrl+E)
  - Import a set… (a `.nrglyph` file)
  - A note saying whether the last change is saved.
- **Left:**
  - **Sets:** each set is one font, named after the set. + New set, Rename…, Delete….
  - **Symbols:** the set's symbols as tiles. + New symbol (Ctrl+N).
- **Middle, the canvas:** the symbol on its em square, with:
  - the baseline;
  - the top and bottom of the em;
  - the width line (green);
  - a grid every 50 units.
- **Right:** the symbol's details:
  - its name and character (Rename…, Character…);
  - Copy, Duplicate (Ctrl+D) and Delete;
  - its width (−, +, Fit);
  - Flip across, Flip upside down;
  - previews at 16, 24, 48 and 96 pixels;
  - where the symbols are used.

## Drawing

| Tool | Key | How |
|---|---|---|
| Select | V | Drag a point to move it. Arrow keys nudge it (Shift: 10 units). Double-click a point to turn a corner into a curve's control point, or back. Delete removes the point; Shift+Delete removes its whole outline. |
| Pen | P | Click to place corners; Shift+click places a curve's control point. Two control points in a row make a smooth S-curve. Click the first point, double-click or press Enter to close the outline. Backspace takes the last point back, Esc stops. |
| Rectangle | R | Drag. Shift keeps it square. |
| Ellipse | E | Drag. Shift keeps it a circle. |
| Hexagon, Star | | Drag from corner to corner of the box they fit in. |

- **Cut a hole** (H): the next shape or outline cuts a hole in the shapes under it. This works whichever way you drew it; Glyph turns the outline the right way.
- **Snap to grid** (G): points land on every 10 units. It's on at first.
- **Moving around the canvas:** Ctrl+wheel zooms about the pointer, the wheel scrolls (with Shift, sideways), Space+drag moves, and 0 fits the symbol again.
- **Undo and redo:** Ctrl+Z and Ctrl+Y (or Ctrl+Shift+Z).

## Characters

Each new symbol gets the next free **private-use character**, from U+E000 to U+F8FF. Those characters mean nothing in other fonts, so a symbol never shows up as something else by accident.

**Character…** changes it. Type `U+2042`, or paste a character such as ⁂, to stand in for that character in this font. Glyph refuses a character another symbol in the set already uses, as well as the space and characters a font can't hold.

**Copy** puts the symbol's character on the clipboard. Paste it into Writing Studio, a Capture text, or anything using the set's font.

## In your other apps (sync)

Glyph saves every set, a moment after each change, into one shared folder: `%LOCALAPPDATA%\NorthRay\Symbols`. The folder holds each set's font (`.ttf`), its drawing (`.nrglyph`) and `catalogue.json`. No import step is needed.

- **Writing Studio** checks the folder every two seconds:
  - **In print:** the symbols print in books. The typesetter uses the sets' fonts after the book's own fonts.
  - **In the editor:** they show in the text.
  - **In choosers:** they appear under "A symbol from NorthRay Glyph…" when you choose a character's symbol, a viewpoint's scene-break mark (the character's page › Scene break mark), and the book's scene-break mark (Typesetting › Scene breaks › From NorthRay Glyph…).
  - **In the interface:** they show in its own text too (bible icons, menus).
- **Capture** adds the sets' fonts to the fonts its text can use (Capture 0.23).
- **Renaming or deleting a set:** renaming moves its files; deleting removes them and the apps stop listing it. Books already typeset keep what they printed.

## Saving for other programs

- **Save symbol as SVG…** writes one symbol as an SVG picture, sized to its em square.
- **Save set as a font…** writes a TrueType font (`.ttf`) to install in Windows or use anywhere. It's free to install and embed (fsType 0). The family is the set's name, and the version is 1.000.

## Not yet

- **Planned:** full alphabets and metrics, kerning, OpenType features, importing SVG and pictures to trace, and colour symbols.
- **Proposed:** cubic curves converted for the font, and shapes joined into one outline.
- **Not verified on Windows:** the whole window, the tools, the file dialogs, and the apps picking the fonts up.
