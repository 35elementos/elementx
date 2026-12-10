#pragma once

class GfxRenderer;

// ElementX UI fonts (Montserrat OFL, see lib/EpdFont/scripts/convert-elementx-fonts.sh).
// Names read <role>_<pixel size>_<weight>. Digit-only faces (clock) hold 0-9 and ':'.
namespace ex {
enum FontId : int {
  F_10_XB = 0x45580001,  // micro caps 10/800
  F_11_B,                // section labels 11/700
  F_12_MD,               // subtitles 12/500
  F_13_SB,               // status bar, toast 13/600
  F_13_MD,               // greeting 13/500
  F_14_MD,               // date 14/500
  F_14_SB,               // card / row titles 14/600
  F_20_SB,               // sub-page titles
  F_24_SB,               // page titles
  F_CLOCK_90_L,          // classic clock 84/300 (90 px)
  F_CARD_60_SB,          // flip-card digits
  F_CARDC_40_SB,         // flip-card colon
  F_ARC_45_L,            // arc-clock time
  F_MIN_148_XB,          // minimalist stacked digits
  F_TYPO_82_B,           // typographic hours
  F_TYPO_82_L,           // typographic minutes
  F_WORDS_43_L,          // spelled-out clock, light part
  F_WORDS_43_B,          // spelled-out clock, strong part
  F_RETRO_67_MONO,       // retro LCD digits (Share Tech Mono)
};

// Registers every ElementX font with the renderer (call next to the other insertFont calls).
void registerFonts(GfxRenderer& renderer);
}  // namespace ex
