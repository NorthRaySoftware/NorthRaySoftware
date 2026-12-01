# NorthRay Drawing: manual

NorthRay Drawing is for painting your art and drawing your maps. You paint on layers with pressure-sensitive brushes, mix pictures and editable shapes in one drawing, and in map mode draw coastlines, rivers, mountains and forests, letter the map along curved lines and pin a place's map in Writing Studio's bible. What you make can go straight into Writing Studio.

Everything is drawn by hand. NorthRay Drawing has no generative AI.

**Status:** in development (0.1.1). 0.1.1 adds bible palettes: link a drawing to bible pages and their named colours open under Colour (the ⋯ beside a page adds the colour in use, adds from or exports .gpl and .ase); the palette is the page's own, shared with Writing Studio. Built and cross-compiled; **not yet run on Windows**. Its drawing engine (layers, brushes, map brushes, shapes, lettering, selections, blend modes, masks, undo, the file and the timelapse) is tested on Linux. Touch drawing uses Windows' pointer input and should work on a touch screen. Pen pressure is untested until a pen is available.

## The window

- **Top bar:**
  - **New** (Ctrl+N): a landscape, a portrait page (A4 at 300 dpi), a square, a map (parchment paper, in map mode, with Water, Features and Labels layers), or a size of your own up to 12000 pixels a side.
  - **Open ▾:** a drawing or picture (Ctrl+O), a picture from Writing Studio's Artwork, or a place's map from Writing Studio's bible.
  - **Save** (Ctrl+S; Ctrl+Shift+S saves as another file): a NorthRay drawing (.nrdraw), with its layers, shapes and timelapse.
  - **Export ▾:**
    - a PNG picture (Ctrl+E);
    - the timelapse as an animated GIF;
    - **Save to Writing Studio's Artwork**, or **Save to the place's map** for a map that belongs to a place;
    - **Bring in a picture as a layer…**;
    - **Canvas size…**.
  - **Undo** (Ctrl+Z) and **Redo** (Ctrl+Y). Pointing at them says what they'd undo or redo.
  - **Map mode**, on or off.
- **Left:** the tools, and the colour you're painting with.
- **Middle:** the drawing. The bottom left shows its zoom and size, and whether you're drawing on a layer's mask.
- **Right:** the colour, the tool's settings and the layers. The wheel scrolls it.

Unsaved changes are marked • after the drawing's name, and closing asks before they're lost.

## Moving around

- The wheel zooms in and out where the pointer is. Shift and the wheel moves sideways.
- Hold Space and drag, or drag with the middle button, to move the drawing.
- On a touch screen, two fingers move and zoom it.
- Ctrl+0 fits the drawing in the window; Ctrl+1 shows it at its own size. Ctrl and + or − zoom too.
- Zoomed in to 200% or more, each pixel shows as a sharp square.

## Painting

**Brushes** (B): Pen, Pencil, Soft brush, Airbrush and Marker. For each:

- **Size** (also [ and ]), **Opacity**, **Hardness** (from a soft edge to a hard one) and **Smoothing**. Smoothing makes the line follow the pointer at a distance, for steadier curves; it catches up when you stop.
- **Pressure: size** and **Pressure: opacity**: with a pen, pressing harder draws thicker or darker. A mouse or a finger always draws at full pressure.
- One stroke never builds up darker where it crosses itself, except the airbrush, which keeps spraying while you hold it still.
- A pen's eraser end (or its eraser button) erases.

**Eraser** (E) erases with the current brush's shape.

**Fill** (G) fills the area of one colour you click, by what's shown or by this layer alone, with a **Tolerance** for how different a colour can be and still count. The fill tucks one pixel under anti-aliased edges, so no pale fringe is left.

**Pick** (I) takes the colour you click. Alt+click does the same with the brush, eraser or fill.

**Colour:** hue, strength and brightness sliders; type a colour as #RRGGBB; or choose a swatch. Map mode adds map colours. The colours you've used most recently are kept below.

## Selections

**Select** (M) draws a **Box**, an **Ellipse** or a **Lasso** (freehand).

- Shift adds to the selection; Alt takes away. A click without dragging selects nothing again.
- Painting, filling and erasing stay inside the selection. Its edge shows as a dashed line.
- **All** (Ctrl+A), **None** (Ctrl+D), **Invert** (Ctrl+Shift+I), **Clear it** (Delete) and **Fill it**, also on the right-click menu.

**Move** (V) drags what's selected on this layer, or the whole layer when nothing is selected.

## Layers

The layers are listed on the right, top first.

- Click one to draw on it, and ◉ to hide or show it.
- **+ Layer** adds a picture layer above the chosen one. **+ Shapes** adds a shapes layer, whose lines, boxes, ellipses and labels stay editable.
- **Opacity:** how strongly it shows.
- Right-click a layer, or **More for this layer…**, for:
  - **Rename…**, **Duplicate**, **Merge down** (keeping how it looks), **Delete**;
  - **Blend mode:** Normal, Multiply, Screen, Overlay, Darken, Lighten, Add (glow), Difference or Soft light;
  - **Locked**;
  - **Keep its transparency:** paint only where it's already drawn;
  - **Add a mask** then **Draw on the mask:** black hides the layer, white shows it again, and greys are in between. The eraser shows it again too. **Mask on** turns it off for a moment;
  - **Move up**, **Move down**;
  - **Turn into pixels**, for a shapes layer.
- A picture dropped on the window becomes a new layer, fitted to the drawing.

## Shapes

**Shape** (U) draws a **Line**, **Box** or **Ellipse** on a shapes layer (one is made when the chosen layer is a picture layer), in the colour and line width chosen, **Filled** if you like.

With **Move** on a shapes layer, drag a shape to move it, and Delete removes the one you chose. Right-click a shape to delete it.

## Map mode

Turn on **Map mode** in the top bar, or start a map with **New**.

**Map brushes** (with Brush): Coastline, River, Mountains, Hills, Forest and Road. Draw the line, and the shapes appear when you lift the pointer:

- **Coastline:** a natural, wandering shore through your line. **Water lines** add two fainter lines out to sea, on the left or right of the way you drew.
- **River:** a trickle where you start, widening to the brush's size where you end.
- **Mountains** and **Hills:** peaks or rounded hills along the line, the nearer ones in front, with their faces in the paper's colour so they hide what's behind.
- **Forest:** a band of trees (round and pointed) as wide as the brush.
- **Road:** a dashed line.

The same stroke always makes the same shapes, so undo and redo bring back exactly what you had.

**Label** (T): drag along the line the words should follow (a click makes a straight one), then type them. They read left to right however you drew the line. Choose the lettering (Cinzel, IM Fell English, EB Garamond, MedievalSharp, Uncial Antiqua, Crimson Text and Source Sans 3 come with Drawing, plus Georgia, Palatino Linotype, Constantia and Segoe UI from Windows), its **Size**, and a **Halo** in the paper's colour so it reads over the map. Labels go on a Labels layer and stay editable.

**Rose:** drag from a compass rose's centre outwards. **Scale:** drag along a scale bar, then type what it stands for (100 miles, 50 leagues, 3 days' ride).

## Writing Studio

Drawing uses the same library as Writing Studio, and Writing Studio shows what Drawing saves within a couple of seconds, even while it's open.

- **Pictures:** Open ▾ › A picture from Writing Studio's Artwork, or **Edit in NorthRay Drawing** on a picture in Writing Studio. Export ▾ › **Save to Writing Studio's Artwork** adds the drawing there as a picture, keeping its layers for next time.
  - A picture you change in Drawing is saved as a new picture. Chapters using the earlier one keep it until you choose the new one.
- **Maps:** Open ▾ › A place's map, or **Edit in NorthRay Drawing** (or **Draw one in NorthRay Drawing**) on a place's or realm's map in Writing Studio.
  - The map opens with its existing picture as a layer, or as a new parchment map.
  - **Pin** puts one of the world's places, people, groups or events on it; drag a pin to move it, and **Unpin** removes one.
  - Export ▾ › **Save to the place's map** saves the map and its pins to the place in the bible.
  - Pins aren't part of undo. Save to the place's map when they're where you want them.

## The timelapse

As you draw, Drawing keeps a small picture of the drawing at most once a second. The pictures are saved in the .nrdraw file. Export ▾ › **The timelapse as an animated GIF** plays them back, holding the finished drawing at the end.

## Keys

| Keys | Does |
|---|---|
| B, E, G, I, M, V, U, T | Brush, Eraser, Fill, Pick, Select, Move, Shape, Label |
| [ and ] | Brush smaller, larger |
| Ctrl+Z, Ctrl+Y (Ctrl+Shift+Z) | Undo, Redo |
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S, Ctrl+E | New, Open, Save, Save as, Export a PNG |
| Ctrl+A, Ctrl+D, Ctrl+Shift+I | Select all, nothing, invert |
| Delete | Clear what's selected (or the chosen shape) |
| Space + drag, wheel | Move around, zoom |
| Ctrl+0, Ctrl+1 | Fit, actual size |
| Esc | Stop a stroke (it's taken back) or select nothing |
