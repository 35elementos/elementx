#pragma once

#include "activities/Activity.h"

// Full-screen preview of the current lock-screen wallpaper; any key or tap returns.
class WallpaperPreviewActivity final : public Activity {
 public:
  WallpaperPreviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("WallpaperPreview", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
