#pragma once

#include "activities/Activity.h"
#include "components/elementx/ExUi.h"

// Full-screen preview of the lock-screen wallpapers. A bottom bar (tap the picture to hide/show it) carries
// back, the position in the album, Aplicar (this picture on the next lock screen) and, for the user's own images,
// Excluir. Swipes and the side keys step
// through the album; Back returns.
class WallpaperPreviewActivity final : public Activity {
 public:
  WallpaperPreviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("WallpaperPreview", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void step(int dir);
  void askDelete();
  ex::Box backBox() const;
  ex::Box deleteBox() const;
  ex::Box applyBox() const;
  bool isApplied() const;
  void apply();
  int barTop() const;

  int index_ = 0;
  bool bar_ = true;
};
