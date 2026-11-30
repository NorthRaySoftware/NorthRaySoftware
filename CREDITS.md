# Credits

**Developed by the NorthRay Software project.** (The name is set in one place, `shared/metadata/brand/identity.json`, and can change before release.)

NorthRay Software is a project identity, not a company or a team: credits never list invented people, staff or history.

## Third-party software

- JSON for Modern C++ by Niels Lohmann, MIT licence (`libs/third_party/nlohmann/LICENSE.MIT`)
- Microsoft Edge WebView2 SDK 1.0.961.33 (WebView2Loader.dll and interface definitions), Microsoft Corporation, BSD 3-Clause (`apps/studio/licenses/WebView2-LICENSE.txt`).
- SQLite 3.54.1, public domain (`libs/third_party/sqlite3`), used by the Writing & Publishing Studio
- NSIS (installers), zlib licence; the installers include NSIS's own runtime code
- Astro (website build), MIT licence

## Writing Studio (0.5.0)

- **ProseMirror** (MIT): the manuscript editor, bundled into `apps/studio/web/editor.js`. Licence: `apps/studio/licenses/ProseMirror-LICENSE.txt`.
- **re2js** (MIT, 2.9.0): runs writers' own style-hint patterns in linear time (a JavaScript port of RE2), bundled into `apps/studio/web/editor.js`. Licence: `apps/studio/licenses/re2js-LICENSE.txt`. The style-hint word lists were written for NorthRay; none are copied from other tools.
- **nspell** (MIT, 2.1.5): the Writing Studio's spell checker, bundled into `apps/studio/web/editor.js`. Licence: `apps/studio/licenses/nspell-LICENSE.txt`.
- **Typing sounds** (0.132): Keyboard Soundpack #1 by unicaegames (CC0); key presses by eklee, cut by qubodup (CC BY 3.0); "Mechanical keyboard sound" by looneybits (CC BY 3.0); "Typewriter sounds" by Cassie-OrbitGames (CC0); all from OpenGameArt. Details: `apps/studio/licenses/typing-sounds.txt`.
- **English Speller Database (ESDB, formerly SCOWL)** (MIT-like; affix files from the SCOWL Hunspell dictionaries 2020.12.07): British (-ise and -ize) and American English word lists at size 70 in `apps/studio/web/dict/`, built by `tools/build-dictionaries.py` with NorthRay's own lists from `tools/dict-extra/`. Licences: `apps/studio/licenses/dictionary-en-GB-LICENSE.txt`, `dictionary-en-US-LICENSE.txt`.
- **Courier Prime** (SIL Open Font License 1.1, Quote-Unquote Apps): the Writing Studio's comic script typeface. `apps/studio/fonts/courier-prime/` (licence: `OFL.txt` there).
- **Noto Sans Symbols 2, Noto Sans Symbols and Noto Emoji** (SIL Open Font License 1.1, Google): fallback fonts the Writing Studio's typesetter uses for symbols the book font doesn't have. `apps/studio/fonts/symbols/` (licence: `OFL.txt` there).
- **WordNet 3.1** (Princeton University, WordNet licence; files from wordnet-db 3.1.14, MIT packaging): the Writing Studio's thesaurus, boiled down by `tools/build-thesaurus.mjs` into `apps/studio/web/dict/thesaurus.json`. WordNet 3.0 Copyright 2006 by Princeton University. All rights reserved. Licence: `apps/studio/licenses/WordNet.txt`.
- **Clipper2** 2.0.1 by Angus Johnson (Boost Software License 1.0): joining, cutting and outlining shapes in NorthRay Glyph (glyphcore, also linked by Writing Studio and Capture). `libs/third_party/clipper2/LICENSE`, shipped as `licenses/Clipper2-LICENSE.txt`.
- **miniz** (MIT): reading EPUB (ZIP) files. `libs/third_party/miniz/LICENSE`.
- **QR Code generator library** by Project Nayuki (MIT): QR codes in NorthRay Capture's overlay designs. `libs/third_party/qrcodegen/LICENSE`.
- **PDFium** (BSD-3-Clause / Apache-2.0) and the libraries it bundles: PDF import. Windows build from bblanchon/pdfium-binaries. `apps/studio/licenses/PDFium/`.
- **Microsoft Edge WebView2** loader (BSD-style licence from Microsoft): hosts the editor. `apps/studio/licenses/WebView2-LICENSE.txt`.

## Writing Studio typesetting (0.9.0)

- **HarfBuzz** 10.1.0 (Old MIT licence): text shaping. `libs/third_party/harfbuzz/COPYING`, shipped as `licenses/HarfBuzz/`.
- **FreeType** 2.13.3 (FreeType Licence, BSD-style with credit): font outlines and the preview's rasteriser. Portions of this software are copyright © The FreeType Project (www.freetype.org). All rights reserved. `libs/third_party/freetype/FTL.TXT`, shipped as `licenses/FreeType/`.
- **stb_image** 2.32 and **stb_image_write** 1.18 by Sean Barrett (public domain / MIT): decoding pictures for typeset pages and PDFs, and writing the cropped pictures in EPUBs; in NorthRay Glyph (0.2), reading scans to trace and writing PNG exports. `libs/third_party/stb/LICENSE`.
- **Hyphenation patterns** from hyph-utf8: British English (Dominik Wujastyk, Graham Toal; MIT) and US English (Gerard D.C. Kuiken; free to copy with notice). `apps/studio/hyphenation/*.LICENCE.txt`. The hyphenation algorithm (Liang's) is our own code.
- **Fonts** (SIL Open Font License 1.1): Crimson Text (The Crimson Text Project Authors) and Gentium Book Plus (SIL International; reserved font names "Gentium" and "SIL"). Licences in `apps/studio/fonts/*/OFL.txt`. The Open Font License allows embedding these fonts in the PDFs the Studio exports.

## NorthRay Conlang (0.1.0)

- Uses the same components as Writing Studio's core (studiocore): SQLite, JSON for Modern C++, FreeType, HarfBuzz, stb and miniz. Their licences ship in `licenses/` beside the app.
- The IPA chart's descriptions, examples and pronunciation-guide spellings were written for NorthRay.
- No sound recordings are bundled yet. When the openly licensed set is added, each recording will be credited here with its author and licence.

## NorthRay Drawing (0.1.0)

- Uses studiocore's and drawcore's components: FreeType (FreeType Licence) for lettering, stb_image and stb_image_write (public domain / MIT), miniz (MIT), JSON for Modern C++ (MIT) and SQLite (public domain). Their licences ship in `licenses/` beside the app.
- Lettering fonts, shipped in `fonts\` with their licences (SIL Open Font License 1.1): Cinzel, IM Fell English, EB Garamond, MedievalSharp, Uncial Antiqua, Crimson Text and Source Sans 3. These are the same files as Writing Studio's (`apps/studio/fonts/`).
- The brushes, map brushes, compass rose and scale bar are drawn in code for NorthRay. No generative AI is used anywhere in it.

## NorthRay Capture: free music for streams (0.25.0 to 0.28.0)

Downloaded inside Capture from NorthRay's website, not bundled with the installer. Re-encoded to 128 kbps MP3 with their credits written into each file's tags. Each track's source page is in the collection's catalogue (`music.json`).

- **Holizna**, released into the public domain (CC0 1.0), from OpenGameArt.org's collections (Lo-Fi and Chill, Funk, Chill Beats, Happy Lo-Fi, Sad Lo-Fi, Relaxing Instrumentals, Chillout Instrumentals, Quiet Village, Retro Wave, Happy Chiptunes, Chill Chiptunes, Adventure Chiptunes, Gamer Beats, Haunted Mansion, Caves, Sci-Fi): First Snow, Laundry On The Wire, Everything You Ever Dreamed, Keeping Cool, Snow Drift, Windows Down, 2 Hour Delay, Eat, Sleep, Breath, Make Money, Make Funk, City In The Rearview, Families, Autumn, Dream Pop, Night Driving, Dreams, Poor, But Happy, Blue Skies, Puppy Love, New Shoes, Quiet Village 1, Quiet Village 2, Quiet Village 3, Quiet Village 4, Night Life, Day Dreams, Fires Uptown, Drama, Winter Blues, Fire Place, Small Towns Smaller Lives, Opinions, Clouds, Happy, but a little off, Dancing, Day Jobs, Sunny Afternoon, NPC Theme, Pixel Party, Scroller, Asteroids, Level 2, Space Castle, Rising Hero, Final Level, Legends, Floor 1, Floor 2, Floor 3, Cave 1, Cave 2, Cave 3, Somethings Out There, An Ocean in Outer Space, Sky Fish. No credit is required; we credit him anyway.
- **Kevin MacLeod (incompetech.com)**, licensed under Creative Commons: By Attribution 4.0 (https://creativecommons.org/licenses/by/4.0/): Night on the Docks - Sax, Easy Lemon, Wallpaper, Airport Lounge, Lobby Time, Local Forecast - Elevator, Fluffing a Duck, Monkeys Spinning Monkeys, Sneaky Snitch, Carefree, Investigations, Inspired, Pixelland, Itty Bitty 8 Bit, Volatile Reaction, Cyborg Ninja, Hyperfun, Run Amok, Gymnopedie No. 1, Gymnopedie No. 2, Gymnopedie No. 3, Prelude in C (BWV 846), Canon in D Major, Cello Suite #1 in G - Prelude, Hall of the Mountain King, Danse Macabre, Aquarium, Brandenburg Concerto No. 4 in G, Movement I (Allegro), BWV 1049, Morning, Evening, Meditation Impromptu 01, Meditation Impromptu 02, Dreamer, Clean Soul, Northern Glade, Bathed in the Light, The Britons, Village Consort, Midnight Tale, Thatched Villagers, Angevin, Folk Round, Master of the Feast, Teller of the Tales, Celtic Impulse, Suonatore di Liuto, Heroic Age, Five Armies, Crusade, Rite of Passage, At Launch, Reign, Americana, Adventures in Adventureland, Spellbound, Lightless Dawn, Gathering Darkness, Night Vigil, Dark Fog, Hidden Agenda, Night in Venice, Study And Relax, Vibing Over Venus, Sheep May Safely Graze - BWV 208, Divertimento K131, Egmont Overture Finale, Dance of the Sugar Plum Fairy, Habanera, String Impromptu Number 1, Canon in D for Two Harps, Waltz (Tschikovsky Op. 40), The Entertainer, Maple Leaf Rag, Ascending the Vale, Almost Bliss, Late Night Radio, Mana Two - Part 1, Equatorial Complex, Floating Cities, Lasting Hope, Frozen Star, Happy Bee, Fun in a Bottle, Life of Riley, Merry Go, Pamgaea, Quirky Dog, Funkorama, Groove Grove, Bossa Antigua, Hep Cats, Smooth Lovin, Space Jazz, Off to Osaka, Funky Chunk, Cool Vibes, Backbay Lounge, Galway, Minstrel Guild, Danse Morialta, Pippin the Hunchback, Sardana, Skye Cuillin, Enchanted Valley, Moonlight Hall, Lord of the Land, Frost Waltz, Sovereign, Clash Defiant, Impact Prelude, Exhilarate, Ossuary 6 - Air, Final Count, Big Rock, The Descent, Thunder Dreams, Crossing the Chasm, Eternal Terminal, Unholy Knight, Vanishing, Ghost Story, Echoes of Time v2, Darkest Child, Private Reflection.
