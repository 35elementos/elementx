#include "WallpaperPreviewActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include "MappedInputManager.h"
#include "components/elementx/ExUi.h"
#include "components/elementx/ExWallpaper.h"

void WallpaperPreviewActivity::onEnter() {
  Activity::onEnter();
  requestUpdate(true);
}

void WallpaperPreviewActivity::loop() {
  using B = MappedInputManager::Button;
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty) || mappedInput.wasReleased(B::Back) || mappedInput.wasReleased(B::Confirm) ||
      mappedInput.wasReleased(B::Up) || mappedInput.wasReleased(B::Down) || mappedInput.wasReleased(B::Left) ||
      mappedInput.wasReleased(B::Right)) {
    wallpaper::previewIndex = -1;
    finish();
  }
}

void WallpaperPreviewActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (!wallpaper::drawFull(renderer, wallpaper::previewIndex)) {
    ex::textCY(renderer, ex::F_14_SB, renderer.getScreenWidth() / 2, renderer.getScreenHeight() / 2, ex::T("Nenhum papel de parede escolhido", "No wallpaper chosen"),
               ex::Align::Center);
  }
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
