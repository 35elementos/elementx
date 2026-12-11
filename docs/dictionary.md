# Dictionary

Look up words and phrases while reading an EPUB using an offline StarDict dictionary stored on the SD card.

## Supported Format

The reader supports **StarDict** dictionaries. When searching for dictionaries online, look for "StarDict format" or files with `.dict`, `.idx`, and `.ifo` extensions.

A dictionary folder must contain:

- `.idx` — word index (required, **must be uncompressed** — a `.idx.gz` will not work; decompress it on your computer with `gzip -d` first)
- `.dict` or `.dict.dz` — definition data (`.dict.dz` is supported as-is; entries are decompressed on the fly during lookup)
- `.syn` — synonym index (optional; maps alternate spellings and irregular forms to their headword)
- `.ifo` — metadata (optional)

Not supported: dictionaries with 64-bit index offsets (`idxoffsetbits=64` in the `.ifo` — rare, and rejected with an error).

> [!NOTE]  
> If you use .dict.dz and Crosspoint failed to load your dictionary with error message "Not enough memory", try unzipping it.

## Setting Up a Dictionary

1. Copy your dictionary folder(s) to `/dictionaries/` on the SD card — one dictionary per folder, e.g. `/dictionaries/webster/webster.idx` + `webster.dict.dz`. A hidden `/.dictionaries/` folder (dot-prefixed) works the same way, for keeping it out of the file browser.
2. Open **Settings → Reader → Dictionary** on the device.
3. Select a dictionary from the list, or **None** to disable lookups.

The Dictionary setting only appears when at least one usable dictionary folder exists. Folders containing more than one dictionary (multiple `.idx` stems) are skipped as ambiguous.

### Portuguese dictionary

Any StarDict dictionary works, including Portuguese ones. For a Portuguese–Portuguese dictionary, download the Portuguese Wiktionary StarDict from the [reader-dict](https://www.reader-dict.com) project (see [Where to find dictionaries](#where-to-find-dictionaries)), extract it to a folder such as `/dictionaries/portugues/` on the SD card, and select it in **Settings → Reader → Dictionary**. The lookup understands Portuguese word forms: plurals whose singular changes the ending (*corações* → *coração*, *papéis* → *papel*) and regular verb forms (*falando*, *falou*, *falamos* → *falar*) are retried automatically when the exact form is not an entry. Irregular verbs (*disse*, *estava*, *foram*) have no recoverable stem and rely on the dictionary's own synonym index when it lists them. Any part of speech shown is part of the dictionary entry's own definition text; ElementX does not add a separate part-of-speech label.

## Vocabulary

Every successful lookup is saved to the vocabulary history, `/Vocabulary.txt` at the root of the SD card (one JSON record per word, with the word, headword, definition, book, chapter and page), while **Settings → Reader → Save Vocabulary Lookups** is on. ElementX keeps it on by default; turn it off to stop recording. A failed save never blocks the definition from opening. Words followed inside a definition are recorded too, with the book context of the lookup that opened it. Looking up the same word again adds another history entry; the list shows the newest entries first.

- **Review:** open **Settings → Reader → Vocabulary**. Words are listed newest first with the book and page they came from. Tap a word to reopen its stored definition.
- **Export:** long-press any word and choose **Export as Markdown** (writes `/Vocabulary.md`, one section per word) or **Export for Anki (TSV)** (writes `/Vocabulary-anki.txt`, one `word<TAB>definition` row per card, ready to import into Anki as a text file).
- The `/Vocabulary.txt` file itself can also be copied off the SD card; each line is a self-contained JSON object.

## Looking Up Words and Phrases

Two ways to start a lookup while reading:

- Open the reader menu (**Confirm**) and choose **Look Up**.
- Or set **Settings → Controls → Long-press Menu** to "Dictionary", then hold **Confirm** (~0.4s) on the reading page.

### Selecting Text

**On button-driven devices:**

1. A selection cursor appears on a word. Use **Left/Right** to navigate between words in reading order, and the side **Up/Down** buttons to jump between lines or flip across nearby pages.
2. Press **Confirm** (**Select**) to anchor the start of the selection.
3. Use **Left/Right** or **Up/Down** to extend the highlighted selection across words, lines, or pages.
4. Press **Confirm** again to open the selection card, which shows a preview of the passage and its word count, then choose **Look Up** (dictionary), **Highlight passage**, **Copy**, or **Bookmark**. Press **Back** to close the card and keep adjusting the selection, or to cancel and return to reading.

**On touchscreen devices:**

- Long-press a word, then drag across the text — or drag the selection handles — to choose the first and last word. When you lift your finger, a card opens with a preview of the passage and its word count: choose **Look Up**, **Highlight passage**, **Copy**, or **Bookmark**. To keep adjusting, close the card and drag the handles again. A single word also offers **Select passage from here**, which returns to the selection so you can stretch it by touch.

**Copy** saves the passage to `/Clipboard.txt` on the SD card, replacing the previous copy; pull it off over USB.

On the very first lookup with a dictionary (and again whenever the `.idx` or `.syn` source file changes), the reader shows *"Indexing dictionary…"* while it builds small sidecar files next to them — a `.qidx` for the word index, and a `.sidx` when a `.syn` synonym file is present. Each sidecar is rebuilt independently, only when its own source changes. This takes a few seconds for large dictionaries and makes all subsequent lookups fast. The sidecars can be deleted safely at any time — they will simply be rebuilt.

### How Lookup Works

1. **Direct match** — the word or phrase is searched as-is (case-insensitive) in the dictionary index. Leading and trailing punctuation and whitespace are stripped automatically. Multi-word phrases match dictionary entries containing spaces (such as idioms, phrasal verbs, or compound terms). An index may list the same headword more than once (one entry per part of speech, for example); every entry it lists is shown, each labelled with its headword.
2. **Synonyms** — on a miss, if the dictionary ships a `.syn` file, alternate spellings and irregular forms recorded there are resolved to their headword (e.g. `oxen` → `ox`, `colour` → `color`). All the headwords a synonym points at are shown. This step is skipped if the `.sidx` sidecar could not be built (e.g. transient low memory during indexing); the dictionary otherwise stays usable, and the build is retried the next time it is opened.
3. **Stemming** — still no match: common English word forms are retried automatically: possessives and plurals (`dogs` → `dog`, `stories` → `story`) and verb endings (`walked` → `walk`, `running` → `run`, `making` → `make`).
4. **Not found** — a short popup appears. Touchscreen devices return to reading; buttons-only devices return to word selection.

## The Definition Screen

When a word is found, the definition screen shows the matched headword at the top and the definition text below, with a page counter for long definitions. A word that maps to several definitions shows them one after another, each labelled with its headword. Definitions that exceed the remaining size limit are skipped, and later definitions are still considered. If no labelled definition fits, the first definition is shown alone without an extra label.

When a lookup starts while reading, the definition opens as a card over the reading page instead of a full screen: the headword sits at the top (with a page counter for long definitions), the definition paginates inside the card, and the footer offers **Highlight passage**, **View all**, and **Close**. **Highlight passage** highlights the passage the lookup came from and returns to reading. **View all** opens the same definition as a full screen — the fallback for long definitions — keeping the page. Tapping outside the card closes it and returns to reading; pressing **Back** returns to the previous definition, or closes the card and returns to reading at the first one. A long press on a word inside the card looks that word up, keeping the card open, and the vocabulary is recorded the same way as for a full-screen lookup.

HTML dictionaries (`sametypesequence=h`) and XDXF dictionaries (`sametypesequence=x`) use the EPUB text-layout engine for supported formatting such as headings, bold, italics, lists, and line breaks. Unrecognized tags keep their text without special formatting. Images and CSS styling are ignored. Definitions that are too large or cannot be parsed or laid out within the available memory fall back to plain text.

A readable `.ifo` file with a missing or empty `sametypesequence` enables the type stored in each entry field. HTML (`h`) and XDXF (`x`) fields use the same formatting support. Text fields are shown as text; binary fields, such as images and sounds, are skipped. Missing, empty, or unreadable `.ifo` files retain plain-text handling.

Inline entries with only empty or binary fields are skipped. If all matching entries are empty, the lookup reports no match.

Definitions are drawn in your reading font. Dictionaries may use IPA symbols (e.g. `ˈ ː ɹ ɪ ʊ`…) as pronunciation guide, which built-in reader fonts do not include. The pronunciation line at the start of each entry is hidden when the reading font cannot render its symbols, so it never shows as `�`; IPA symbols elsewhere in a definition can still show as `�`. To see them, install an [SD card font](./sd-card-fonts.md) that covers IPA and select it as the reading font.

- **Left/Right** or side **Up/Down** — previous / next page
- **Confirm** — select words or a phrase inside the definition, then choose **Look Up**
- **Confirm on the popup card** — highlight the passage the lookup came from and return to reading
- **Long press on text** — select the touched word on touchscreen devices when touch reader controls are enabled
- **Back during selection** — cancel selection
- **Back while reading a definition** — return to the previous definition. At the first definition, touchscreen devices return to reading; buttons-only devices return to book word selection
- **Long Back while reading a definition** — hold **Back** for at least one second, then release to close all definitions and return directly to reading
- **Long press the header Back arrow** — close all definitions and return directly to reading on touchscreen devices, even when touch reader controls are disabled

During definition word selection, press **Back** to cancel selection first, then hold **Back** or long-press the header Back arrow to leave the lookup chain.

Nested lookups use the same dictionary. Both formatted and plain-text definitions support selection.
Returning to a previous definition restores its page and remembers its selection for the next press of **Confirm**.

The reader keeps up to 16 previous definitions. At this limit, another lookup shows a brief message and leaves the current definition open.
A failed lookup reloads the current definition and keeps its page and selection.

The current definition is released before loading another entry, so two definitions do not need to fit in memory together.
Returning to a previous definition reads it from the SD card again.
If a previous definition cannot be read or its position restored, the definition screen closes. Touchscreen devices return to reading; buttons-only devices return to book word selection.
The screen also closes if a failed forward lookup cannot reload the current definition.


## Where to find dictionaries

> credit to https://github.com/koreader/koreader/wiki/Dictionary-support for the list.

- The [reader.dict](https://www.reader-dict.com) (ex "BoboTiG/ebook-reader-dict") project provides StarDict version of daily dumps of [Wiktionary](https://www.wiktionary.org/) monolingual dictionaries for a variety of languages. It also provides [non-free multilingual](https://www.reader-dict.com) dictionaries.
- The [WikDict](https://www.wikdict.com) project provides free bilingual dictionaries based on [Wiktionary](https://www.wiktionary.org/) for a lot of language pairs. StarDict versions can be [downloaded from here](https://download.wikdict.com/dictionaries/stardict/).
- The [`Vuizur/Wiktionary-Dictionaries`](https://github.com/Vuizur/Wiktionary-Dictionaries) repository contains dictionaries based on [Wiktionary](https://www.wiktionary.org/) from many languages to English, including English-English.
- The [DictInfo](https://www.dictinfo.com/) website provides outdated monolingual dictionaries based on [Wiktionary](https://www.wiktionary.org/).
- The [Firedict site](https://tuxor1337.frama.io/firedict/dictionaries.html) contains a list of freely available dictionaries.
- [wiktionary_stardict](https://xxyzz.github.io/wiktionary_stardict/): update monthly.
- [Fictionaries](https://fictionary.gumroad.com/) provides dictionaries for various speculative fiction books and series.
- [World Factbooks Archive](https://github.com/MilkMp/CIA-World-Factbooks-Archive-1990-2025) provides 36 years of CIA's World Factbook dictionaries in StarDict format.
- [StarDict-Hebrew](https://github.com/Uri-Tauber/StarDict-Hebrew) Hebrew-English StarDict versions of Babylon dictionaries.
