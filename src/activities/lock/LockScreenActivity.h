#pragma once
#include <functional>

#include "activities/Activity.h"

// PIN pad used both as the boot/wake lock screen (Unlock) and to define a new
// PIN (SetPin). In Unlock mode the activity is the only thing on screen, so
// nothing behind it is reachable; ActivityManager also suppresses the Home
// gesture and the Control Center swipe while a "Lock" activity is current.
// Touch is the primary input; the physical keys move a highlight over the pad
// (Up/Down/Left/Right) and Confirm presses it. Back deletes a digit.
class LockScreenActivity final : public Activity {
 public:
  enum class Mode { Unlock, SetPin };

  LockScreenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode,
                     std::function<void()> onUnlocked = {}, bool cleanFirstPaint = false);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Geometry {
    int keySize, gap, padX, padY, dotsY, titleY;
  };
  Geometry layout() const;
  int keyAt(int x, int y) const;
  void pressKey(int key);
  void submit();
  const char* title() const;

  const Mode mode;
  std::function<void()> onUnlocked;
  const bool cleanFirstPaint;
  bool firstPaintDone = false;
  char entry[5] = "";
  char firstPin[5] = "";
  uint8_t len = 0;
  uint8_t step = 0;     // SetPin: 0 = enter, 1 = confirm
  bool showSelection = false;  // highlight only once the physical keys are used
  int selected = 10;    // highlighted key for the physical buttons (starts on "0")
  uint8_t wrongTries = 0;
  unsigned long cooldownUntil = 0;
  const char* message = nullptr;
};
