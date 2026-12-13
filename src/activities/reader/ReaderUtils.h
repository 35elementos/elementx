#pragma once

#include "util/NightLight.h"

#include "GestureMap.h"

#include <CrossPointSettings.h>
#include <FreeInkUICore.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <string_view>

#include "HapticFeedback.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "fontIds.h"
#include "util/SlideSwitch.h"

namespace ReaderUtils {

constexpr unsigned long GO_HOME_MS = 1000;
constexpr unsigned long GO_BACK_OR_HOME_MS = GO_HOME_MS;
constexpr unsigned long SKIP_HOLD_MS = 700;
constexpr unsigned long BOOKMARK_HOLD_MS = 400;
constexpr unsigned long TRANSIENT_MESSAGE_DURATION_MS = 2500;

inline bool gestureAllowsSwipe(const uint8_t gesture) {
  return gesture == CrossPointSettings::TAP_AND_SWIPE || gesture == CrossPointSettings::SWIPE_ONLY;
}

inline bool gestureAllowsTap(const uint8_t gesture) {
  return gesture == CrossPointSettings::TAP_AND_SWIPE || gesture == CrossPointSettings::TAP_ONLY ||
         gesture == CrossPointSettings::INVERTED_TAP;
}

inline bool isRtlBookLanguage(std::string_view tag) {
  if (tag.size() < 2 || (tag.size() > 2 && tag[2] != '-' && tag[2] != '_')) return false;
  const auto first = std::tolower(static_cast<unsigned char>(tag[0]));
  const auto second = std::tolower(static_cast<unsigned char>(tag[1]));
  return (first == 'h' && second == 'e') || (first == 'i' && second == 'w') || (first == 'a' && second == 'r') ||
         (first == 'f' && second == 'a');
}

inline void applyOrientation(GfxRenderer& renderer, const uint8_t orientation) {
  switch (orientation) {
    case CrossPointSettings::ORIENTATION::PORTRAIT:
      renderer.setOrientation(GfxRenderer::Orientation::Portrait);
      break;
    case CrossPointSettings::ORIENTATION::LANDSCAPE_CW:
      renderer.setOrientation(GfxRenderer::Orientation::LandscapeClockwise);
      break;
    case CrossPointSettings::ORIENTATION::INVERTED:
      renderer.setOrientation(GfxRenderer::Orientation::PortraitInverted);
      break;
    case CrossPointSettings::ORIENTATION::LANDSCAPE_CCW:
      renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
      break;
    default:
      break;
  }
}

struct PageTurnResult {
  bool prev;
  bool next;
  bool fromTilt;
};

// First non-Ignore mapped action among the home key, the L+R chord, and the
// side-button map (home wins). Two different actions in one frame are
// vanishingly rare and the second is dropped; each source is one-shot.
inline HomeButtonAction mergedButtonAction(const MappedInputManager& input) {
  if (input.homeButtonAction() != HomeButtonAction::Ignore) return input.homeButtonAction();
  if (input.sideChordAction() != HomeButtonAction::Ignore) return input.sideChordAction();
  return input.sideButtonAction();
}

inline PageTurnResult detectPageTurn(const MappedInputManager& input, const bool includeSideButtons = true) {
  const bool usePress = SETTINGS.longPressButtonBehavior == SETTINGS.OFF;
  const bool tiltNext = SETTINGS.tiltPageTurn && halTiltSensor.wasTiltedForward();
  const bool tiltPrev = SETTINGS.tiltPageTurn && halTiltSensor.wasTiltedBack();
  const bool swapFront = input.isNavDirectionSwapped();
  const auto prevButton = swapFront ? MappedInputManager::Button::Right : MappedInputManager::Button::Left;
  const auto nextButton = swapFront ? MappedInputManager::Button::Left : MappedInputManager::Button::Right;
  const auto pageButtonTriggered = [&](const MappedInputManager::Button button) {
    if (usePress) return input.wasPressed(button);
    return input.wasLongPressed(button, SKIP_HOLD_MS) || input.wasReleased(button);
  };
  // ElementX button map: a page action from any mapped source (home key,
  // L+R chord, side-button map) turns the page, whatever the physical path.
  const bool actionPrev = input.homeButtonAction() == HomeButtonAction::PreviousPage ||
                          input.sideChordAction() == HomeButtonAction::PreviousPage ||
                          input.sideButtonAction() == HomeButtonAction::PreviousPage;
  const bool actionNext = input.homeButtonAction() == HomeButtonAction::NextPage ||
                          input.sideChordAction() == HomeButtonAction::NextPage ||
                          input.sideButtonAction() == HomeButtonAction::NextPage;
  // With the ElementX map active the reader owns the side buttons through
  // sideButtonAction(); the legacy layout path below must stand down or
  // every mapped tap would turn two pages.
  const bool prev = tiltPrev || actionPrev ||
                    (includeSideButtons && pageButtonTriggered(MappedInputManager::Button::PageBack)) ||
                    pageButtonTriggered(prevButton);
  const bool powerTurn = SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN &&
                         input.wasReleased(MappedInputManager::Button::Power);
  const bool next = actionNext || tiltNext ||
                    (includeSideButtons && pageButtonTriggered(MappedInputManager::Button::PageForward)) || powerTurn ||
                    pageButtonTriggered(nextButton);
  return {prev, next, tiltPrev || tiltNext};
}

struct TouchPageTurn {
  bool prev;
  bool next;
  unsigned long heldMs;
};

inline TouchPageTurn detectTouchPageTurn(const GfxRenderer& renderer, const MappedInputManager& input,
                                         const bool rtlBook = false) {
  TouchPageTurn result{false, false, 0};
  if (!SETTINGS.isReaderTouchEnabled() || !input.hasTouch()) {
    return result;
  }

  // A slow swipe never becomes a long-press chapter skip.
  const auto dir = input.wasSwipe();
  if (dir != MappedInputManager::SwipeDir::None) {
    result.next = dir == (rtlBook ? MappedInputManager::SwipeDir::Right : MappedInputManager::SwipeDir::Left) &&
                  gestureAllowsSwipe(SETTINGS.pageTurnGesture);
    result.prev = dir == (rtlBook ? MappedInputManager::SwipeDir::Left : MappedInputManager::SwipeDir::Right) &&
                  gestureAllowsSwipe(SETTINGS.previousPageGesture);
    return result;
  }

  const bool nextTaps = gestureAllowsTap(SETTINGS.pageTurnGesture);
  const bool prevTaps = gestureAllowsTap(SETTINGS.previousPageGesture);
  if (!nextTaps && !prevTaps) {
    return result;
  }

  int x = 0;
  int y = 0;
  if (!input.wasScreenTapped(x, y)) {
    return result;
  }

  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  // The centered reader-menu tap target (isTouchMenuTap below) keeps priority
  // over the page-turn zones.
  if (SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_TAP && x >= width * 22 / 100 && x < width * 78 / 100 &&
      y >= height * 12 / 100 && y < height * 88 / 100) {
    return result;
  }

  // Give the whole page to the sole tap-enabled direction. When both accept
  // taps, split at the left third. RTL books and Inverted Tap each reverse
  // the shared zones.
  const bool inverted = (SETTINGS.pageTurnGesture == CrossPointSettings::INVERTED_TAP ||
                         SETTINGS.previousPageGesture == CrossPointSettings::INVERTED_TAP) != rtlBook;
  const bool nextZone = inverted ? x < width / 2 : x >= width / 2;
  result.next = nextTaps && (!prevTaps || nextZone);
  result.prev = prevTaps && (!nextTaps || !nextZone);
  result.heldMs = gpio.lastTouchHeldMs();
  return result;
}

// ElementX edge light gestures (one engine for both readers): a vertical drag
// that starts in a narrow strip along the left or right screen edge adjusts the
// frontlight without leaving the book. Right edge = brightness, left edge =
// colour temperature; edgeGesturesSwapped flips the sides and each edge has its
// own on/off setting (edgeBrightnessEnabled / edgeWarmthEnabled). The light is
// written straight to the HAL while the finger moves (no page redraw); the
// settings file is written once, when the finger lifts. The reader-touch master
// switch gates everything, so the ToggleTouch shortcut turns it off with the
// rest of touch. The top/bottom bands belong to the control-centre / Home
// swipes and the top-right corner to the bookmark ribbon.
struct EdgeLightGesture {
  uint8_t side = 0;        // 0 none, 1 left strip, 2 right strip (screen side)
  bool contact = false;    // a finger is down and has been classified
  bool dragging = false;   // past the start slop: the light follows the finger
  bool brightness = true;  // what this drag adjusts (right edge unless swapped)
  int startX = 0, startY = 0, baseY = 0, baseVal = 0, val = 0;
};
enum class EdgeEvent { None, Dragging, Lifted };
constexpr int EDGE_STRIP_PX = 26;  // DECISIONS 3
constexpr int EDGE_START_PX = 14;  // vertical travel before the drag engages

// One frame of tracking. `started` is set on the frame the drag engages.
inline EdgeEvent trackEdgeLight(const GfxRenderer& renderer, const MappedInputManager& input, EdgeLightGesture& g,
                                bool& started) {
  started = false;
  if (!SETTINGS.isReaderTouchEnabled() || !input.hasTouch() || !Frontlight.present()) {
    g = EdgeLightGesture{};
    return EdgeEvent::None;
  }
  int x = 0, y = 0;
  const int w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
  if (input.isScreenTouchHeld(x, y)) {
    if (!g.contact) {  // first sample of this contact: does it start in an edge strip?
      g = EdgeLightGesture{};
      g.contact = true;
      g.startX = x;
      g.startY = y;
      const auto start = gesture::edgeLightStart(w, h, x, y);
      g.side = start == gesture::DragStart::EdgeLeft ? 1 : (start == gesture::DragStart::EdgeRight ? 2 : 0);
      if (g.side != 0) {
        g.brightness = (g.side == 2) != (SETTINGS.edgeGesturesSwapped != 0);
        const bool ok = g.brightness ? SETTINGS.edgeBrightnessEnabled != 0
                                     : (SETTINGS.edgeWarmthEnabled != 0 && Frontlight.hasColorTemperature());
        if (!ok) g.side = 0;
      }
      return EdgeEvent::None;
    }
    if (g.side == 0) return EdgeEvent::None;
    if (!g.dragging) {
      const int dx = std::abs(x - g.startX), dy = std::abs(y - g.startY);
      if (dx > 30) {
        g.side = 0;  // sideways: a swipe / tap, not an edge drag
        return EdgeEvent::None;
      }
      if (dy < EDGE_START_PX || dy <= 2 * dx) return EdgeEvent::None;
      g.dragging = true;
      started = true;
      g.baseY = y;
      g.baseVal = g.brightness ? std::max<int>(1, Frontlight.brightness()) : Frontlight.warmth();
      g.val = g.baseVal;
      if (g.brightness && !Frontlight.isOn() && !slideSwitchOwnsLight()) {
        Frontlight.setOn(true);
        SETTINGS.frontlightOn = 1;
      }
    }
    // 1.6 px per unit (SPEC 4); dragging up raises the value.
    const int v = std::clamp(g.baseVal + (g.baseY - y) * 10 / 16, g.brightness ? 1 : 0, 100);
    if (v != g.val) {
      g.val = v;
      if (g.brightness) Frontlight.setBrightness(static_cast<uint8_t>(v));
      else Frontlight.setWarmth(static_cast<uint8_t>(v));
    }
    return EdgeEvent::Dragging;
  }
  if (!g.contact) return EdgeEvent::None;
  // Held position gone but a finger is still down: a second finger landed
  // (pinch) or another handler suppressed the contact. Back off without
  // suppressing anything, so the pinch release still reaches wasPinch(), and
  // undo a light change the first finger may already have made.
  if (gpio.isTouchContactDown()) {
    if (g.dragging) {
      if (g.brightness) Frontlight.setBrightness(static_cast<uint8_t>(g.baseVal));
      else Frontlight.setWarmth(static_cast<uint8_t>(g.baseVal));
    }
    g = EdgeLightGesture{};
    return EdgeEvent::None;
  }
  const bool wasDragging = g.dragging;
  g = EdgeLightGesture{};
  if (!wasDragging) return EdgeEvent::None;
  gpio.suppressTouchContact();  // the lift must neither tap nor swipe
  SETTINGS.frontlightBrightness = static_cast<uint8_t>(std::max<int>(1, Frontlight.brightness()));
  // A manual drag during the night-light window is temporary: the normal warmth is restored when the window ends.
  if (!nightlight::active()) SETTINGS.frontlightWarmth = Frontlight.warmth();
  SETTINGS.saveToFile();
  return EdgeEvent::Lifted;
}

// Value pill text for the edge drags ("Brilho 70% · Neutra").
inline void edgeLightText(char* buf, const size_t n) {
  const int b = std::max<int>(1, Frontlight.brightness()), wm = Frontlight.warmth();
  snprintf(buf, n, "%s %d%% \xC2\xB7 %s", tr(STR_BRIGHTNESS), b,
           wm < 34 ? tr(STR_EDGE_TONE_COOL) : (wm > 66 ? tr(STR_EDGE_TONE_WARM) : tr(STR_EDGE_TONE_NEUTRAL)));
}

// Tap in the center third of the screen: the tap path into the reader menu on
// every touch board. detectTouchPageTurn() excludes this centered rectangle,
// so it remains free in tap mode. The Off/Swipe Up
// alternatives are only surfaced on home-key boards (SettingsList), where the
// menu stays reachable through the key's long-press function.
inline bool isTouchMenuTap(const GfxRenderer& renderer, const MappedInputManager& input) {
  if (!SETTINGS.isReaderTouchEnabled() || !input.hasTouch()) return false;
  if (SETTINGS.showReaderMenu != CrossPointSettings::READER_MENU_TAP) return false;
  int x = 0;
  int y = 0;
  if (!input.wasScreenTapped(x, y)) return false;
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  // ElementX zones (SPEC 4): centre x 22-78 %, y 12-88 %; the strips left/right turn the page.
  return x >= width * 22 / 100 && x < width * 78 / 100 && y >= height * 12 / 100 && y < height * 88 / 100;
}

// Reader menu opens on the menu edge-swipe or a center-third tap. Home-key
// actions are configured separately from screen gestures.
// ElementX: like every other reader touch path, the menu gestures also honor
// the reader-touch master switch, so turning touch off leaves no touch path
// into the menu (buttons still open it).
inline bool isTouchMenuGesture(const GfxRenderer& renderer, const MappedInputManager& input) {
  if (!SETTINGS.isReaderTouchEnabled() || !input.hasTouch()) return false;
  if (input.wasMenuGesture()) return true;
  // Bottom-edge up-swipe variant: only selectable on home-key boards, where
  // Home is the capacitive key and the bottom edge is otherwise unused.
  if (SETTINGS.showReaderMenu == CrossPointSettings::READER_MENU_SWIPE_UP && input.wasReaderMenuSwipeUp()) {
    return true;
  }
  return isTouchMenuTap(renderer, input);
}

// One helper, blocking or deferred: the async form starts the refresh and
// returns so the caller can overlap CPU work with the panel's refresh time.
// Async callers must not touch the framebuffer until
// renderer.waitRefreshComplete() and must rebuild the differential baseline
// before the next page turn (the tiled grayscale cleanup does).
inline void displayWithRefreshCycle(const GfxRenderer& renderer, int& pagesUntilFullRefresh, bool async = false) {
  const auto mode = (pagesUntilFullRefresh <= 1) ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
  if (async) {
    renderer.displayBufferAsync(mode);
  } else {
    renderer.displayBuffer(mode);
  }
  if (pagesUntilFullRefresh <= 1) {
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
  } else {
    pagesUntilFullRefresh--;
  }
}

// Display the B/W base of a page whose grayscale pass follows. Panels that
// combine the base (Paper Mono) defer the activation so base + gray planes go
// out as one waveform — displaying the base separately makes the gray pass
// re-drive the whole text body (a visible flash). Other panels display
// normally. Same refresh-cadence bookkeeping as displayWithRefreshCycle.
inline void displayBaseWithRefreshCycle(const GfxRenderer& renderer, int& pagesUntilFullRefresh) {
  if (renderer.grayscaleCapabilities().base != HalDisplay::GrayscaleBase::Combined) {
    displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
    return;
  }
  const auto mode = (pagesUntilFullRefresh <= 1) ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
  renderer.displayGrayscaleBase(mode);
  if (pagesUntilFullRefresh <= 1) {
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
  } else {
    pagesUntilFullRefresh--;
  }
}

// Grayscale anti-aliasing pass. Renders content twice (LSB + MSB) to build
// the grayscale buffer. Only the content callback is re-rendered — status bars
// and other overlays should be drawn before calling this.
// Kept as a template to avoid std::function overhead; instantiated once per reader type.
template <typename RenderFn>
void renderAntiAliased(GfxRenderer& renderer, RenderFn&& renderFn) {
  if (!renderer.storeBwBuffer()) {
    LOG_ERR("READER", "Failed to store BW buffer for anti-aliasing");
    // A combined-base panel may still hold a deferred B/W activation; flush it
    // so the page reaches the panel even without its grays.
    if (renderer.grayscaleCapabilities().base == HalDisplay::GrayscaleBase::Combined)
      renderer.cleanupGrayscaleWithFrameBuffer();
    return;
  }

  renderer.clearScreen(0x00);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
  renderFn();
  renderer.copyGrayscaleLsbBuffers();

  renderer.clearScreen(0x00);
  renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
  renderFn();
  renderer.copyGrayscaleMsbBuffers();

  renderer.displayGrayBuffer();
  renderer.setRenderMode(GfxRenderer::BW);

  renderer.restoreBwBuffer();
}

struct BackNavCallback {
  void* ctx;
  void (*fn)(void*);
};

// Returns true if the back button was consumed (caller should return).
// Long press (>= GO_BACK_OR_HOME_MS):
// - default: go to file browser
// - with backShortToFileBrowser: go home
// Short press (< GO_BACK_OR_HOME_MS):
// - default: go home
// - with backShortToFileBrowser: go to file browser.
inline bool handleBackNavigation(const MappedInputManager& mappedInput, ActivityManager& activityManager,
                                 const char* filePath, BackNavCallback goHome) {
  // The reading surface deliberately has no left-edge swipe-to-exit path: in
  // swipe page-turn mode a right swipe must page back instead. Home remains
  // available through the board's dedicated Home gesture/key. Back swipes stay
  // available in menus and other activities; only this reader-surface handler
  // ignores them. Physical Back buttons are unaffected: isPressed() is
  // button-only, and this guard skips just the gesture's own release frame.
  if (mappedInput.wasBackGesture()) {
    return false;
  }

  const bool backTriggered = mappedInput.wasLongPressed(MappedInputManager::Button::Back, GO_BACK_OR_HOME_MS) ||
                             mappedInput.wasReleased(MappedInputManager::Button::Back);
  if (!backTriggered) return false;

  const bool longPress = mappedInput.getHeldTime() >= GO_BACK_OR_HOME_MS;
  if (longPress != SETTINGS.backShortToFileBrowser) {
    activityManager.goToFileBrowser(filePath);
  } else {
    goHome.fn(goHome.ctx);
  }
  return true;
}

}  // namespace ReaderUtils
