#pragma once

#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "UiAppHost.h"
#include "elementx/ExUi.h"

// ElementX Desktop ("Início"): status bar, date, clock (5 styles), greeting, continue-reading
// card and the floating dock. Drawn directly with the ex:: helpers; the FreeInkUI app is kept
// only for the render/touch-snapshot protocol.
class CoverGridHomeUi final : public UiAppHost {
 public:
  // selectedAction() results besides dock indices 0..4 (ex::Dock).
  static constexpr int HIT_NONE = -1;
  static constexpr int HIT_CARD = 100;
  static constexpr int HIT_CLOCK_LONG = 101;
  // Focus values for key navigation: 0 = card, 1..5 = dock buttons.
  static constexpr int FOCUS_CARD = 0;

  explicit CoverGridHomeUi(GfxRenderer& renderer);
  void begin(const std::vector<RecentBook>& books, bool hasOpds, bool hasContinueReading);
  void setFocus(int focus, bool visible) {
    focusIndex = focus;
    focusVisible = visible;
  }
  // Touch release / long-press on the clock zone resolved against the drawn layout.
  int selectedAction(const MappedInputManager& input);

  // Desktop date/clock/greeting block in the chosen clock style; also reused by the lock screen.
  // y = top of the date line. Height is measured from y to the bottom of the greeting.
  static int desktopHeaderHeight(GfxRenderer& renderer);
  static void drawDesktopHeader(GfxRenderer& renderer, int y);
  static ex::Box clockZone();
  static ex::Box cardBox();

 private:
  static void screenFn(UiScreen& screen, void* user);
  void draw(UiScreen& screen);
  void drawCard();

  GfxRenderer& renderer;
  const std::vector<RecentBook>* books = nullptr;
  int progress = -1;
  int focusIndex = 0;
  bool focusVisible = false;
  bool hasBook = false;
  char progressText[12]{};
};
