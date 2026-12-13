#pragma once
#include "EpdFontData.h"

class EpdFont {
  void getTextBounds(const char* string, int startX, int startY, int* minX, int* minY, int* maxX, int* maxY) const;

  // Lookup cache for codepoints < 256 (ASCII + Latin-1: nearly every glyph of a Latin-script book). Text layout
  // measures every word glyph by glyph; without it each glyph costs a binary search over the interval table and
  // each letter pair two over the kerning class tables, all read through the flash cache. Built lazily (1 KB) and
  // only for built-in fonts (static data, split kerning arrays, no miss handler); entries are filled idempotently,
  // so a race between the render task and the main loop can only redo a lookup. Never freed: built-in fonts live
  // for the whole run.
  struct LookupCache {
    const EpdFontData* owner;
    uint8_t leftClass[256];   // 0xFF = not looked up yet
    uint8_t rightClass[256];  // 0xFF = not looked up yet
    uint16_t glyph[256];      // index into data->glyph; 0xFFFF = not looked up, 0xFFFE = not in the interval table
  };
  mutable LookupCache* cache_ = nullptr;
  LookupCache* lookupCache() const;
  const EpdGlyph* getGlyphSlow(uint32_t cp) const;

 public:
  const EpdFontData* data;
  explicit EpdFont(const EpdFontData* data) : data(data) {}
  ~EpdFont() = default;
  void getTextDimensions(const char* string, int* w, int* h) const;

  const EpdGlyph* getGlyph(uint32_t cp) const;

  /// Like getGlyph(), but supplies metrics for missing solid block symbols.
  /// If the returned pointer is &solidFallback, draw a filled rectangle;
  /// it has no bitmap. The caller owns the fallback storage.
  const EpdGlyph* getGlyphMetrics(uint32_t cp, EpdGlyph& solidFallback) const;

  /// Returns true if this font covers `cp`: either via its in-RAM interval
  /// table or, for SD card fonts, via the coverageHandler that consults the
  /// full RAM-resident coverage index. Unlike getGlyph(), it never performs
  /// storage I/O and never falls back to the replacement glyph — it reports
  /// only what this font can render. Used by the UI script fallback to
  /// decide whether a string needs to be routed to another font.
  bool hasCodepoint(uint32_t cp) const;

  /// Returns the kerning adjustment (4.4 fixed-point in pixels) between two codepoints.
  /// Returns 0 if no kerning data exists for the pair.
  int8_t getKerning(uint32_t leftCp, uint32_t rightCp) const;

  /// Returns the ligature codepoint for a pair, or 0 if no ligature exists.
  uint32_t getLigature(uint32_t leftCp, uint32_t rightCp) const;

  /// Greedily applies ligature substitutions starting from cp, consuming
  /// as many following codepoints from text as possible. Returns the
  /// (possibly substituted) codepoint; advances text past consumed chars.
  uint32_t applyLigatures(uint32_t cp, const char*& text) const;
};
