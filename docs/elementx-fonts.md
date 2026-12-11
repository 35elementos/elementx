# ElementX Fonts (Phase 1, item 5)

ElementX font set for the Xteink X4 Pro: Montserrat as the interface (UI)
font, four serif reading families plus Montserrat as the sans-serif reading
option, and the 70%-220% reading size range. Nothing here is installed on
any device by this change; the SD font pack lives in
`files/elementx-fonts/` next to the plan documents.

## 1. UI font: Montserrat, embedded (not a backport)

Decision: **replace the embedded UI font** (Ubuntu 8/10/12 pt) with
Montserrat generated from static Regular/Bold instances. The upstream
2.1.0 "custom UI font" setting (`5c4e609c`, "Add custom UI font setting
(#4563)") was evaluated and **rejected** for this branch:

- It touches 35 files / ~790 lines, including the `EpdFontFamily` /
  `GfxRenderer` core (glyph-fallback rework), `SdCardFontSystem`,
  settings, the web server and the font-download activity.
- A trial cherry-pick onto 2.0.0 (`git cherry-pick --no-commit 5c4e609c`
  in a scratch worktree) conflicts in 8 files
  (`docs/sd-card-fonts.md`, `lib/EpdFont/EpdFont.cpp`,
  `lib/EpdFont/TtfEpdFont.{cpp,h}`, `lib/GfxRenderer/GfxRenderer.cpp`,
  `src/SdCardFontSystem.cpp`, `src/activities/settings/SettingsActivity.cpp`,
  `src/components/OptionPopup.h`, `src/network/CrossPointWebServer.cpp`)
  and depends on other 2.1.0 changes, so it is not a clean backport.
- ElementX wants exactly one UI font (Montserrat), not a user-selectable
  one, so the setting UI, web-server and download plumbing of #4563 would
  be dead weight in the fork.

The embedded swap reuses the documented upstream workflow
(`lib/EpdFont/scripts/convert-builtin-fonts.sh` + `fontconvert.py`) and
changes no renderer code. The only behavioral difference is glyph shapes:
Montserrat covers 1321 codepoints at each UI size vs Ubuntu's 1313 (it
adds arrows U+2190-U+2199 and more math symbols); the only glyphs lost
are three control characters (U+0008, U+0009, U+001D), which the text
pipeline never draws as glyphs. Hebrew/Arabic/Vietnamese coverage is
unchanged: the same NotoSans/Hebrew/Arabic + Ubuntu-Vietnamese fallback
stack feeds the converter, and Montserrat itself covers Vietnamese
(U+1EA0-U+1EF9).

Generation (all five headers, same commands as the old Ubuntu ones, only
the primary source swapped):

```sh
# 1. Static instances first: fontconvert.py loads a font's DEFAULT variable
#    instance, and Montserrat[wght] defaults to Thin (wght 100).
python -c "from fontTools.varLib.instancer import instantiateVariableFont
           ..."   # wght 400 -> Montserrat-Regular.ttf, wght 700 -> Montserrat-Bold.ttf
#    (sources: lib/EpdFont/builtinFonts/source/Montserrat/, ignored like all
#    built-in font sources; upstream variable file: google/fonts ofl/montserrat)
# 2. bash lib/EpdFont/scripts/convert-builtin-fonts.sh  (UI section)
# 3. python lib/EpdFont/scripts/verify_compression.py lib/EpdFont/builtinFonts/
```

Files changed by the swap:

- `lib/EpdFont/builtinFonts/montserrat_{8_regular,10_regular,10_bold,12_regular,12_bold}.h`
  (new; `ubuntu_*.h` deleted) — bitmap cost +16 KB vs Ubuntu.
- `lib/EpdFont/builtinFonts/all.h`, `src/main.cpp` (symbol names),
  `src/components/UIScale.h` (comment), `lib/EpdFont/scripts/build-font-ids.sh`
  and `convert-builtin-fonts.sh` (file lists / primary source),
  `test/plugin_picker_layout/PluginPickerLayoutTest.cpp` + `README.md`,
  `test/test_text_settings_layout.py` (same renames).
- `src/fontIds.h`: only the three UI ids regenerated from the new headers
  (`UI_10_FONT_ID`, `UI_12_FONT_ID`, `SMALL_FONT_ID`). The four NotoSans
  ids are intentionally untouched: section-cache files store the *reader*
  font id (`lib/Epub/Epub/Section.cpp`), so changing them would force a
  rebuild of every cached book layout on user devices for no benefit.
  Note: the checked-in multi-file ids were already stale relative to the
  script's formula upstream (verified: the single-file SMALL id reproduces
  exactly, the multi-file ones do not — see upstream #3359 for the same
  phenomenon); the UI ids are runtime-only keys, never persisted.

## 2. Reading fonts: SD card, not flash

> **Superseded (Dec 2026):** the pack now holds four families as `.cpfont` files, Newsreader, Garamond,
> Baskerville (Libre Baskerville) and Libron; see `sdcard/README-fontes.md`. The table below is the
> original Phase 1 set.

The five families ship as variable TTFs in the SD font pack
(`files/elementx-fonts/fonts/`), one folder per family:

```
/.fonts/  (or /fonts/)
├── Bitter/Bitter[wght].ttf
├── EB Garamond/EBGaramond[wght].ttf
├── Montserrat/Montserrat[wght].ttf
├── Newsreader/Newsreader[opsz,wght].ttf
└── Playfair Display/PlayfairDisplay[wght].ttf
```

Family folders (not loose files) give clean family names in the pickers —
a loose `Newsreader[opsz,wght].ttf` would appear as `Newsreader[opsz,wght]`.
One file per family is enough: `TtfEpdFont` derives bold from the `wght`
axis (400/700) and italic from the `ital` axis or an oblique shear
(`lib/EpdFont/TtfEpdFont.cpp`, `resolveFaces()`), and `FtFont` keeps other
axes (e.g. Newsreader `opsz`) at their defaults
(`freeink-sdk/libs/font/FreeInkFont/src/FtFont.cpp`, `applyVariation()`).
No firmware code change was needed for selection: the families appear in
the Text Settings (Aa) Family tab and in Settings → Leitura → Font Family
(`buildFontFamilySetting()` in `src/SettingsList.h`), and load through the
existing `SdCardFontSystem` vector path with PSRAM-resident or streamed
sources — no flash cost (only ~1.14 MB free there).

| Family | Role | License | Source (google/fonts) | SHA256 |
|---|---|---|---|---|
| Newsreader | Serif reading | OFL 1.1 | `ofl/newsreader/Newsreader[opsz,wght].ttf` | `8a08d13f…d7c1` |
| EB Garamond | Serif reading | OFL 1.1 | `ofl/ebgaramond/EBGaramond[wght].ttf` | `ef9512f9…9027` |
| Bitter | Serif reading | OFL 1.1 | `ofl/bitter/Bitter[wght].ttf` | `ef2b9a71…d4a7` |
| Playfair Display | Serif reading | OFL 1.1 | `ofl/playfairdisplay/PlayfairDisplay[wght].ttf` | `c40f2293…8d6` |
| Montserrat | Sans reading (+ UI, embedded) | OFL 1.1 | `ofl/montserrat/Montserrat[wght].ttf` | `0f7b311b…d82f7` |

Full hashes are in `files/elementx-fonts/README.md`. Each license was
verified in the file's own name table (ID 13 = "SIL Open Font License,
Version 1.1", ID 14 = OFL URL) and against the `OFL.txt` shipped next to
it; Portuguese accents (à á â ã ç é ê í ó ô õ ú ü …) were verified present
in every family's cmap. The three files already present in
`~/workspace/fonts/` were verified byte-identical (SHA256) to the current
official google/fonts files before use.

Defaults are unchanged: a device without the SD pack keeps the built-in
Noto Sans reader font, and no ElementX family is pre-selected. Picking a
family is the user's choice in the Aa menu or Settings → Leitura.

## 3. Reading size: 70%-220%

`VECTOR_READER_POINT_SIZES` (`src/ReaderFontSizes.h`) is now 8-31 pt.
Against the 14 pt default (`CrossPointSettings::DEFAULT_FONT_POINT_SIZE`),
the prototype's band maps to 10 pt (71%) – 31 pt (221%); 8-9 pt stay
selectable below the band so existing small-size readers lose nothing.
Every size picker shows the percentage next to the point size
(`TextSettingsActivity::rebuildSizeList()`,
`buildFontSizeSetting()` in `src/SettingsList.h`, and the reader's own
text-panel popup in `EpubReaderActivity::showTextRowPopup()`), via the
shared `readerFontSizePercent(pt, basePt)` helper. The built-in Noto Sans
family still offers only 12/14/16/18 pt — its sizes are compiled into
flash and cannot grow without flash cost; the 70%-220% band applies to
the SD vector families. Size changes stay cache-safe: the section cache
keys on the reader font id, which encodes the point size for vector fonts
(`computeTtfFontId()`), so a new size rebuilds the layout instead of
reusing a stale one.

## 4. What still needs the real device

- Visual check that Montserrat renders well at 8/10/12 pt on e-ink
  (1-bit bitmaps; hinting and stem weights can only be judged on the panel).
- Check that each SD family actually loads, renders a book page, and
  survives a size change + reboot (settings persistence + `ensureLoaded()`).
- Confirm the 31 pt top end still leaves a usable page on the 800x480 panel.
- All of the above only with Wellington's explicit approval, as before.
