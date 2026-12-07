# NorthRay Conlang: manual

NorthRay Conlang is a workshop for the languages your stories speak. You choose a language's sounds, the shapes of its syllables and how it's written. Then you build its dictionary, make new words and names that follow its rules, set out its grammar tables, and evolve one language from another by sound changes.

**Status:** in development (0.1.4). Built and cross-compiled; **not yet run on Windows**. Its language logic (the sound chart, syllables, checking, spelling, pronunciations read from spellings, pronunciation guides, the generator, tables and sound changes) is tested on Linux. It comes with no recordings of the sounds yet: you can give any sound your own.

## Where the languages are kept

Conlang has no files of its own. Your languages live in your **Writing Studio library**, with the world they belong to, or with a book that has no world. That's where Writing Studio's Languages page and its spell checker find them.

- Conlang opens the library Writing Studio uses. If you keep more than one library, **Another library…** at the bottom of the left side opens a different one.
- Every change is saved into the library at once. Writing Studio picks it up within a couple of seconds, even while it's open: its spell checker learns new words straight away.
- Changes made in Writing Studio show up in Conlang the same way.
- In Writing Studio, a language's panel on the Languages page has **Open in NorthRay Conlang**, which opens it here.
- Ctrl+Z undoes your last changes.

## Bringing in a word list

A language made in Writing Studio may have words with spellings and no sounds. To give it sounds without retyping anything:

1. On **Sounds**, **Suggest sounds from the words…** lists the sounds its letters usually stand for ("th" as [θ], "ng" as [ŋ], "á" as a long [aː]), with how many words use each. Add them, then change any that are wrong on the chart. Each sound keeps the letters from the words as its spelling. When two letters suggest the same sound, the commoner spelling is kept.
2. On **Words**, **Fill in pronunciations…** reads each word with no pronunciation back into sounds by the first spelling system. Longer spellings are read first, so "sh" before "s". It lists any word with letters no sound is spelt with, and leaves those words as they are.

Nothing is flagged until a word has a pronunciation.

## The window

- **Left:** your worlds, and books without a world. Under the chosen one are its languages, each with its number of words. Use **+ New language**, **Rename…** and **Delete…** to manage them.
- **Middle:** five pages for the chosen language, also on Ctrl+1 to Ctrl+5: **Sounds**, **Words**, **Generator**, **Grammar** and **History**.
- **Right**, on Sounds and Words: the chosen sound or word in detail.

## Sounds

**The chart.** The page opens on a chart of the International Phonetic Alphabet:

- Consonants are set out by where they're made (across) and how (down). In each cell the voiceless sound comes first, then the voiced one.
- Vowels are set out from front to back and from close to open. In each cell the unrounded vowel comes first, then the rounded one.
- Click a sound to give the language it. Click it again to take it away. If taking it away would make words break the language's rules, Conlang lists them and asks first.
- Point at any sound to see its details on the right: its name, an English example ("like the s in sun"), and how pronunciation guides write it.
- **Add a sound not on the chart…** takes any sound with its marks, such as tʰ, aː or ŋʷ.
- **How common** (on the right): how often the generator uses a sound, from Rare to Very. Auto makes the sounds earlier in the language's list a little commoner.

**Listening.**

- **▶ Listen** plays a sound's recording.
- **● Record** records your own with the microphone. Click it to start and again to stop. A bar shows what the microphone hears; a recording with nothing in it isn't kept, and if there's no microphone or Windows blocks it (Settings > Privacy & security > Microphone), it says so.
- **Choose a recording…** uses a sound file instead (WAV, MP3, M4A or WMA, up to 8 MB).
- Your recordings are kept in the library with the language.
- **Words have their own recordings too.** Choose a word and its panel has Record, Choose a recording…, Play and Remove this recording. On Words, a ♪ marks a word with a recording, **▶ Play all** plays them one after another (**■ Stop** ends it) and **Next without a recording** jumps to the next word you haven't recorded. They go with the language in a .nrlang file (not CSV or Markdown) and in a world's ZIP.
- A set of openly licensed recordings of every sound is planned for a later version.

**Syllables.** These are the shapes a syllable can take:

- **C** is any of the language's consonants and **V** any of its vowels.
- Other capitals are classes of your own.
- Brackets mark parts that can be left out: **(C)V(C)** allows V, CV, VC and CVC.
- Words are checked against these shapes, and the generator follows them.
- **\*3** after a shape makes it three times as common in new words (**CV\*3**).
- Removing a shape asks first if words would then break the rules.

**Classes.** Groups of sounds named by a capital letter, such as **N = m n ŋ** for nasals. You can use them in syllable shapes, sound changes and runs the language doesn't allow.

**Stress.** Where words are stressed: not marked; on the first, second, second-to-last, third-to-last or last syllable; or **by weight**. By weight, the second-to-last syllable is stressed when it's heavy (it ends in a consonant, or has a long vowel or two vowels), and otherwise the third-to-last, as in Latin. A pronunciation can mark its own stress with **ˈ** before the stressed syllable.

**Spelling.** This sets how the language's sounds are written in the Latin alphabet:

- The first spelling system is how its words are spelt.
- Add others with **+ Spelling system…**, such as a reader-friendly one.
- Choose a sound to set its spelling in each system on the right. A sound with no spelling is written as it is.

**Pronunciation guides.** How the guides spell sounds for readers ("kah-LAH-ree").

- The first style uses the chart's own guide spellings.
- **+ Style…** adds one of your own. With it chosen, a sound's **In the guides** on the right changes how that style spells it. For example, readers who don't sound an r after a vowel may need "ar" written differently.
- The chosen style is used for every guide in Conlang.

**Not allowed.** Runs of sounds the language's words never have, written as sounds and class letters, such as **VV** (two vowels together) or **ŋk**. Words with one get a red dot, and the generator never makes one.

## Words

The dictionary has a row for each word: the word, its pronunciation, a guide to saying it ("kah-LAH-ree", with the stressed syllable in capitals), its meaning and its part of speech.

- **Search** (Ctrl+F): type to find words by the word, its meaning, its pronunciation or its part of speech. You can look up both ways, from the language or from English. Esc clears it.
- **+ New word** (Ctrl+N): type the pronunciation in the IPA, and the spelling is made from it by the language's first spelling system. If the language has no sounds yet, type the word as it's written instead.
- **A red dot** marks a word that breaks the language's own rules: a sound it doesn't have, a syllable its shapes don't allow, or a run of sounds it doesn't allow. The word's details say what's wrong.
- **Fill in pronunciations…** appears when some words have only a spelling (see Bringing in a word list).
- **Parts of speech** are free text, the same field as "Part of speech" in Writing Studio's word lists. A table is for the words whose part of speech matches its own, ignoring capitals.
- **On the right**, for the chosen word:
  - **Edit…** each part. Changing the pronunciation changes the spelling too, unless the spelling was set by hand.
  - Its spelling in each other system.
  - Its forms in every table for its part of speech. Click a form to give this word an irregular one; forms set by hand are marked *.
  - Where it came from, if it was made by sound changes.

## Generator

The generator makes words, or names for people and places, from the language's sounds and syllable shapes. Ctrl+G makes more.

- Choose:
  - how many syllables;
  - whether a word starts or ends with a vowel or a consonant;
  - whether they're shown as words or as capitalised names;
  - **Not one sound away from a word it has**, which leaves out words that differ from one in the dictionary by a single sound (kala when there's kara).
- Words already in the dictionary aren't offered, nor any with a run of sounds the language doesn't allow. Sounds and shapes come up as often as their weights say (see Sounds).
- **Add…** puts one in the dictionary with a meaning (a name is added as a "name"). **Copy** copies it.
- If nothing can be made, it says why: the language needs consonants and vowels, or the choices allow no words.

## Grammar

Inflection tables, such as noun cases or verb tenses. You set each form once as a pattern, and every word of that part of speech gets its forms.

- **+ New table…** asks for its name, the part of speech it's for, its rows (such as cases or persons) and its columns (such as singular and plural).
- Click a cell to set its pattern:
  - **~ar** adds an ending;
  - **ve~** adds a beginning;
  - **a>~e** takes a final *a* off first, then adds *e*;
  - **V: ~n | ~en** chooses by whether the word ends in a vowel: *~n* if it does, *~en* if not;
  - a word with no ~ is a form of its own, for a form that has nothing to do with the word;
  - **{i>a}~** changes the word's last *i* to *a* (sing, sang), and can come with an ending: **{i>u}~ed**;
  - **<um>~** puts *um* inside the word, before its first vowel (kala, kumala); **<um>@2~** puts it after the first two letters;
  - **@~** doubles the first syllable (kala, kakala), **~~** doubles the whole word, and **~-~** doubles it with a hyphen;
  - a **harmony letter** in an ending, such as the A in **~lAr**, takes the vowel that matches the word (below);
  - an empty cell is the word as it is.
- **Vowel harmony:** set the groups of vowels as written (**a o u / e i y**) and the harmony letters (**A = a e**, one vowel for each group in order). An ending's harmony letter then follows the group of the word's last vowel: kalo-lar, kesi-ler.
- Each cell shows its pattern and the form it gives. The form shown is for the first word of that part of speech, or any word you choose with **Another word…**.
- **Rows…**, **Columns…**, **Words…** (its part of speech), **Rename…** and **Delete** change the table.
- A word's irregular forms are set on Words.

## History

Evolve this language from an older one.

1. **Comes from:** choose the older language, from the same world or book.
2. **Changes:** list the sound changes, applied in order.
   - **p > f / V_V**: p becomes f between vowels.
   - **p t k > b d g / V_V**: each becomes the one in the same place.
   - **e > Ø / _#**: a final e is lost (Ø is nothing).
   - **s > h / #_**: s becomes h at the start of a word (# is a word's edge).
   - C, V and your classes stand for sounds.
   - **stressed** or **unstressed** at the end limits a change to sounds in (or out of) the stressed syllable: **V > Ø / _# unstressed** loses a final vowel only when it isn't stressed. A word of one syllable counts as stressed.
   - Letters swap sounds round: **sk > ks**, or **VC > CV / _#** (pakat becomes pakta).
   - A change that can't be read is shown in red with the reason.
   - **↑** moves a change earlier.
   - **Try…** runs one change on a word you type. **Try a word through them all…** shows every step for one word. Type its sounds in the IPA, or a word of the older language as it's spelt.
3. **Its words, changed:** every word of the older language is shown as it comes out, with each step.
4. **Make this language's words from them…** puts them in this language's dictionary, each with its history. Doing it again first lists what's new, what changes, what's removed (its older word has gone) and what's kept.
   - Words you've changed since they were made (their spelling, pronunciation, meaning, part of speech, notes or forms) are kept as they are.
   - Words you added yourself always stay.
   - Words made by Conlang 0.1.0 have no record of how they were made. They're kept unless the changes give them exactly as they are.

## Deleting and undoing

- **Delete…** on the left removes a language: its words, tables, sound changes and the choice of recordings. Writing Studio's spell checker stops knowing its words.
- Ctrl+Z brings it back with everything, recordings included. Recordings are kept in the library's file store, which deleting a language doesn't touch.
- Undo covers your last 100 changes in this session.

## Keys

| Keys | Does |
|---|---|
| Ctrl+1 … Ctrl+5 | Sounds, Words, Generator, Grammar, History |
| Ctrl+N | New word (on Words), else new language |
| Ctrl+F | Find a word |
| Ctrl+G | Make words in the Generator |
| Ctrl+Z | Undo |
| Esc | Clear the search |
