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

  renderer.clearScreen();
  renderer.drawImage(LogoElementX, (pageWidth - 240) / 2, pageHeight / 2 - 150, 240, 240);
  renderer.drawCenteredText(UI_10_FONT_ID, pageHeight / 2 + 110, tr(STR_CROSSPOINT), true, EpdFontFamily::BOLD);
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight / 2 + 140, tr(STR_BOOTING));
  renderer.drawCenteredText(SMALL_FONT_ID, pageHeight - 30, "ElementX " ELEMENTX_VERSION);
  renderer.displayBuffer();
}
