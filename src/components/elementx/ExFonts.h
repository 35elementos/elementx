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
  F_CLOCK_L,             // clock digits, 112 px light
  F_CLOCK_S_L,           // clock digits, 80 px light (Eclipse)
  F_CLOCK_XB,            // clock digits, 112 px extra-bold (Contrast hours)
  F_TYPO_L,              // clock digits, 148 px light (Diagonal minutes)
};

// Registers every ElementX font with the renderer (call next to the other insertFont calls).
void registerFonts(GfxRenderer& renderer);
}  // namespace ex
