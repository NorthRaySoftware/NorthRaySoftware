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

## 0.1.4: the microphone (suite 0.250.0, 7 Dec 2026)

MCI's recorder is replaced by `cjui::MicRecorder` (`libs/cjui/mic.hpp`, waveIn on a thread: 44.1 to 11 kHz mono 16-bit, 100 ms buffers, level and peak, WAV bytes out; errors worded by `micErrorText`). A recording whose peak is under 1% isn't kept. Playback: `mciOpenSound` lets MCI choose the device by file type and falls back to DirectShow, and says Windows' reason on failure; the temp copy is one file per recording (the old fixed name was copied over while still open, so a second word could play the first's sound). Not run on Windows.

## 0.1.3: Play all and Next without a recording (suite 0.249.0, 7 Dec 2026)

`playAllWords` queues the words with recordings (those the search shows) and a 150 ms timer (`kPlayTimer`) starts the next once MCI's `status nrplay mode` isn't `playing`. `nextWithoutRecording` selects the next unrecorded word and scrolls to its row. A ♪ is drawn at the right of a row with a recording. Not run on Windows.

## 0.1.2: recordings of words (suite 0.248.0, 7 Dec 2026)

`Word::recording` ("<blob>.<ext>", as a sound's) is saved with the word; `Word::recordingData` (extension and bytes) exists only in .nrlang files, where each word object carries `recordingData` next to the language's sound recordings. The window's Record, Choose and Play take a key: a sound's IPA, or `#<index>` for the word at that place in the list (`recordingOf`/`setRecordingOf`). Writing Studio's word panel does the same (`StudioApp::recordWord` and friends). The world ZIP needed nothing: `Library::worldFiles` collects every blob named in the world's settings. Updating a word from a file that has no recording keeps its recording. Tested in `testWordRecordings158`; Record and Play use MCI and **haven't run on Windows**.

## 0.1.1: the director's feedback on 0.1 (suite 0.193.0, 29 Nov 2026)

The director's eight points from "NorthRay Conlang: feedback on 0.1.0", all in one release, as he chose.

1. **Bringing in word lists.**
   - `phono::suggestSounds`: the sounds a word list's letters usually stand for, from a table of letters and pairs of letters (th, ng, á...), with how many words use each.
   - `phono::unspell`: reads a word back into sounds by a spelling system, longest spellings first, and lists the letters it can't read.
   - `phono::brokenWords` with `ConlangWindow::editChecked`: before taking away a sound, a shape or a class member, or banning a run, the window lists the words the change would newly break and asks.
2. **Making words again keeps hand edits.**
   - `Word::made` records each made word as it was made (`madeKey`: spelling, pronunciation, meaning, part, notes, forms). `editedSinceMade` compares it.
   - `phono::planDerive` keeps edited words and the writer's own, updates the rest, adds new ones, and removes those whose older word has gone. It returns the lists for the question.
   - Words from 0.1.0 have no record, so they're kept unless the changes give them exactly as they are.
3. **Stress:** `antepenult`, and `weight` (the penult if `phono::heavy`, else the antepenult).
4. **Inflection patterns** (`applyOne`, before the 0.1 forms are read):
   - `{x>y}` changes the last x;
   - `<um>` and `<um>@n` add an infix;
   - `@~`, `~~` and `~-~` double;
   - harmony letters (`Language::harmony` groups, `harmonyLetters`) follow the group of the word's last vowel.
5. **The generator:**
   - `Phoneme::weight` (1–9; 0 is the old fall-off, now scaled from 5);
   - shape weights written `CV*3` (`weightedShapes`; `expandShapes` ignores the `*3`);
   - `Language::banned` runs (`bannedAt`, also reported by `check`);
   - `GenOptions::avoidSimilar`: no word one sound away (an edit distance over sounds) from one with a pronunciation.
6. **Guide styles:** `Language::guides` (names), `guide` (the chosen one) and `Phoneme::guides` (a sound's spelling per style; empty means the chart's). `respell(lang, ipa, style = -1)`.
7. **Sound changes:**
   - `stressed` or `unstressed` in a rule sets `Rule::stress`. `applyChanges` carries a stressed flag per sound through each rule, from the older language's syllables; a single syllable counts as stressed.
   - Class letters in a replacement run stand for the sounds they matched, so `VC > CV` swaps them.
   - The window's **Try…** runs one change, or all of them, on a word.
8. **Docs:** this manual covers deleting and undoing, recordings and parts of speech. The Writing Studio user guide mentions Open in NorthRay Conlang.

Tested: `testConlang011` (studiocore 2,949 checks). Not run on Windows.
