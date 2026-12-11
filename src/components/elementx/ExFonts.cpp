#include "ExFonts.h"

#include <EpdFontFamily.h>
#include <GfxRenderer.h>

#include <builtinFonts/exm_14_semi.h>
#include <builtinFonts/exm_17_semi.h>
#include <builtinFonts/exm_20_semi.h>
#include <builtinFonts/exm_28_semi.h>
#include <builtinFonts/exm_arc_45_light.h>
#include <builtinFonts/exm_card_60_semi.h>
#include <builtinFonts/exm_cardc_40_semi.h>
#include <builtinFonts/exm_clock_90_light.h>
#include <builtinFonts/exm_min_148_xbold.h>
#include <builtinFonts/exm_retro_67_mono.h>
#include <builtinFonts/exm_typo_82_bold.h>
#include <builtinFonts/exm_typo_82_light.h>
#include <builtinFonts/exm_words_43_bold.h>
#include <builtinFonts/exm_words_43_light.h>

#include "fontIds.h"

namespace ex {
namespace {
// id, data, pixel size label, text face (non-Latin strings fall back to the stock UI font)
#define EX_FACES(X)                                                                                          \
  X(F_14_SB, exm_14_semi, 14, true) X(F_17_SB, exm_17_semi, 17, true) X(F_20_SB, exm_20_semi, 20, true)       \
  X(F_28_SB, exm_28_semi, 28, true)                                                                          \
  X(F_CLOCK_90_L, exm_clock_90_light, 90, false) X(F_CARD_60_SB, exm_card_60_semi, 60, false)                \
  X(F_CARDC_40_SB, exm_cardc_40_semi, 40, false) X(F_ARC_45_L, exm_arc_45_light, 45, false)                  \
  X(F_MIN_148_XB, exm_min_148_xbold, 148, false) X(F_TYPO_82_B, exm_typo_82_bold, 82, false)                 \
  X(F_TYPO_82_L, exm_typo_82_light, 82, false) X(F_WORDS_43_L, exm_words_43_light, 43, false)                \
  X(F_WORDS_43_B, exm_words_43_bold, 43, false) X(F_RETRO_67_MONO, exm_retro_67_mono, 67, false)

#define X(id, data, size, text) EpdFont(&data),
EpdFont gFonts[] = {EX_FACES(X)};
#undef X
}  // namespace

void registerFonts(GfxRenderer& renderer) {
  size_t i = 0;
#define X(id, data, size, text)                                                  \
  renderer.insertFont(id, EpdFontFamily(size, &gFonts[i++]));                    \
  if (text) renderer.setFallbackFont(id, UI_12_FONT_ID);
  EX_FACES(X)
#undef X
}
}  // namespace ex
