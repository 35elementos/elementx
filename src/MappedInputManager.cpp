#include "MappedInputManager.h"
#include "GestureMap.h"

#include <BoardConfig.h>
#include <FreeInkUICore.h>
#include <GfxRenderer.h>
#include <HalHaptics.h>

#include <algorithm>
#include <cstdlib>

#include "CrossPointSettings.h"
#include "components/HeaderBackTapTarget.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
// ElementX light-shortcut hub: holding Home toggles the frontlight when the
// hub switch is on and the hold is not bound to another action. A hold the
// user bound to something else keeps that action; with the switch off, an
// unbound hold stays unbound instead of toggling the light. The hub screen
// exists only on the X4 Pro, so only there may an unbound hold gain the
// light toggle; elsewhere the hold keeps exactly what the user configured
// (Ignore by default), with no unreachable switch behind it.
HomeButtonAction homeLongPressAction() {
  const auto configured = static_cast<HomeButtonAction>(SETTINGS.homeButtonLongPressAction);
  if (!BoardConfig::isX4Pro()) return configured;
  if (configured != HomeButtonAction::Ignore && configured != HomeButtonAction::ToggleFrontlight) return configured;
  return SETTINGS.lightShortcutHomeHoldEnabled ? HomeButtonAction::ToggleFrontlight : HomeButtonAction::Ignore;
}
}  // namespace

void MappedInputManager::update(const bool deferHomeButtonAction) const {
  remoteInput.reset();
  gpio.update();
  const bool pagePressed =
      SETTINGS.vibration == CrossPointSettings::VIBRATION_TOUCH_PAGE && gpio.wasCapacitivePagePressed();
  HalHaptics::feedback(SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF, pagePressed, SETTINGS.hapticIntensity);
  homeAction = HomeButtonAction::Ignore;
  sideAction = HomeButtonAction::Ignore;
  chordAction = HomeButtonAction::Ignore;
  if (gpio.hasHomeKey()) {
    homeAction = homeButtonInput.update(
        millis(), gpio.wasHomeKeyTapped(), gpio.wasHomeKeyLongPressed(), wasSwipe() != SwipeDir::None,
        gpio.wasHomeKeyPressed(), static_cast<HomeButtonAction>(SETTINGS.homeButtonTapAction),
        static_cast<HomeButtonAction>(SETTINGS.homeButtonDoubleTapAction), homeLongPressAction());
    if (gpio.wasHomeKeyLongPressed() && homeAction != HomeButtonAction::Ignore) {
      HalHaptics::longPress(SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF, SETTINGS.hapticIntensity);
    } else if (homeAction != HomeButtonAction::Ignore) {
      HalHaptics::feedback(SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF, true, SETTINGS.hapticIntensity);
    }
  }
  // Touch boards without a home key: a short power click can carry a reader
  // shortcut (see SHORT_PWRBTN).
  if (homeAction == HomeButtonAction::Ignore && mapButton(Button::Power, &HalGPIO::wasReleased)) {
    switch (SETTINGS.shortPwrBtn) {
      case CrossPointSettings::PWR_BOOKMARK:
        homeAction = HomeButtonAction::Bookmark;
        break;
      case CrossPointSettings::PWR_SYNC:
        homeAction = HomeButtonAction::Sync;
        break;
      case CrossPointSettings::PWR_READER_MENU:
        homeAction = HomeButtonAction::ReaderMenu;
        break;
      default:
        break;
    }
  }
  // ElementX side-button map (tap / double-tap / hold per side button, plus
  // the L+R chord). Runs after the home-key handling so a chord can suppress
  // the individual edges for this frame; the deferral below then applies to
  // the map actions exactly like it does to the home action.
  updateSideButtonMap();
  if (deferHomeButtonAction) {
    // Keep the first action observed during a synchronous transfer. Home must
    // still be visible now so the transfer can cancel and unwind promptly.
    if (homeAction != HomeButtonAction::Ignore && deferredHomeAction == HomeButtonAction::Ignore) {
      deferredHomeAction = homeAction;
    }
    if (sideAction != HomeButtonAction::Ignore && deferredSideAction == HomeButtonAction::Ignore) {
      deferredSideAction = sideAction;
    }
    if (chordAction != HomeButtonAction::Ignore && deferredChordAction == HomeButtonAction::Ignore) {
      deferredChordAction = chordAction;
    }
  } else {
    if (deferredHomeAction != HomeButtonAction::Ignore) {
      homeAction = deferredHomeAction;
      deferredHomeAction = HomeButtonAction::Ignore;
    }
    if (deferredSideAction != HomeButtonAction::Ignore) {
      sideAction = deferredSideAction;
      deferredSideAction = HomeButtonAction::Ignore;
    }
    if (deferredChordAction != HomeButtonAction::Ignore) {
      chordAction = deferredChordAction;
      deferredChordAction = HomeButtonAction::Ignore;
    }
  }
  for (uint8_t value = 0; value <= static_cast<uint8_t>(Button::ScreenDown); ++value) {
    if (!isPressed(static_cast<Button>(value))) longPressFiredButtons &= ~(1u << value);
  }
}

namespace {
// ElementX side-button map timing. The hold threshold matches
// ReaderUtils::SKIP_HOLD_MS (the legacy long-press threshold) so a hold
// feels the same as before; the chord window is the longest gap that still
// reads as pressing both buttons "together". The font-size repeat is deliberately
// slower than one step's cost (~1 s: re-pagination, settings save, full
// e-ink repaint), so a sustained hold settles one step at a time instead of
// firing the next step the moment the previous render completes.
constexpr unsigned long SIDE_BUTTON_HOLD_MS = 700;
constexpr unsigned long SIDE_BUTTON_CHORD_WINDOW_MS = 300;
constexpr unsigned long SIDE_BUTTON_FONT_REPEAT_MS = 1200;
}  // namespace

void MappedInputManager::emitSideAction(const HomeButtonAction action, const Button button) const {
  if (action == HomeButtonAction::Ignore) return;
  // First action of the frame wins: two side machines can emit in the same
  // frame (both buttons released together, or a font repeat landing on a tap),
  // and overwriting would silently drop the first one.
  if (sideAction != HomeButtonAction::Ignore) return;
  sideAction = action;
  sideActionButton_ = button;
}

void MappedInputManager::fireSideChord(const unsigned long /*now*/) const {
  chordAction = static_cast<HomeButtonAction>(SETTINGS.sideChordAction);
  chordSuppressedButtons = static_cast<uint8_t>((1u << HalGPIO::BTN_UP) | (1u << HalGPIO::BTN_DOWN));
  sideLeftState = SideButtonState{};
  sideRightState = SideButtonState{};
  firstSideButton = 0xFF;
  HalHaptics::feedback(SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF, true, SETTINGS.hapticIntensity);
}

bool MappedInputManager::isChordSuppressed(const Button button) const {
  if (chordSuppressedButtons == 0) return false;
  switch (button) {
    case Button::Up:
    case Button::Down:
    case Button::PageBack:
    case Button::PageForward:
    case Button::NavNext:
    case Button::NavPrevious:
      return true;
    default:
      return false;
  }
}

void MappedInputManager::updateSideButtonMap() const {
  if (!SETTINGS.sideButtonMapConfigured()) {
    sideLeftState = SideButtonState{};
    sideRightState = SideButtonState{};
    firstSideButton = 0xFF;
    chordSuppressedButtons = 0;
    return;
  }
  const unsigned long now = millis();
  const bool upPressed = gpio.wasPressed(HalGPIO::BTN_UP);
  const bool downPressed = gpio.wasPressed(HalGPIO::BTN_DOWN);
  const bool upHeld = gpio.isPressed(HalGPIO::BTN_UP);
  const bool downHeld = gpio.isPressed(HalGPIO::BTN_DOWN);
  if (!upHeld && !downHeld) {
    // Press cycle over: release the chord suppression and chord memory.
    chordSuppressedButtons = 0;
    firstSideButton = 0xFF;
  } else if (chordSuppressedButtons == 0 &&
             SETTINGS.sideChordAction != static_cast<uint8_t>(HomeButtonAction::Ignore)) {
    if (upPressed && downPressed) {
      fireSideChord(now);
    } else if (upPressed && downHeld) {
      if (firstSideButton == HalGPIO::BTN_DOWN && now - firstSidePressAt <= SIDE_BUTTON_CHORD_WINDOW_MS) {
        fireSideChord(now);
      } else {
        firstSideButton = HalGPIO::BTN_UP;
        firstSidePressAt = now;
      }
    } else if (downPressed && upHeld) {
      if (firstSideButton == HalGPIO::BTN_UP && now - firstSidePressAt <= SIDE_BUTTON_CHORD_WINDOW_MS) {
        fireSideChord(now);
      } else {
        firstSideButton = HalGPIO::BTN_DOWN;
        firstSidePressAt = now;
      }
    } else if (upPressed) {
      firstSideButton = HalGPIO::BTN_UP;
      firstSidePressAt = now;
    } else if (downPressed) {
      firstSideButton = HalGPIO::BTN_DOWN;
      firstSidePressAt = now;
    }
  }
  // The stock page-turn path swaps the two side buttons in inverted portrait
  // and CCW landscape (isNavDirectionSwapped); the map follows the same swap
  // so the Settings labels name the physical side the user actually presses.
  // The chord is symmetric and needs no swap.
  const bool swapped = isNavDirectionSwapped();
  updateSideButton(HalGPIO::BTN_UP, sideLeftState, swapped ? SETTINGS.sideRightTapAction : SETTINGS.sideLeftTapAction,
                   swapped ? SETTINGS.sideRightDoubleTapAction : SETTINGS.sideLeftDoubleTapAction,
                   swapped ? SETTINGS.sideRightHoldAction : SETTINGS.sideLeftHoldAction,
                   swapped ? Button::Down : Button::Up, now);
  updateSideButton(
      HalGPIO::BTN_DOWN, sideRightState, swapped ? SETTINGS.sideLeftTapAction : SETTINGS.sideRightTapAction,
      swapped ? SETTINGS.sideLeftDoubleTapAction : SETTINGS.sideRightDoubleTapAction,
      swapped ? SETTINGS.sideLeftHoldAction : SETTINGS.sideRightHoldAction, swapped ? Button::Up : Button::Down, now);
}

void MappedInputManager::updateSideButton(const uint8_t hwButton, SideButtonState& state, const uint8_t tapAction,
                                          const uint8_t doubleTapAction, const uint8_t holdAction, const Button button,
                                          const unsigned long now) const {
  if (chordSuppressedButtons != 0) {
    state = SideButtonState{};
    return;
  }
  const bool pressed = gpio.wasPressed(hwButton);
  const bool released = gpio.wasReleased(hwButton);
  switch (state.phase) {
    case SideButtonState::Phase::Idle:
      if (pressed) {
        state.phase = SideButtonState::Phase::Held;
        state.pressedAt = now;
        state.holdFired = false;
        state.nextRepeatAt = now + SIDE_BUTTON_HOLD_MS;
      }
      break;
    case SideButtonState::Phase::Held:
      // A hold fires even when the release lands on the same frame, so the
      // release edge is never left dangling with the state still Held.
      if (!state.holdFired && holdAction != static_cast<uint8_t>(HomeButtonAction::Ignore) &&
          now - state.pressedAt >= SIDE_BUTTON_HOLD_MS) {
        emitSideAction(static_cast<HomeButtonAction>(holdAction), button);
        state.holdFired = true;
        state.nextRepeatAt = now + SIDE_BUTTON_FONT_REPEAT_MS;
        HalHaptics::feedback(SETTINGS.vibration != CrossPointSettings::VIBRATION_OFF, true, SETTINGS.hapticIntensity);
        if (released) state = SideButtonState{};
        break;
      }
      if (released) {
        if (state.holdFired) {
          state = SideButtonState{};
        } else if (now - state.pressedAt >= SIDE_BUTTON_HOLD_MS) {
          // Held past the hold threshold with hold = Ignore: this was a
          // deliberately empty hold, not a tap — drop it instead of
          // falling through to the tap action.
          state = SideButtonState{};
        } else if (doubleTapAction != static_cast<uint8_t>(HomeButtonAction::Ignore)) {
          // Wait out the double-tap window before committing to the tap.
          state.phase = SideButtonState::Phase::PendingTap;
          state.pressedAt = now;  // release time: the window runs from here.
        } else {
          emitSideAction(static_cast<HomeButtonAction>(tapAction), button);
          state = SideButtonState{};
        }
        break;
      }
      if (state.holdFired &&
          (holdAction == static_cast<uint8_t>(HomeButtonAction::FontSizeUp) ||
           holdAction == static_cast<uint8_t>(HomeButtonAction::FontSizeDown)) &&
          static_cast<int32_t>(now - state.nextRepeatAt) >= 0) {
        // Font size is the only hold action that repeats while held.
        emitSideAction(static_cast<HomeButtonAction>(holdAction), button);
        state.nextRepeatAt = now + SIDE_BUTTON_FONT_REPEAT_MS;
      }
      break;
    case SideButtonState::Phase::PendingTap:
      if (pressed) {
        emitSideAction(static_cast<HomeButtonAction>(doubleTapAction), button);
        state = SideButtonState{};
      } else if (now - state.pressedAt >= HomeButtonInput::DOUBLE_TAP_MS) {
        emitSideAction(static_cast<HomeButtonAction>(tapAction), button);
        state = SideButtonState{};
      }
      break;
  }
}

bool MappedInputManager::isNavDirectionSwapped() const {
  // Touch boards always follow the rendered orientation; button-only boards keep the user toggle.
  // Home and settings render in portrait, so neither path swaps them.
  const auto orientation = renderer.getOrientation();
  return (gpio.hasTouch() || SETTINGS.frontButtonFollowOrientation) &&
         (orientation == GfxRenderer::PortraitInverted || orientation == GfxRenderer::LandscapeCounterClockwise);
}

MappedInputManager::Button MappedInputManager::mapScreenDirection(const Button button) const {
  // Rows follow GfxRenderer::Orientation's declared order.
  static constexpr Button directions[][4] = {
      {Button::Left, Button::Right, Button::Up, Button::Down},
      {Button::Down, Button::Up, Button::Left, Button::Right},
      {Button::Right, Button::Left, Button::Down, Button::Up},
      {Button::Up, Button::Down, Button::Right, Button::Left},
  };

  uint8_t direction = 0;
  switch (button) {
    case Button::ScreenLeft:
      direction = 0;
      break;
    case Button::ScreenRight:
      direction = 1;
      break;
    case Button::ScreenUp:
      direction = 2;
      break;
    case Button::ScreenDown:
      direction = 3;
      break;
    default:
      return button;
  }

  const uint8_t orientation =
      SETTINGS.frontButtonFollowOrientation ? static_cast<uint8_t>(renderer.getOrientation()) : 0;
  return directions[orientation][direction];
}

bool MappedInputManager::mapButton(const Button button, bool (HalGPIO::*fn)(uint8_t) const) const {
  const auto sideLayout = SETTINGS.sideButtonLayout;

  switch (button) {
    case Button::Back:
      // Logical Back maps to user-configured front button.
      return (gpio.*fn)(SETTINGS.frontButtonBack);
    case Button::Confirm:
      // Logical Confirm maps to user-configured front button.
      return (gpio.*fn)(SETTINGS.frontButtonConfirm);
    case Button::Left:
      // Logical Left maps to user-configured front button.
      return (gpio.*fn)(SETTINGS.frontButtonLeft);
    case Button::Right:
      // Logical Right maps to user-configured front button.
      return (gpio.*fn)(SETTINGS.frontButtonRight);
    case Button::Up:
      // Side buttons remain fixed for Up/Down.
      return (gpio.*fn)(HalGPIO::BTN_UP);
    case Button::Down:
      // Side buttons remain fixed for Up/Down.
      return (gpio.*fn)(HalGPIO::BTN_DOWN);
    case Button::Power:
      // Power button bypasses remapping.
      return (gpio.*fn)(HalGPIO::BTN_POWER);
    case Button::PageBack:
      // Reader page navigation uses side buttons and can be swapped via settings.
      switch (sideLayout) {
        case CrossPointSettings::PREV_NEXT:
          return (gpio.*fn)(isNavDirectionSwapped() ? HalGPIO::BTN_DOWN : HalGPIO::BTN_UP);
        case CrossPointSettings::NEXT_PREV:
          return (gpio.*fn)(isNavDirectionSwapped() ? HalGPIO::BTN_UP : HalGPIO::BTN_DOWN);
        case CrossPointSettings::PREV_PREV:
          return (gpio.*fn)(HalGPIO::BTN_UP) || (gpio.*fn)(HalGPIO::BTN_DOWN);
        case CrossPointSettings::NEXT_NEXT:
        case CrossPointSettings::SIDE_BUTTONS_DISABLED:
        default:
          return false;
      }
    case Button::PageForward:
      // Reader page navigation uses side buttons and can be swapped via settings.
      switch (sideLayout) {
        case CrossPointSettings::PREV_NEXT:
          return (gpio.*fn)(isNavDirectionSwapped() ? HalGPIO::BTN_UP : HalGPIO::BTN_DOWN);
        case CrossPointSettings::NEXT_PREV:
          return (gpio.*fn)(isNavDirectionSwapped() ? HalGPIO::BTN_DOWN : HalGPIO::BTN_UP);
        case CrossPointSettings::NEXT_NEXT:
          return (gpio.*fn)(HalGPIO::BTN_UP) || (gpio.*fn)(HalGPIO::BTN_DOWN);
        case CrossPointSettings::PREV_PREV:
        case CrossPointSettings::SIDE_BUTTONS_DISABLED:
        default:
          return false;
      }
    case Button::NavNext:
      // Logical "next item" navigation: side Down + front Right, with the control axis flipped in
      // INVERTED / LANDSCAPE_CCW under the live orientation policy, matching the rotated hint labels.
      return isNavDirectionSwapped() ? (mapButton(Button::Up, fn) || mapButton(Button::Left, fn))
                                     : (mapButton(Button::Down, fn) || mapButton(Button::Right, fn));
    case Button::NavPrevious:
      // Logical "previous item" navigation: side Up + front Left, axis-flipped in the same orientations.
      return isNavDirectionSwapped() ? (mapButton(Button::Down, fn) || mapButton(Button::Right, fn))
                                     : (mapButton(Button::Up, fn) || mapButton(Button::Left, fn));
    case Button::ScreenLeft:
    case Button::ScreenRight:
    case Button::ScreenUp:
    case Button::ScreenDown:
      return mapButton(mapScreenDirection(button), fn);
  }

  return false;
}

namespace {
constexpr unsigned long TOUCH_DOWN_SELECT_DELAY_MS = 90;
constexpr unsigned long TOUCH_HELD_OVERRIDE_WINDOW_MS = 250;
}  // namespace

bool MappedInputManager::hasTouch() const { return gpio.hasTouch(); }

void MappedInputManager::rememberTouchHeldTime() const {
  touchHeldOverrideValid = true;
  touchHeldOverrideMs = gpio.lastTouchHeldMs();
  touchHeldOverrideAt = millis();
}

bool MappedInputManager::wasScreenTapped(int& x, int& y) const {
  float nx = 0.0f;
  float ny = 0.0f;
  if (!gpio.wasTouchTap(nx, ny)) return false;
  int tapX = 0;
  int tapY = 0;
  renderer.tapToLogical(nx, ny, tapX, tapY);
  // A tap on the header back button is Button::Back (wasBackGesture), not a
  // screen tap: screens that route every tap (the keyboard's key router)
  // would otherwise swallow it before their Back check.
  if (HeaderBackTapTarget::contains(tapX, tapY)) return false;
  x = tapX;
  y = tapY;
  rememberTouchHeldTime();
  return true;
}

bool MappedInputManager::wasScreenTouchPressed(int& x, int& y) const {
  float nx = 0.0f;
  float ny = 0.0f;
  if (!gpio.wasTouchDown(nx, ny)) return false;
  renderer.tapToLogical(nx, ny, x, y);
  return true;
}

bool MappedInputManager::wasScreenTouchDown(int& x, int& y) const {
  float nx = 0.0f;
  float ny = 0.0f;
  unsigned long heldMs = 0;
  if (!gpio.isTouchTapCandidate(nx, ny, heldMs)) return false;
  if (heldMs < TOUCH_DOWN_SELECT_DELAY_MS) return false;
  renderer.tapToLogical(nx, ny, x, y);
  return true;
}

bool MappedInputManager::wasScreenLongPress(int& x, int& y) const {
  float nx = 0.0f;
  float ny = 0.0f;
  if (!gpio.wasTouchLongPress(nx, ny)) return false;
  // Consuming the long-press implies acting on it: suppress the rest of the
  // contact so the finger lift can't also tap whatever the action opened.
  gpio.suppressTouchContact();
  renderer.tapToLogical(nx, ny, x, y);
  return true;
}

bool MappedInputManager::isScreenTouchHeld(int& x, int& y) const {
  // Live contact position while the finger is down (no tap-slop gate) — drag tracking.
  float nx = 0.0f;
  float ny = 0.0f;
  if (!gpio.isTouchHeldAt(nx, ny)) return false;
  renderer.tapToLogical(nx, ny, x, y);
  return true;
}

bool MappedInputManager::wasPinch(float& scale) const { return gpio.wasPinch(scale); }

bool MappedInputManager::wasScreenTouchReleased() const { return gpio.wasTouchReleased(); }

MappedInputManager::RowTouch MappedInputManager::rowTouch(int& row, const int top, const int rowStep,
                                                          const int rowCount, const int xStart, const int xEnd,
                                                          const int rowHeight) const {
  if (rowStep <= 0 || rowCount <= 0) return RowTouch::None;
  const auto hit = [&](const int x, const int y) {
    if (x < xStart || x >= xEnd || y < top) return false;
    const int r = (y - top) / rowStep;
    if (r >= rowCount) return false;
    if (rowHeight > 0 && (y - top) % rowStep >= rowHeight) return false;
    row = r;
    return true;
  };
  int x = 0;
  int y = 0;
  if (wasScreenTouchDown(x, y) && hit(x, y)) return RowTouch::Down;
  if (wasScreenTapped(x, y) && hit(x, y)) return RowTouch::Tap;
  return RowTouch::None;
}

MappedInputManager::RowTouch MappedInputManager::colTouch(int& col, const int left, const int colStep,
                                                          const int colCount, const int yStart, const int yEnd,
                                                          const int colWidth) const {
  if (colStep <= 0 || colCount <= 0) return RowTouch::None;
  const auto hit = [&](const int x, const int y) {
    if (y < yStart || y >= yEnd || x < left) return false;
    const int c = (x - left) / colStep;
    if (c >= colCount) return false;
    if (colWidth > 0 && (x - left) % colStep >= colWidth) return false;
    col = c;
    return true;
  };
  int x = 0;
  int y = 0;
  if (wasScreenTouchDown(x, y) && hit(x, y)) return RowTouch::Down;
  if (wasScreenTapped(x, y) && hit(x, y)) return RowTouch::Tap;
  return RowTouch::None;
}

bool MappedInputManager::decodeSwipe(int& sx, int& sy, int& ex, int& ey) const {
  float nxs = 0.0f;
  float nys = 0.0f;
  float nxe = 0.0f;
  float nye = 0.0f;
  if (!gpio.wasSwipe(nxs, nys, nxe, nye)) return false;
  renderer.tapToLogical(nxs, nys, sx, sy);
  renderer.tapToLogical(nxe, nye, ex, ey);
  return true;
}

MappedInputManager::SwipeDir MappedInputManager::wasSwipe(int* startX, int* startY) const {
  int sx = 0;
  int sy = 0;
  int ex = 0;
  int ey = 0;
  if (!decodeSwipe(sx, sy, ex, ey)) return SwipeDir::None;
  if (startX) *startX = sx;
  if (startY) *startY = sy;
  switch (fui::swipeDirection(sx, sy, ex, ey)) {
    case fui::SwipeDir::Left:
      return SwipeDir::Left;
    case fui::SwipeDir::Right:
      return SwipeDir::Right;
    case fui::SwipeDir::Up:
      return SwipeDir::Up;
    case fui::SwipeDir::Down:
      return SwipeDir::Down;
    default:
      return SwipeDir::None;
  }
}

// Edge classification (which swipe counts as an edge gesture) lives in the
// SDK; only the MEANING of each edge — back, menu, home, light panel, and the
// home-key remap — is decided here.
bool MappedInputManager::wasEdgeSwipe(const freeink::ui::ScreenEdge edge) const {
  int sx = 0;
  int sy = 0;
  int ex = 0;
  int ey = 0;
  if (!decodeSwipe(sx, sy, ex, ey)) return false;
  const bool hit = fui::edgeSwipe(edge, sx, sy, ex, ey, renderer.getScreenWidth(), renderer.getScreenHeight());
  if (hit) rememberTouchHeldTime();
  return hit;
}

bool MappedInputManager::wasBackGesture() const {
  // Tap on the header back button (rect recorded by BaseTheme::drawHeader;
  // empty on screens without one). Folded into Button::Back alongside the
  // swipe so every activity's existing Back handling picks it up.
  float nx = 0.0f;
  float ny = 0.0f;
  if (gpio.wasTouchTap(nx, ny)) {
    int tapX = 0;
    int tapY = 0;
    renderer.tapToLogical(nx, ny, tapX, tapY);
    if (HeaderBackTapTarget::contains(tapX, tapY)) {
      rememberTouchHeldTime();
      return true;
    }
  }
  // Back = left-to-right swipe starting near the left edge. Edge-anchored so that
  // mid-screen horizontal swipes stay available to activities that consume
  // SwipeDir::Left/Right (e.g. percent selection, image viewer).
  return wasEdgeSwipe(fui::ScreenEdge::Left);
}

bool MappedInputManager::wasTopEdgeDownSwipe() const {
  // The pull-down may not start inside the top-right bookmark corner (see GestureMap.h).
  int sx = 0, sy = 0, ex = 0, ey = 0;
  if (!decodeSwipe(sx, sy, ex, ey)) return false;
  if (!gesture::pullDownMayStart(renderer.getScreenWidth(), renderer.getScreenHeight(), sx, sy)) return false;
  return wasEdgeSwipe(fui::ScreenEdge::Top);
}

bool MappedInputManager::wasBottomSheetSwipe() const {
  int sx = 0, sy = 0, ex = 0, ey = 0;
  if (!decodeSwipe(sx, sy, ex, ey)) return false;
  const bool hit = gesture::bottomSheetSwipe(renderer.getScreenWidth(), renderer.getScreenHeight(), sx, sy, ex, ey);
  if (hit) rememberTouchHeldTime();
  return hit;
}

bool MappedInputManager::wasBottomEdgeUpSwipe() const { return wasEdgeSwipe(fui::ScreenEdge::Bottom); }

bool MappedInputManager::wasMenuGesture() const { return wasTopEdgeDownSwipe(); }

bool MappedInputManager::wasReaderMenuSwipeUp() const { return gpio.hasHomeKey() && wasBottomEdgeUpSwipe(); }

bool MappedInputManager::wasHomeGesture() const {
  // A chord or side-button action mapped to Home counts as a Home gesture,
  // exactly like the home key's own Home action.
  if (chordAction == HomeButtonAction::Home || sideAction == HomeButtonAction::Home) return true;
  return gpio.hasHomeKey() ? homeAction == HomeButtonAction::Home : wasBottomEdgeUpSwipe();
}

bool MappedInputManager::wasLightPanelGesture() const { return wasTopEdgeDownSwipe(); }

#if FREEINK_CAP_TOUCH
bool MappedInputManager::wasPowerConfirmClick() const {
  if (!gpio.hasTouch() || SETTINGS.shortPwrBtn != CrossPointSettings::SHORT_PWRBTN::PWR_CONFIRM) return false;
  // Wait out the X4 Pro's frontlight double-click window before treating its
  // first release as Confirm. With the shortcut disabled, and on other touch
  // boards, the release counts directly.
  if (BoardConfig::isX4Pro() && SETTINGS.doubleClickPwrLight) return powerConfirmClickFrame;
  return gpio.wasReleased(HalGPIO::BTN_POWER) && gpio.getPowerButtonHeldTime() <= SETTINGS.getPowerButtonDuration();
}
#endif

bool MappedInputManager::injectRemoteClick(const RemoteButton button) {
  if (gpio.wasAnyPressed() || gpio.wasAnyReleased() || isPressed(Button::Confirm) || isPressed(Button::Back))
    return false;
  return remoteInput.click(button);
}

bool MappedInputManager::wasPressed(const Button button) const {
  if (isChordSuppressed(button)) return false;
  if (button == Button::Confirm && remoteInput.button == RemoteButton::Confirm) return true;
  if (button == Button::Back && remoteInput.button == RemoteButton::Back) return true;
  if ((button == Button::NavNext || button == Button::Right) && remoteInput.button == RemoteButton::Next) return true;
  if ((button == Button::NavPrevious || button == Button::Left) && remoteInput.button == RemoteButton::Previous)
    return true;
  if (button == Button::Confirm && homeAction == HomeButtonAction::Confirm) return true;
  if (button == Button::Confirm &&
      (chordAction == HomeButtonAction::Confirm || sideAction == HomeButtonAction::Confirm))
    return true;
  if (button == Button::Back && wasBackGesture()) return true;
  // A home-key, chord, or side-button action mapped to Back counts as a Back
  // press, mirroring the Confirm wiring above.
  if (button == Button::Back && (homeAction == HomeButtonAction::Back || chordAction == HomeButtonAction::Back ||
                                 sideAction == HomeButtonAction::Back))
    return true;
#if FREEINK_CAP_TOUCH
  if (button == Button::Confirm && wasPowerConfirmClick()) return true;
#endif
  return mapButton(button, &HalGPIO::wasPressed);
}

bool MappedInputManager::wasReleased(const Button button) const {
  if (isChordSuppressed(button)) return false;
  if (button == Button::Confirm && remoteInput.button == RemoteButton::Confirm) return true;
  if (button == Button::Back && remoteInput.button == RemoteButton::Back) return true;
  if ((button == Button::NavNext || button == Button::Right) && remoteInput.button == RemoteButton::Next) return true;
  if ((button == Button::NavPrevious || button == Button::Left) && remoteInput.button == RemoteButton::Previous)
    return true;
  if (button == Button::Confirm && homeAction == HomeButtonAction::Confirm) return true;
  if (button == Button::Confirm &&
      (chordAction == HomeButtonAction::Confirm || sideAction == HomeButtonAction::Confirm))
    return true;
  if (button == Button::Back && wasBackGesture()) return true;
  if (button == Button::Back && (homeAction == HomeButtonAction::Back || chordAction == HomeButtonAction::Back ||
                                 sideAction == HomeButtonAction::Back))
    return true;
#if FREEINK_CAP_TOUCH
  if (button == Button::Confirm && wasPowerConfirmClick()) return true;
#endif
  return mapButton(button, &HalGPIO::wasReleased);
}

bool MappedInputManager::wasLongPressed(const Button button, const unsigned long thresholdMs) const {
  if (isChordSuppressed(button)) return false;
  if (!isPressed(button)) return false;
  const uint16_t bit = 1u << static_cast<uint8_t>(button);
  if ((longPressFiredButtons & bit) != 0 || getHeldTime() < thresholdMs) return false;
  longPressFiredButtons |= bit;
  suppressNextRelease(button);
  if (mapButton(button, &HalGPIO::isCapacitivePagePressed)) {
    HalHaptics::longPress(SETTINGS.vibration == CrossPointSettings::VIBRATION_TOUCH_PAGE, SETTINGS.hapticIntensity);
  }
  return true;
}

void MappedInputManager::suppressNextRelease(const Button button) const {
  suppressedReleaseButtons |= 1u << static_cast<uint8_t>(button);
}

bool MappedInputManager::consumeSuppressedRelease() const {
  uint16_t released = 0;
  for (uint8_t value = 0; value <= static_cast<uint8_t>(Button::ScreenDown); ++value) {
    const uint16_t bit = 1u << value;
    if ((suppressedReleaseButtons & bit) != 0 && mapButton(static_cast<Button>(value), &HalGPIO::wasReleased)) {
      released |= bit;
    }
  }
  suppressedReleaseButtons &= ~released;
  return released != 0;
}

bool MappedInputManager::isPressed(const Button button) const { return mapButton(button, &HalGPIO::isPressed); }

unsigned long MappedInputManager::getHeldTime() const {
  // A mapped action has its own meaning, independent of the contact duration.
  if (hasRemoteClick() || homeAction != HomeButtonAction::Ignore || chordAction != HomeButtonAction::Ignore ||
      sideAction != HomeButtonAction::Ignore)
    return 0;
  if (!gpio.wasAnyPressed() && !gpio.wasAnyReleased() && touchHeldOverrideValid &&
      millis() - touchHeldOverrideAt <= TOUCH_HELD_OVERRIDE_WINDOW_MS) {
    return touchHeldOverrideMs;
  }
  touchHeldOverrideValid = false;
  return gpio.getHeldTime();
}

MappedInputManager::Labels MappedInputManager::mapLabels(const char* back, const char* confirm, const char* previous,
                                                         const char* next) const {
  // Swap previous/next labels to match the page turn direction swap in INVERTED and LANDSCAPE_CCW.
  const bool swapLabels = isNavDirectionSwapped();
  const char* leftLabel = swapLabels ? next : previous;
  const char* rightLabel = swapLabels ? previous : next;

  return mapFrontLabels(back, confirm, leftLabel, rightLabel);
}

MappedInputManager::Labels MappedInputManager::mapDirectionalLabels(const char* back, const char* confirm,
                                                                    const char* left, const char* right, const char* up,
                                                                    const char* down) const {
  const auto labelForButton = [&](const Button rawButton) {
    if (mapScreenDirection(Button::ScreenLeft) == rawButton) return left;
    if (mapScreenDirection(Button::ScreenRight) == rawButton) return right;
    if (mapScreenDirection(Button::ScreenUp) == rawButton) return up;
    if (mapScreenDirection(Button::ScreenDown) == rawButton) return down;
    return "";
  };
  return mapFrontLabels(back, confirm, labelForButton(Button::Left), labelForButton(Button::Right));
}

MappedInputManager::Labels MappedInputManager::mapFrontLabels(const char* back, const char* confirm, const char* left,
                                                              const char* right) const {
  // Build the label order based on the configured hardware mapping.
  auto labelForHardware = [&](uint8_t hw) -> const char* {
    // Compare against configured logical roles and return the matching label.
    if (hw == SETTINGS.frontButtonBack) {
      return back;
    }
    if (hw == SETTINGS.frontButtonConfirm) {
      return confirm;
    }
    if (hw == SETTINGS.frontButtonLeft) {
      return left;
    }
    if (hw == SETTINGS.frontButtonRight) {
      return right;
    }
    return "";
  };

  return {labelForHardware(HalGPIO::BTN_BACK), labelForHardware(HalGPIO::BTN_CONFIRM),
          labelForHardware(HalGPIO::BTN_LEFT), labelForHardware(HalGPIO::BTN_RIGHT)};
}

int MappedInputManager::getPressedFrontButton() const {
  // Scan the raw front buttons in hardware order.
  // This bypasses remapping so the remap activity can capture physical presses.
  if (gpio.wasPressed(HalGPIO::BTN_BACK)) {
    return HalGPIO::BTN_BACK;
  }
  if (gpio.wasPressed(HalGPIO::BTN_CONFIRM)) {
    return HalGPIO::BTN_CONFIRM;
  }
  if (gpio.wasPressed(HalGPIO::BTN_LEFT)) {
    return HalGPIO::BTN_LEFT;
  }
  if (gpio.wasPressed(HalGPIO::BTN_RIGHT)) {
    return HalGPIO::BTN_RIGHT;
  }
  return -1;
}
