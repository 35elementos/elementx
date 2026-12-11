#include "BootActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "ElementXVersion.h"
#include "fontIds.h"
#include "images/LogoElementX.h"

void BootActivity::onEnter() {
  Activity::onEnter();

  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  // Official logo, white on a black screen (the bitmap is packed rotated 90 CCW; y must be a multiple of 8).
  renderer.clearScreen(0x00);
  renderer.drawImage(LogoElementX, (pageWidth - kLogoElementXScreenW) / 2, ((pageHeight - kLogoElementXScreenH) / 2 - 24) & ~7,
                     kLogoElementXW, kLogoElementXH);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight / 2 + 130, tr(STR_BOOTING), false);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, "ElementX " ELEMENTX_VERSION, false);
  renderer.displayBuffer();
}
