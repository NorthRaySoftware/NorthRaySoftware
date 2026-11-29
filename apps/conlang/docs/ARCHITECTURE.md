# NorthRay Conlang: architecture

Developed by the NorthRay Software project. Started 29 November 2026 (suite 0.192.0, Conlang 0.1.0).

## Decisions (the director, 29 Nov 2026)

1. **Stars first.** 0.1 brings the sound inventory, syllable rules, romanisation, pronunciation guides, the generator, inflection tables, sound changes and syncing with Writing Studio. The rest of the 20-point list follows in 0.2 and 0.3 (see `docs/project/Roadmap_and_Outstanding_Work.md`, section 8).
2. **Languages stay in the Writing Studio library.** Conlang opens the same library; it has no files of its own, and there is no import or export between the two apps.
3. **Audio:** openly licensed recordings, with the option to use your own. CC BY-SA is allowed for audio recordings only, credited. The recordings aren't bundled yet: their source (Wikimedia Commons) is blocked in the build environment until the director allows `upload.wikimedia.org` and `commons.wikimedia.org`. Each recording's licence will be checked and credited when it is added.

## Shape

```
libs/studiocore              portable C++, tested on Linux (test testConlang01)
  studio/conlang.hpp/.cpp    Language and Word (the stored JSON, shared with Writing Studio since 0.36); 0.1 adds
                             consonants and vowels (Phoneme: ipa, spelling per system), systems, classes, shapes, stress,
                             paradigms (Paradigm: id, name, part, rows, cols, cells), parent, changes, recordings,
                             and on Word: forms (irregular), from and history
  studio/phono.hpp/.cpp      the IPA chart (96 sounds with names, places, manners, plain-English examples and guide
                             spellings), segment, syllables, expandShapes, classSounds, check, spell, respell, generate,
                             inflect and table, parseRule, applyChanges and derive
apps/conlang                 the Windows app (cjui, Win32 + Direct2D)
  main.cpp                   one copy; a second launch passes its command line (WM_COPYDATA "NRC1") and quits
  conlang_window             the side (worlds, books, languages), the five pages and the details panel
```

## Storage

- The languages of a world are the library setting `conlangs:world:<id>`, and those of a book without a world are `conlangs:book:<id>`. This is the same JSON array Writing Studio's Languages page reads and writes.
- Fields one app doesn't show are kept by the other, because both use `studio::conlang::fromJson` / `toJson`.
- **Every edit reads the setting fresh, changes it, and writes it back straight away** (`ConlangWindow::editAll`). An edit never overwrites a change Writing Studio made in the meantime.
- Undo keeps the text before each edit (up to 100).
- What Conlang shows is parsed again whenever the stored text changes (`langs()`, cached by the raw text). Settings are read straight from SQLite (WAL), so Writing Studio's writes show within one frame.
- `Library::reload()` runs every 30 s and when the window is activated, to pick up worlds and books added in Writing Studio.
- The library is opened with `Library::open(folder, result, /*backup=*/false)`, so Conlang never rotates Writing Studio's backups.
- If there is no `library.db`, Conlang says so rather than making one.
- **Recordings** are library blobs (`storeBlob`, SHA-256). A language's `recordings` maps an IPA sound to `"<hash>.<ext>"`.
  - To play one, Conlang copies the blob to `%TEMP%\NorthRay Conlang\play.<ext>` and opens it with MCI (`type mpegvideo`, which handles WAV, MP3, M4A and WMA).
  - Recording uses MCI `waveaudio`: 16-bit mono at 22,050 Hz, saved as WAV.
  - Bundled recordings are planned as `sounds\<name_with_underscores>.mp3|.wav` beside the executable. `playSound` already looks there.

## Writing Studio's side (0.114)

- `StudioApp::refreshConlangs()` runs on the 2-second tick. When the writing book's languages change in storage, it sends the editor its view again, so the spell checker knows the new words, and redraws the window.
- `sendView()` records the text it sent (`sentConlangs_`), so a change Writing Studio made itself isn't sent twice.
- **Open in NorthRay Conlang** on a language's panel runs `NorthRayConlang.exe --library "<folder>" --open <setting key> <language id>`. Conlang is found through the Launcher's install record, like Glyph. The trailing slashes are trimmed from the folder, because `\"` would be read as an escaped quote.

## The pages

- **Sounds:**
  - The consonant chart (places × manners, voiceless then voiced) and the vowel chart (front, central and back × heights, unrounded then rounded). Clicking a sound toggles it in `consonants`/`vowels`; pointing at one selects it for the details panel.
  - Below the charts: sounds off the chart, syllable shapes, classes (one capital letter other than C and V), stress (`""`, `first`, `second`, `penult` or `last`) and spelling systems. Removing a system also removes its column from every sound's spellings.
- **Words:**
  - A self-drawn search box (WM_CHAR, as in Glyph) matching the word, meaning or pronunciation anywhere, or the part of speech from its start.
  - Rows show the spelling, `/ipa/`, `respell` and the meaning. A red dot means `check` found problems.
  - A word is identified for edits by its spelling and meaning, not its index, because Writing Studio may reorder the list (it sorts words when it saves).
  - Changing the pronunciation re-spells the word when its spelling was the generated one.
- **Generator:** `phono::generate` with 24 results and the seed increasing per run. Names are capitalised for display and stored with the part of speech "name".
- **Grammar:**
  - Cells are keyed `"<row>|<col>"` with patterns `~suffix`, `prefix~`, `x>~y`, `V: a | b` or a whole form.
  - The sample is the chosen word, else the first word of the part, else "kala".
  - Irregular forms are on the word, keyed `"<paradigm id>|<row>|<col>"`.
- **History:**
  - `parent` names another language in the same scope. Rules are parsed with the parent's classes plus this language's own.
  - `derive` runs every parent word through the changes and keeps each step in `history`.
  - **Make this language's words** replaces the words with a `from` and keeps the rest.

## Testing

- `testConlang01` in `libs/studiocore` covers the JSON round trip, segmenting, syllables, checking, spelling, the pronunciation guide, the generator (sound and shape rules, edges, avoiding existing words), inflection patterns and tables, rule parsing, sound changes and `derive`. studiocore passes 2,907 checks.
- The app is cross-compiled with MinGW. **It has not been run on Windows**, and Wine crashes on start for every NorthRay app.
- Still to check on a real PC:
  - recording and playback through MCI;
  - two apps editing the same library at once;
  - Open in NorthRay Conlang from Writing Studio.
