# NorthRay Glyph: manual

NorthRay Glyph is a symbol designer for Windows, and the first step towards a full font editor. You draw symbols, ornaments, scene-break marks and character symbols. Each set of symbols becomes a font, and the other NorthRay apps pick it up as you draw.

**Status:** in development (0.4.0). 0.4 picks shapes with a dragged box and scales them by their handles. Built and cross-compiled, and checked in Wine; **the director's first Windows report (0.3.1) was the window not showing, fixed then; the rest is not yet confirmed on Windows**. Its core (outlines, joining and cutting, tracing, SVG import, the print check, the font it writes, the shared folder) is tested on Linux, where FreeType reads the fonts back.

## The window

- **Top bar:**
  - **Import ▾:** An SVG picture…, Trace a scan or picture…, A set (.nrglyph)….
  - **Export ▾:** this symbol as an SVG or PNG picture; the whole set as a font (.ttf, Ctrl+E), or every symbol as SVG or PNG pictures.
  - A note saying whether the last change is saved.
- **Left:**
  - **Find symbols** (Ctrl+F): type and the list shows matching symbols from every set, by name, description, tag, kind or set. Esc clears it.
  - **Sets:** each set is one font, named after the set. + New set, Rename…, Delete…. Under the chosen set, **World** says whether it's for one of your Writing Studio worlds or every world (the shared library); click it to change.
  - **Symbols:** the set's symbols as tiles. **+ New symbol ▾** (Ctrl+N) makes a blank one or one from a template (below).
- **Middle, the canvas:** the tools in rows along the top, then the symbol on its em square, with:
  - the baseline;
  - the top and bottom of the em;
  - the width line (green);
  - a grid every 50 units;
  - a template's frame (dashed), symmetry's lines and centre, the guide picture, and anything the print check found (boxed).
- **Right:** the symbol's details, scrolling with the wheel:
  - its name, character and kind (Rename…, Character…);
  - what it's said aloud as and its tags (Describe…, Tags…);
  - where it's used (below);
  - Copy, Duplicate (Ctrl+D) and Delete;
  - its width (−, +, Fit);
  - Flip across, Flip upside down;
  - Symmetry, Lines (with the Line tool or when it has lines) and Guide (when it has one);
  - How it looks, and the Print check (below);
  - where the symbols are used.

## Drawing

| Tool | Key | How |
|---|---|---|
| Select | V | Click inside a shape to pick it; Shift+click picks more (or takes one back). Drag a box on an empty part of the canvas to pick every shape and line wholly inside it; hold Alt to pick whatever it touches, Shift to add to what's picked. Ctrl+A picks everything. Drag what's picked to move it; arrow keys nudge it (Shift: 10 units); Delete removes it. Drag one of the eight handles round what's picked to scale it: Shift keeps its shape, Alt scales from the middle, and dragging past the far side flips it. Drag a point to move it; double-click a point to turn a corner into a curve's control point, or back. Delete removes a point; Shift+Delete removes its whole outline. |
| Pen | P | Click to place corners; Shift+click places a curve's control point. Two control points in a row make a smooth S-curve. Click the first point, double-click or press Enter to close the outline. Backspace takes the last point back, Esc stops. |
| Line | L | Click the line's points (Shift+click for a curve). Double-click or Enter ends it; clicking its first point makes a loop. Its width and ends (round or square) are under Lines on the right, for new lines or the picked one. |
| Rectangle | R | Drag. Shift keeps it square. |
| Ellipse | E | Drag. Shift keeps it a circle. |
| Hexagon, Star | | Drag from corner to corner of the box they fit in. |

- **Cut a hole** (H): the next shape or outline cuts a hole in the shapes under it. This works whichever way you drew it; Glyph turns the outline the right way.
- **Snap to grid** (G): points land on every 10 units. It's on at first.
- **Join** (Ctrl+J), **Cut out** and **Overlap** work on the shapes you've picked with Select: Join makes them one outline, Cut out takes the one on top (drawn last) out of the others, and Overlap keeps only where they all overlap. The edges are refitted as curves; shapes that don't touch anything stay exactly as drawn. Ctrl+Z undoes it.
- **Scale…** (shown when something is picked) makes it bigger or smaller by a percentage: 50 is half, 200 twice, and two numbers such as 150 100 scale across and up separately. It keeps its middle. A line's width scales with what's picked.
- **Outline lines** turns the picked line (or every line) into a solid shape with editable edges. You don't have to: the font, SVG and PNG always get lines outlined, so they print cleanly.
- **Moving around the canvas:** Ctrl+wheel zooms about the pointer, the wheel scrolls (with Shift, sideways), Space+drag moves, and 0 fits the symbol again.
- **Undo and redo:** Ctrl+Z and Ctrl+Y (or Ctrl+Shift+Z).

### Templates

**+ New symbol ▾** offers:

| Template | Width | Frame | Starts with |
|---|---|---|---|
| Blank symbol | the em (1000) | none | nothing |
| Scene-break mark | twice the em | wide, about the middle of the line | Mirror across |
| Symbol in a line of text | 0.8 em | on the baseline, up to about capital height | nothing |
| Character icon | the em | the full em, square | nothing |
| Chapter ornament | three ems | the full height, wide | Mirror across |

The frame is drawn dashed on the canvas, the print check uses the kind's usual smallest size (10 pt; icons 8 pt; ornaments 18 pt), and symbols set in text or as breaks are checked for reaching beyond the line.

### Symmetry

**Symmetry** on the right mirrors what you draw **Across** (left and right), **Upside down**, or **Both**, and **Repeated … times round** (− and +, 2 to 24) turns copies round the centre, like petals. Draw one half or one petal and Glyph fills in the rest as you draw. The copies are shown filled but have no points of their own. Drag the centre (the cross) with Select, or **Centre it** to put it back in the middle of the frame. **Make it plain shapes** joins the drawing and its copies into outlines you can edit point by point (the copies then stop following the drawing).

## Starting from what you have

- **Import › An SVG picture…** reads paths (every command, arcs included), rectangles (rounded too), circles, ellipses, polygons, polylines and lines, groups and their transforms, fills (non-zero or even-odd) and strokes (outlined at their width). A shape filled white cuts out what's under it, as an icon drawn white on black means. Pictures, text and `<use>` copies are left out, and the note says how many. The SVG's box becomes the em square, so an SVG Glyph saved comes back as it was. It goes into the symbol if that's empty, else you choose a new symbol or adding to this one.
- **Import › Trace a scan or picture…** (PNG, JPEG, BMP, GIF or TGA) copies the picture into the symbols folder's `guides` folder, places it in the symbol's frame and traces it. On the right:
  - **Ink is darker than** (− and +, or **Best guess**);
  - **Smoothness** (higher: fewer points, smoother curves);
  - **Ignore marks under … pixels** (dirt and specks);
  - **Light ink on a dark ground**.

  The outlines update as you change them. **Replace the drawing** or **Add to it** keeps them; Cancel (Esc) doesn't. The picture stays faded behind the symbol as a **guide**: Guide on the right hides or shows it, makes it fainter or stronger, traces it again or removes it.

## How it looks, and the print check

**How it looks** shows the symbol:
- in a line of book text;
- as a scene break between paragraphs;
- as 16, 24 and 48 pixel icons;
- on paper at its true size at the check's size (when Windows' display scale is right);
- on an ebook's light, sepia and night pages.

Symbols are one colour: they take the text's colour, so they match the page and print in black.

**Print check** looks at the symbol a moment after each change, at the smallest size it's used (− and +; **Usual** goes back to the kind's size):
- **Lines too thin to print:** thinner than the thinnest line that prints, 0.25 pt unless you change it (− and +; 0.25 pt is a common rule of thumb, and a printer may ask for more). Sharp points are meant to be sharp and aren't flagged.
- **Gaps that may fill in:** gaps and holes narrower than that line, which spreading ink can close.
- **Dots too small to print:** pieces of ink less than twice that line across.
- **Outlines that aren't shapes:** an outline with too few points or no area, and an outline you're still drawing.
- **Beyond the line:** a symbol in text or a scene break that reaches above or below the line, where it may touch the lines around it.

Point at a finding to see it boxed on the symbol.

## Names, descriptions and tags

Every symbol has a name (Rename…) and can have a **description**: Describe… asks what a screen reader should say for it ("a crossed-swords divider"). Writing Studio's ebooks use it as the symbol's spoken name, so readers who listen hear what's there. **Tags…** adds words to find it by. Find symbols searches names, descriptions, tags, kinds and set names, across every set.

## With Writing Studio

### Where it's used

**Where it's used** lists the Writing Studio books that use the symbol: in their text, as a character's symbol or scene-break mark, as the book's scene-break mark, or in a chapter's header. Each says whether it's **published**, and whether it:
- **follows Glyph** (your changes reach it); or
- **keeps its own copy** (it stays as it is).

**Keep its copy** and **Follow Glyph** switch a book. A book keeps or follows a whole set at once, since a set is one font. Writing Studio updates the list every half minute while it's open; until it has been opened once, there's no list.

### Changing a symbol that books use

The first change in a session to a symbol that books use asks, above the canvas, which books keep the old version. Published books come ticked. Tick or untick them and choose **Save the change**:
- the ticked books keep the version they have;
- the rest get your change.

Until you answer, your drawing is saved in Glyph but Writing Studio still has the old one. Ctrl+Z undoes the change. If you close Glyph without answering, the ticked choices stand.

### Sets for one world

**World**, under the set's name, puts a set with one of your Writing Studio worlds or with every world (the default). Writing Studio's symbol chooser lists a book's world's sets first, then every world's, with other worlds' under one heading. Its short codes offer the first two. The worlds are the ones Writing Studio lists, so open it once first.

### Editing for Writing Studio

Writing Studio's symbol chooser has **Edit in NorthRay Glyph** under each set: choose a symbol, or **Draw a new one in this set**. Glyph opens on it, starting if it isn't open already. **Done: back to Writing Studio** in the top bar saves at once and takes you back, where the symbol is already updated.

## Characters

Each new symbol gets a **private-use character** (U+E000 to U+F8FF) that no other set uses. Those characters mean nothing in other fonts, so a symbol never shows up as something else by accident. Before 0.2 every set started at U+E000, so two sets' symbols could share a character; Glyph points out such a clash under the symbol's name, and Character… gives it one of its own.

**Character…** changes it. Type `U+2042`, or paste a character such as ⁂, to stand in for that character in this font. Glyph refuses a character another symbol in the set already uses, as well as the space and characters a font can't hold.

**Copy** puts the symbol's character on the clipboard. Paste it into Writing Studio, a Capture text, or anything using the set's font.

## In your other apps (sync)

Glyph saves every set, a moment after each change, into one shared folder: `%LOCALAPPDATA%\NorthRay\Symbols`. The folder holds each set's font (`.ttf`), its drawing (`.nrglyph`), `catalogue.json` (with each symbol's name, description and tags, and each set's world), `guides\` (traced pictures), `usage.json` (written by Writing Studio: which books use what) and `requests\` (Glyph's keep-or-follow requests, which Writing Studio acts on and clears). No import step is needed.

- **Writing Studio** checks the folder every two seconds:
  - **In print:** the symbols print in books. The typesetter uses the sets' fonts after the book's own fonts.
  - **In the editor:** they show in the text.
  - **In choosers:** they appear under "A symbol from NorthRay Glyph…" when you choose a character's symbol, a viewpoint's scene-break mark (the character's page › Scene break mark), and the book's scene-break mark (Typesetting › Scene breaks › From NorthRay Glyph…).
  - **In the interface:** they show in its own text too (bible icons, menus).
- **Capture** adds the sets' fonts to the fonts its text can use (Capture 0.23).
- **Ebooks** (Writing Studio 0.112) carry the fonts of the symbols a book uses, and name each symbol for screen readers by its description.
- **Each book's own copy** (Writing Studio 0.113): a book keeps a copy of every set it uses, stored with the book. If a set is deleted or renamed, the book still shows and prints its symbols from that copy, and Writing Studio says so once.
- **Renaming or deleting a set:** renaming moves its files; deleting removes them and the apps stop listing it. Books already typeset keep what they printed.

## Saving for other programs

Export ▾:
- **This symbol as an SVG picture…** writes it sized to its em square.
- **This symbol as a PNG picture…** asks how tall (in pixels, the full height of a line) and black or white, on a clear background.
- **The whole set as a font (.ttf)…** (Ctrl+E) writes a TrueType font to install in Windows or use anywhere. It's free to install and embed (fsType 0). The family is the set's name, and the version is 1.000.
- **Every symbol as SVG pictures… / as PNG pictures…** writes one file per symbol, named after it, into a folder you choose: for covers, websites and maps made in other programs.

Lines and symmetry are always outlined and completed in what's saved.

## Not yet

- **Planned, next:** made-up alphabets (a whole script mapped to keys, built into a font for a world), then full metrics, kerning and OpenType features.
- **Later (the director, 29 Nov):** colour symbols.
- **Not verified on Windows:** the whole window, the tools, the file dialogs, the menus, tracing a real scan, opening from Writing Studio and Done, and the apps picking the fonts up.
