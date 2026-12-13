#pragma once

#include <SdCardFontRegistry.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

#include "fontIds.h"

// Reader font size is stored as an actual point size (see CrossPointSettings::
// fontPointSize), not an abstract Small/Medium/Large slot. The selectable sizes
// therefore come from whichever family is active: the built-in or vector set
// below, or the .cpfont files a user installed for an SD family.

// The built-in Noto Sans family is compiled in at exactly these
// point sizes (see the global font objects in main.cpp).
inline constexpr uint8_t BUILTIN_READER_POINT_SIZES[] = {12, 14, 16, 18};
inline constexpr uint8_t BUILTIN_READER_MAX_POINT_SIZE = 18;

// ElementX (owner): the built-in Noto Sans grows past its flash sizes with an optional SD folder
// /fonts/NotoSans (.cpfont 20-31 pt, same typeface). While the built-in font is selected, sizes above 18 pt load
// from that folder; it is hidden from the font pickers.
inline constexpr const char NOTO_EXTENSION_FAMILY[] = "NotoSans";

// Selects a built-in size without loading it; returns 0 for other font families.
inline int builtinReaderFontVariant(const int fontId, const float scale) {
  static constexpr int FAMILIES[][std::size(BUILTIN_READER_POINT_SIZES)] = {
      {NOTOSANS_12_FONT_ID, NOTOSANS_14_FONT_ID, NOTOSANS_16_FONT_ID, NOTOSANS_18_FONT_ID},
  };
  for (const int* family : FAMILIES) {
    const int* end = family + std::size(BUILTIN_READER_POINT_SIZES);
    const int* base = std::find(family, end, fontId);
    if (base == end) continue;
    const float target = BUILTIN_READER_POINT_SIZES[base - family] * scale;
    size_t pick = scale < 1.0f ? 0 : static_cast<size_t>(base - family);
    for (size_t i = 0; i < std::size(BUILTIN_READER_POINT_SIZES); ++i) {
      const float points = BUILTIN_READER_POINT_SIZES[i];
      // Shrinking rounds down; growing takes the nearest available size.
      if (scale < 1.0f ? points <= target
                       : std::fabs(points - target) < std::fabs(BUILTIN_READER_POINT_SIZES[pick] - target)) {
        pick = i;
      }
    }
    return family[pick];
  }
  return 0;
}

// Vector (.ttf/.otf) fonts offer every whole point size from 8 through 31.
// ElementX range: the prototype's 70%-220% reading size maps to 10-31 pt
// against the 14 pt default (CrossPointSettings::DEFAULT_FONT_POINT_SIZE);
// 8-9 pt stay available below the band so existing small-size readers lose
// nothing. The top end (31 pt, 221%) is where a 14 pt body doubles plus a
// step; larger sizes would leave too few lines on the 800x480 panel.
inline constexpr uint8_t VECTOR_READER_POINT_SIZES[] = {8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
                                                        20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31};

// Reading size as a percentage of a base point size. ElementX pickers show
// the prototype's percentage next to the point size ("16 pt (114%)").
// Rounded to nearest; basePt is the caller's 100% anchor (the 14 pt default).
inline int readerFontSizePercent(const uint8_t pt, const uint8_t basePt) {
  if (basePt == 0) return 100;
  return (static_cast<int>(pt) * 100 + basePt / 2) / basePt;
}

// Point sizes selectable for the active reader font, ascending: the vector set
// or installed .cpfont sizes for a known SD family, otherwise the built-in set.
// Never returns empty.
std::vector<uint8_t> readerFontPointSizes(const SdCardFontRegistry* registry, const char* sdFamilyName);

// Closest entry in `sizes` (ascending, `count` > 0) to `pt`; ties resolve to the
// smaller size. Takes a raw range rather than a vector because getReaderFontId()
// runs inside the page render loop and must not allocate.
uint8_t snapToNearestPointSize(const uint8_t* sizes, size_t count, uint8_t pt);

inline uint8_t snapToNearestPointSize(const std::vector<uint8_t>& sizes, const uint8_t pt) {
  return sizes.empty() ? pt : snapToNearestPointSize(sizes.data(), sizes.size(), pt);
}
