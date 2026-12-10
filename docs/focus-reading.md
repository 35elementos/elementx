# Focus Reading

Focus Reading is a reading aid that bolds the first portion of each word, guiding your eyes to natural fixation points and helping you read faster with less effort. Some readers — particularly those with ADHD — find it helps them stay engaged with the text and reduces mind-wandering. It is inspired by the Bionic Reading technique.

<img src="./images/focus-reading/focus-reading.jpg" height="500" alt="Comparison of the same page with and without Focus Reading enabled" />

*Left: Focus Reading off. Right: Focus Reading on. Both using Literata.*

## Enabling Focus Reading

1. Open **Settings > Reader**
2. Toggle **Focus Reading** on

Toggling the setting invalidates affected EPUB section caches for the current layout, the same as changing font settings. Sections are rebuilt on demand, then page turns proceed as normal. No changes are made to your EPUB files.

## Examples

<img src="./images/focus-reading/focus-reading-notoserif.jpg" height="500" alt="Focus Reading with Noto Serif font" />

*Focus Reading with Noto Serif font*

<img src="./images/focus-reading/focus-reading-merriweather.jpg" height="500" alt="Focus Reading with Merriweather font" />

*Focus Reading with Merriweather font*

<img src="./images/focus-reading/focus-reading-atkinson.jpg" height="500" alt="Focus Reading with Atkinson Hyperlegible Next font" />

*Focus Reading with Atkinson Hyperlegible Next font*

## Notes

- Focus Reading only applies to regular body text. Already-bold text (headings, emphasis) is left unchanged.
- The setting is per-device, not per-book — it applies to all books while enabled.

## Bionic Reading (ElementX)

ElementX adds a second emphasis mode, **Bionic Reading**, next to Focus Reading.
It uses the same bold-prefix mechanism (whole words for the hyphenator and line
breaker; only the first letters render bold), with its own split rule: words of
1–2 letters read whole in bold, 3–4 letters bold the first 2, 5–6 letters the
first 3, and 7+ letters the first 4. Numbers and punctuation stay regular, and
already-bold text is left unchanged.

Enable it in **Settings > Reader > Bionic Reading**, in the **Aa** text menu
(Style tab), or in the reader's Text panel. It is mutually exclusive with Focus
Reading: turning one on turns the other off, and if both are ever on in
`settings.json`, Bionic Reading wins. Toggling it invalidates the EPUB section
cache the same way Focus Reading does (section format v74); sections rebuild on
demand. Dictionary pages, highlights, clipping anchors, bookmarks, chapters
and auto page-turn are unaffected: they work on the same whole-word layout.
