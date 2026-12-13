#pragma once

#include <functional>
#include <string>

#include "MappedInputManager.h"
#include "activities/Activity.h"

class BmpViewerActivity final : public Activity {
 public:
  BmpViewerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string filePath);

  void onEnter() override;
  void onExit() override;
  void loop() override;

 private:
  void loadSiblingImages();
  void doSetSleepCover();
  bool canSetSleepCover() const;
  bool renderImage();
  bool saveJpegSleepCover();
  // ElementX touch controls drawn over the picture: round back button (top left) and "Aplicar" (top right), which
  // adds the picture to the lock-screen album (Minhas imagens) and makes it the next one shown.
  void drawControls(bool canApply) const;
  bool canApplyWallpaper() const;
  void applyWallpaper();
  void askDeleteFile();
  bool redrawPending = false;
  int backBoxX() const { return 12; }
  std::string appliedPath;

  std::string filePath;
  std::vector<std::string> siblingImages;
  int currentImageIndex = -1;
};
