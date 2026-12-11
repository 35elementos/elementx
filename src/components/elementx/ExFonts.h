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
  F_CLOCK_L,             // classic clock, 112 px light digits
  F_CARD_SB,             // flip-card digits, 88 px
  F_CARDC_SB,            // flip-card colon, 56 px
  F_ARC_L,               // arc-clock time, 64 px light
  F_MIN_148_XB,          // minimalist / typographic hours: 148 px extra-bold digits
  F_TYPO_L,              // typographic minutes: 148 px light digits
  F_WORDS_43_L,          // spelled-out clock, light part
  F_WORDS_43_B,          // spelled-out clock, strong part
  F_RETRO_MONO,          // retro LCD digits (Share Tech Mono), 80 px
};

// Registers every ElementX font with the renderer (call next to the other insertFont calls).
void registerFonts(GfxRenderer& renderer);
}  // namespace ex
