#pragma once

class GfxRenderer;

// ElementX UI fonts (Montserrat OFL, see lib/EpdFont/scripts/convert-elementx-fonts.sh).
// Names read <role>_<pixel size>_<weight>. Digit-only faces (clock) hold 0-9 and ':'.
namespace ex {
enum FontId : int {
  F_14_SB = 0x45580001,  // 14/600: every small label, description, chip, footer (crisp in 1-bit)
  F_17_SB,               // 17/600: row titles, buttons
  F_20_SB,               // 20/600: sheet and sub-page titles
  F_28_SB,               // 28/600: page titles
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
