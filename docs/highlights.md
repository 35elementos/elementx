# Highlights

Save passages while reading, review them later grouped by book, and export
them as Markdown to the SD card.

## Saving a highlight

On a touch device, long-press on the text and drag to extend the selection
word by word; on release, a card offers **Create Clipping** (and dictionary
lookup). The same selection opens from the reader menu (**Create Clipping**)
and from a long-press of the Confirm button when the button map assigns it.

The selected passage is drawn on the page with a light dithered fill, so the
highlight stays visible on later visits to the page. Tapping a highlighted
word offers to remove that highlight.

## Storage and compatibility

Highlights live in one binary store per book,
`/.crosspoint/clippings/epub_<hash>.bin`, together with the title, author,
chapter, page, word range, source offsets and timestamp of each highlight.
The store format is versioned (versions 1–4 are all readable); this feature
adds no format change and no migration, so highlights saved by earlier
versions keep working untouched. A corrupt store is skipped by the browser
and the export instead of blocking the others.

Each save also appends the passage to `/My Clippings.txt` in Kindle format,
as before.

## Reviewing highlights

**Settings → Reader → Highlights & Vocabulary** opens the Highlights &
Vocabulary home. **Highlights** lists the books that have highlights
(alphabetical, with author and highlight count); tapping a book lists its
highlights (chapter + passage preview, in save order). Tapping a highlight
reads the full text; long-press offers **Open**, **Export as Markdown** and
**Delete**. The per-book highlight list is also available from the reader
menu (**View Clippings**, with **Go to passage**).

The browser loads one book store at a time and leaves the store unloaded on
exit, so it never disturbs the highlights of the book currently open in the
reader.

## Markdown export

Long-press a book row and choose **Export as Markdown** to export every
highlight of every book to `/Highlights.md`. Long-press a single highlight
and choose **Export as Markdown** to export just that book to
`/Highlights-<book-title>.md` (the title is sanitized to file-safe
characters).

Format (one file, grouped by book):

```markdown
# Highlights

## Book Title (Author)

> The highlighted passage, which may span
> several lines and paragraphs.

*Chapter Title — p. 12 · 2026-12-08*

---
```

Page numbers are 1-based; the date (device local time) is included only
when the highlight has a timestamp. The export writes to a `.tmp` file and
renames it only on success, so a failed export never destroys the last good
file, and an empty export leaves no file behind.

## Performance notes

- The export streams one highlight at a time (at most 4 KB of text plus a
  small composed block) and feeds the task watchdog while streaming, so it
  does not stall the UI or allocate a large buffer during reading.
- The browser keeps only a window of 8 passage previews in RAM; full texts
  are re-read from the store when opened.
- Nothing here changes the refresh cadence, and Wi-Fi/Bluetooth stay off by
  default; export is on demand only.
