#include "WallpaperPreviewActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>

#include <memory>
#include <string>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/elementx/ExWallpaper.h"

namespace {
constexpr int kBarH = 96;
constexpr int kBtnH = 56;
constexpr int kBtnW = 150;
}  // namespace

int WallpaperPreviewActivity::barTop() const { return renderer.getScreenHeight() - kBarH; }

ex::Box WallpaperPreviewActivity::backBox() const {
  return ex::Box{20, barTop() + (kBarH - kBtnH) / 2, kBtnW, kBtnH};
}

ex::Box WallpaperPreviewActivity::deleteBox() const {
  return ex::Box{renderer.getScreenWidth() - 20 - kBtnW, barTop() + (kBarH - kBtnH) / 2, kBtnW, kBtnH};
}

void WallpaperPreviewActivity::onEnter() {
  Activity::onEnter();
  const int n = wallpaper::activeCount();
  index_ = wallpaper::previewIndex;
  if (index_ < 0 || index_ >= n) index_ = SETTINGS.wallpaperLast < n ? SETTINGS.wallpaperLast : 0;
  bar_ = true;
  requestUpdate(true);
}

void WallpaperPreviewActivity::onExit() {
  wallpaper::previewIndex = -1;
  Activity::onExit();
}

void WallpaperPreviewActivity::step(const int dir) {
  const int n = wallpaper::activeCount();
  if (n <= 1) return;
  index_ = (index_ + dir + n) % n;
  requestUpdate();
}

void WallpaperPreviewActivity::askDelete() {
  const std::string path = wallpaper::customPath(index_);
  if (path.empty()) return;
  const bool pt = ex::T("pt", "en")[0] == 'p';
  const std::string body =
      wallpaper::ownedFile(path)
          ? (pt ? "A imagem sai de Minhas imagens e \xC3\xA9 apagada do cart\xC3\xA3o."
                : "The image leaves My images and is deleted from the card.")
          : (pt ? "A imagem sai de Minhas imagens. O arquivo continua no cart\xC3\xA3o."
                : "The image leaves My images. The file stays on the card.");
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput,
                                             pt ? "Excluir este papel de parede?" : "Delete this wallpaper?", body,
                                             pt ? "Cancelar" : "Cancel", pt ? "Excluir" : "Delete"),
      [this, path](const ActivityResult& result) {
        if (!result.isCancelled) {
          wallpaper::deleteImage(path);
          // Album empty: nothing left to show here.
          if (!wallpaper::customActive()) {
            finish();
            return;
          }
          const int n = wallpaper::activeCount();
          if (index_ >= n) index_ = n - 1;
        }
        requestUpdate(true);
      });
}

void WallpaperPreviewActivity::loop() {
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back) || mappedInput.wasReleased(B::Confirm)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(B::Right) || mappedInput.wasReleased(B::Down) ||
      mappedInput.wasReleased(B::PageForward)) {
    step(1);
    return;
  }
  if (mappedInput.wasReleased(B::Left) || mappedInput.wasReleased(B::Up) || mappedInput.wasReleased(B::PageBack)) {
    step(-1);
    return;
  }
  const auto sw = mappedInput.wasSwipe();
  if (sw == MappedInputManager::SwipeDir::Left) {
    step(1);
    return;
  }
  if (sw == MappedInputManager::SwipeDir::Right) {
    step(-1);
    return;
  }
  int tx = 0, ty = 0;
  if (!mappedInput.wasScreenTapped(tx, ty)) return;
  if (bar_ && backBox().contains(tx, ty)) {
    finish();
    return;
  }
  if (bar_ && wallpaper::customActive() && deleteBox().contains(tx, ty)) {
    askDelete();
    return;
  }
  bar_ = !bar_;  // a tap on the picture shows / hides the bar
  requestUpdate();
}

void WallpaperPreviewActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (!wallpaper::drawFull(renderer, index_)) {
    ex::textCY(renderer, ex::F_14_SB, renderer.getScreenWidth() / 2, renderer.getScreenHeight() / 2,
               ex::T("Nenhum papel de parede escolhido", "No wallpaper chosen"), ex::Align::Center);
    bar_ = true;
  }
  if (bar_) {
    const int w = renderer.getScreenWidth(), top = barTop();
    renderer.fillRect(0, top, w, kBarH, false);
    renderer.fillRect(0, top, w, 2, true);
    const ex::Box b = backBox();
    ex::roundBox(renderer, b, kBtnH / 2, true, 2, 3);
    ex::iconCenter(renderer, ex::Ic::ChevronLeft, 20, b.x + 30, b.y + b.h / 2);
    ex::textCY(renderer, ex::F_17_SB, b.x + 50, b.y + b.h / 2, ex::T("Voltar", "Back"));
    const int n = wallpaper::activeCount();
    if (n > 1) {
      const std::string pos = std::to_string(index_ + 1) + " / " + std::to_string(n);
      ex::textCY(renderer, ex::F_17_SB, w / 2, top + kBarH / 2, pos.c_str(), ex::Align::Center);
    }
    if (wallpaper::customActive()) {
      const ex::Box d = deleteBox();
      ex::roundBox(renderer, d, kBtnH / 2, true, 2, 3);
      ex::iconCenter(renderer, ex::Ic::Close, 20, d.x + 30, d.y + d.h / 2);
      ex::textCY(renderer, ex::F_17_SB, d.x + 50, d.y + d.h / 2, ex::T("Excluir", "Delete"));
    }
  }
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
