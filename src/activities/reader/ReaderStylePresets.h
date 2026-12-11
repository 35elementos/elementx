#pragma once

#include <CrossPointSettings.h>

#include <cstdint>

// Fonte sheet style presets (B8): one tap applies the text size only (spacing and margins stay as they are). "Meu estilo" (index 3) is the
// user's saved style (font + size + spacing + margins, see CrossPointSettings::myStyle*).
namespace rs {

struct StylePreset {
  uint8_t pct;  // size as % of the default point size (snapped to the family's real sizes when applied)
};

constexpr int kStylePresetCount = 3;  // Conforto, Padrao, Grande
constexpr int kMyStyle = kStylePresetCount;

// pct is the size shown in the sheet (point size / default point size): Conforto 128, Padrao 142, Grande 192.
constexpr StylePreset kStylePresets[kStylePresetCount] = {
    {128},  // Conforto
    {142},  // Padrao
    {192},  // Grande
};

// Spacing / margin indexes (0..2) the sheet's segmented controls use.
inline int spacingIndex(uint8_t s) {
  return s <= CrossPointSettings::LINE_SPACING_120 ? 0 : (s < CrossPointSettings::LINE_SPACING_160 ? 1 : 2);
}
inline int marginIdx(uint8_t s) { return s <= 10 ? 0 : (s <= 20 ? 1 : 2); }

}  // namespace rs
