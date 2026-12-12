#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/elementx/ExUi.h"

// Loja de papéis de parede (Papéis de parede > Loja): the ElementX wallpaper catalogue published on the project's
// gh-pages branch (see tools/wallpapers/). Joins Wi-Fi, reads catalog.txt, shows 6 thumbnails per page and downloads
// the picked image, ready for the lock screen, into /wallpaper, adding it to "Minhas imagens".
class WallpaperStoreActivity final : public Activity {
 public:
  WallpaperStoreActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("WallpaperStore", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }
  bool skipLoopDelay() override { return true; }

 private:
  enum class St { Wifi, Loading, Grid, Empty, Error };
  struct Item {
    std::string id, title;
  };
  static constexpr int kCols = 3, kPer = 6;

  St st_ = St::Wifi;
  std::vector<Item> items_;
  int page_ = 0;
  int focus_ = 0;
  bool thumbsPending_ = false;
  bool wifiUsed_ = false;
  std::string status_;  // line under the grid ("Baixando…", "Adicionada em Minhas imagens", errors)

  void onWifi(bool ok);
  bool loadCatalog();
  void fetchPageThumbs();
  void download(int idx);
  int pages() const { return items_.empty() ? 1 : static_cast<int>((items_.size() + kPer - 1) / kPer); }
  ex::Box tileBox(int slot) const;
  ex::Box photoBox(int slot) const;
};
