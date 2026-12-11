#pragma once

#include <HalGPIO.h>

#include "util/HomeButtonInput.h"
#include "util/RemoteButtonInput.h"

class GfxRenderer;
namespace freeink {
namespace ui {
enum class ScreenEdge : uint8_t;
}
}  // namespace freeink

class MappedInputManager {
 public:
  enum class Button {
    Back,
    Confirm,
    Left,
    Right,
    Up,
    Down,
    Power,
    PageBack,
    PageForward,
    NavNext,
    NavPrevious,
    ScreenLeft,
    ScreenRight,
    ScreenUp,
    ScreenDown
  };
  enum class SwipeDir { None, Left, Right, Up, Down };

  struct Labels {
    const char* btn1;
    const char* btn2;
    const char* btn3;
    const char* btn4;
  };

  MappedInputManager(HalGPIO& gpio, const GfxRenderer& renderer) : gpio(gpio), renderer(renderer) {}

  // Blocking transfer loops pump physical input themselves. Defer configured
  // Home-key actions so the next main-loop pass can dispatch them, while the
  // current action remains available for immediate Home cancellation.
  void update(bool deferHomeButtonAction = false) const;
#if FREEINK_CAP_TOUCH
  // X4 Pro delays a single power click until its frontlight double-click window
  // expires. The main loop supplies that one-frame event here.
  void setPowerConfirmClickFrame(const bool clicked) { powerConfirmClickFrame = clicked; }
#endif
  bool injectRemoteClick(RemoteButton button);
  bool hasRemoteClick() const { return remoteInput.button != RemoteButton::None; }
  bool wasPressed(Button button) const;
  bool wasReleased(Button button) const;
  // One-shot threshold event while the button is down; consumes its release.
  bool wasLongPressed(Button button, unsigned long thresholdMs) const;
  bool consumeSuppressedRelease() const;
  bool isPressed(Button button) const;
  bool hasTouch() const;
  bool wasScreenTapped(int& x, int& y) const;
  // Immediate press edge for drag handles, without the row-selection dwell.
  bool wasScreenTouchPressed(int& x, int& y) const;
  bool wasScreenTouchDown(int& x, int& y) const;
  // One-shot long-press from the SDK touch classifier, fired WHILE the finger
  // is still down (stationary contact held past the SDK threshold). Consuming
  // it suppresses the remainder of the contact — its continued hold and its
  // release edge — so the ensuing finger lift can't also tap-dismiss the popup
  // the long-press opened. The SDK owns that latch and self-clears it once the
  // contact ends.
  bool wasScreenLongPress(int& x, int& y) const;
  bool isScreenTouchHeld(int& x, int& y) const;
  // One-shot two-finger pinch (scale < 1) / spread (scale > 1), reported when the fingers lift.
  bool wasPinch(float& scale) const;
  // Raw release edge, also true when the contact ended in a swipe or drag-off
  // (which wasScreenTapped never reports). InputSnapshot builders forward it
  // off-target so FreeInkUI routing clears its pressed-element state.
  bool wasScreenTouchReleased() const;

  // Combined touch interaction for a band of equal rows with caller-supplied
  // geometry — the shared hit-test for lists the theme helpers above do not
  // cover (custom row heights, option prompts, menus). Down = a held
  // tap-candidate is on a row (update the selection highlight); Tap = a tap
  // released on one (activate). rowHeight limits the hit to the top rowHeight
  // px of each step (0 = the full step, no gap band).
  enum class RowTouch : uint8_t { None, Down, Tap };
  RowTouch rowTouch(int& row, int top, int rowStep, int rowCount, int xStart = 0, int xEnd = INT32_MAX,
                    int rowHeight = 0) const;
  // Horizontal variant for side-by-side button pairs (confirmation prompts).
  RowTouch colTouch(int& col, int left, int colStep, int colCount, int yStart, int yEnd, int colWidth = 0) const;

  SwipeDir wasSwipe(int* startX = nullptr, int* startY = nullptr) const;
  // Back = left-to-right swipe anchored at the left edge. Public so swipe-mode
  // page turns (reader) can exclude it from a plain SwipeDir::Right.
  bool wasBackGesture() const;
  // Home-key boards use a short Home-key tap to exit; their bottom-edge swipe
  // is intentionally unused. Other boards retain the bottom-edge Home gesture.
  // The reader menu remains on its existing top-edge gesture and middle tap.
  bool wasHomeGesture() const;
  // Configured one-frame action, independent of the gesture that triggered it.
  HomeButtonAction homeButtonAction() const { return homeAction; }
  // ElementX side-button map: the one-frame action produced by the side
  // buttons (tap / double-tap / hold) for this frame, or Ignore when the map
  // is idle. Read like homeButtonAction(); the frame's action expires on the
  // next update(), and transfer loops defer it the same way.
  HomeButtonAction sideButtonAction() const { return sideAction; }
  // The labelled side button (Up = left, Down = right on the X4 Pro, after
  // the orientation swap) that produced the current sideButtonAction();
  // meaningful only when the action is direction-sensitive (SkipChapter).
  Button sideActionButton() const { return sideActionButton_; }
  // ElementX L+R chord: the one-frame action fired when both side buttons
  // were pressed together, or Ignore. Consumed like homeButtonAction().
  HomeButtonAction sideChordAction() const { return chordAction; }
  void resetHomeButtonInput() const {
    homeButtonInput.reset();
    deferredHomeAction = HomeButtonAction::Ignore;
    // ElementX side-button map: a deferred side/chord action or a mid-press
    // state machine must not survive an activity transition and fire in the
    // new activity.
    deferredSideAction = HomeButtonAction::Ignore;
    deferredChordAction = HomeButtonAction::Ignore;
    sideLeftState = SideButtonState{};
    sideRightState = SideButtonState{};
    firstSideButton = 0xFF;
    chordSuppressedButtons = 0;
  }
  bool wasMenuGesture() const;
  // Bottom-edge up-swipe as the reader-menu gesture (SHOW_READER_MENU's Swipe
  // Up option). Only meaningful on home-key boards, where Home lives on the
  // key and the bottom edge is free; elsewhere the same swipe is the Home
  // gesture and this returns false.
  bool wasReaderMenuSwipeUp() const;
  // Top-edge down-swipe opens the control center on touch boards.
  // ActivityManager consumes it before activity input.
  bool wasLightPanelGesture() const;
  unsigned long getHeldTime() const;
  const GfxRenderer& getRenderer() const { return renderer; }
  Labels mapLabels(const char* back, const char* confirm, const char* previous, const char* next) const;
  // Maps four screen-direction labels onto the two physical front-button roles
  // using the same live-orientation transform as ScreenLeft/Right/Up/Down.
  Labels mapDirectionalLabels(const char* back, const char* confirm, const char* left, const char* right,
                              const char* up, const char* down) const;
  // Returns the raw front button index that was pressed this frame (or -1 if none).
  int getPressedFrontButton() const;

  // True when the control axis is flipped relative to the physical buttons: always on touch boards,
  // or when button-only boards opt in, while the screen is currently INVERTED / LANDSCAPE_CCW.
  [[nodiscard]] bool isNavDirectionSwapped() const;

 private:
  HalGPIO& gpio;
  // Logical-to-physical button mapping depends on what the user is actually looking at: when the
  // screen is rendered rotated, the directional buttons must flip to match. The renderer is the only
  // authority on the *live* orientation (the reader rotates it and restores portrait on exit), so we
  // read it here instead of CrossPointSettings.orientation, which is just the persisted reader
  // preference and stays "rotated" even while portrait UI like home/settings is on screen.
  const GfxRenderer& renderer;

  Button mapScreenDirection(Button button) const;
  Labels mapFrontLabels(const char* back, const char* confirm, const char* left, const char* right) const;
  // ElementX side-button map state: one per physical side button.
  struct SideButtonState {
    enum class Phase : uint8_t { Idle, Held, PendingTap };
    Phase phase = Phase::Idle;
    // Press time in Held; release time in PendingTap (double-tap window).
    unsigned long pressedAt = 0;
    unsigned long nextRepeatAt = 0;
    bool holdFired = false;
  };

  bool mapButton(Button button, bool (HalGPIO::*fn)(uint8_t) const) const;
  // ElementX side-button map: chord detection, then the per-button
  // tap/double-tap/hold state machines. Runs from update(), after the
  // home-key handling, so a chord can suppress the individual edges.
  void updateSideButtonMap() const;
  void updateSideButton(uint8_t hwButton, SideButtonState& state, uint8_t tapAction, uint8_t doubleTapAction,
                        uint8_t holdAction, Button logicalButton, unsigned long now) const;
  void emitSideAction(HomeButtonAction action, Button button) const;
  void fireSideChord(unsigned long now) const;
  // True while a fired chord suppresses this button's edges (side-derived
  // buttons only; front buttons are untouched).
  bool isChordSuppressed(Button button) const;
  // SDK edge classification (fui::edgeSwipe) + the shared decode/held-time
  // bookkeeping; the wrappers below give each edge its board meaning.
  bool wasEdgeSwipe(freeink::ui::ScreenEdge edge) const;
  bool wasTopEdgeDownSwipe() const;
  bool wasBottomEdgeUpSwipe() const;
 public:
  // Reader text sheet: vertical swipe up from the bottom 80 px (gesture::bottomSheetSwipe).
  bool wasBottomSheetSwipe() const;
 private:
  // Fetch the pending swipe (if any) and map both endpoints to logical screen coords
  bool decodeSwipe(int& sx, int& sy, int& ex, int& ey) const;
#if FREEINK_CAP_TOUCH
  bool wasPowerConfirmClick() const;
#endif
  void rememberTouchHeldTime() const;
  void suppressNextRelease(Button button) const;

  mutable RemoteButtonInput remoteInput;
  mutable HomeButtonInput homeButtonInput;
  mutable HomeButtonAction homeAction = HomeButtonAction::Ignore;
  mutable HomeButtonAction deferredHomeAction = HomeButtonAction::Ignore;
  // ElementX side-button map (see updateSideButtonMap): one-shot actions for
  // this frame, plus the per-button tap/double-tap/hold state. The map owns
  // the side buttons only while sideButtonMapActive(); with every map entry
  // at Ignore the legacy layout/long-press paths apply instead.
  mutable HomeButtonAction sideAction = HomeButtonAction::Ignore;
  mutable HomeButtonAction deferredSideAction = HomeButtonAction::Ignore;
  mutable HomeButtonAction chordAction = HomeButtonAction::Ignore;
  mutable HomeButtonAction deferredChordAction = HomeButtonAction::Ignore;
  mutable Button sideActionButton_ = Button::Confirm;
  mutable SideButtonState sideLeftState{};
  mutable SideButtonState sideRightState{};
  // First side-button press of a possible L+R chord (HalGPIO index, 0xFF = none).
  mutable unsigned long firstSidePressAt = 0;
  mutable uint8_t firstSideButton = 0xFF;
  // Bitmask over HalGPIO indices whose press/release edges a fired chord
  // suppresses for the rest of that press cycle.
  mutable uint8_t chordSuppressedButtons = 0;
  mutable bool touchHeldOverrideValid = false;
  mutable unsigned long touchHeldOverrideMs = 0;
  mutable unsigned long touchHeldOverrideAt = 0;
  mutable uint16_t longPressFiredButtons = 0;
  mutable uint16_t suppressedReleaseButtons = 0;
#if FREEINK_CAP_TOUCH
  bool powerConfirmClickFrame = false;
#endif
};
