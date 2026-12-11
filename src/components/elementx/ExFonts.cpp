#include "ExFonts.h"

#include <EpdFontFamily.h>
#include <GfxRenderer.h>

#include <builtinFonts/exm_14_semi.h>
#include <builtinFonts/exm_17_semi.h>
#include <builtinFonts/exm_20_semi.h>
#include <builtinFonts/exm_28_semi.h>
#include <builtinFonts/exm_clock_112_light.h>
#include <builtinFonts/exm_clock_80_light.h>
#include <builtinFonts/exm_clock_112_xbold.h>
#include <builtinFonts/exm_typo_148_light.h>

#include "fontIds.h"

namespace ex {
namespace {
// id, data, pixel size label, text face (non-Latin strings fall back to the stock UI font)
#define EX_FACES(X)                                                                                          \
  X(F_14_SB, exm_14_semi, 14, true) X(F_17_SB, exm_17_semi, 17, true) X(F_20_SB, exm_20_semi, 20, true)       \
  X(F_28_SB, exm_28_semi, 28, true)                                                                          \
  X(F_CLOCK_L, exm_clock_112_light, 112, false) X(F_CLOCK_XB, exm_clock_112_xbold, 112, false)                 \
  X(F_CLOCK_S_L, exm_clock_80_light, 80, false) X(F_TYPO_L, exm_typo_148_light, 148, false)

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
