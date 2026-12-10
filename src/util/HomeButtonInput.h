#pragma once

#include <cstdint>

// Persisted indices: append actions without reordering existing values.
// ElementX: this is the shared configurable-action palette for every
// physical-button gesture — home key, side buttons, and the L+R chord —
// not only the home key. New actions are appended here and gain labels in
// home_button::ACTION_LABELS (src/HomeButtonSettings.h).
enum class HomeButtonAction : uint8_t {
  Home,
  Ignore,
  NextPage,
  Refresh,
  Footnotes,
  Confirm,
  Sync,
  Bookmark,
  Dictionary,
  ReaderMenu,
  ToggleFrontlight,
  CreateClipping,
  PreviousPage,
  FontSizeUp,
  FontSizeDown,
  ToggleDark,
  Back,
  SkipChapter,
  ToggleTouch,
  Count
};

class HomeButtonInput {
 public:
  static constexpr uint32_t DOUBLE_TAP_MS = 350;

  HomeButtonAction update(uint32_t now, bool tapped, bool held, bool swiped, bool pressed, HomeButtonAction tap,
                          HomeButtonAction doubleTap, HomeButtonAction longPress) {
    if (swiped) {
      reset();
      return HomeButtonAction::Ignore;
    }
    if (held) {
      reset();
      return longPress;
    }
    if (pending && !secondContact && now - tappedAt > DOUBLE_TAP_MS) {
      pending = tapped;
      tappedAt = now;
      return tap;
    }
    if (pending && pressed) secondContact = true;
    if (!tapped) return HomeButtonAction::Ignore;
    if (doubleTap == HomeButtonAction::Ignore) {
      reset();
      return tap;
    }
    if (pending) {
      reset();
      return doubleTap;
    }
    pending = true;
    tappedAt = now;
    return HomeButtonAction::Ignore;
  }

  void reset() {
    pending = false;
    secondContact = false;
  }

 private:
  uint32_t tappedAt = 0;
  bool pending = false;
  bool secondContact = false;
};
