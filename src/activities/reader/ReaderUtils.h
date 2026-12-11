#pragma once

#include <CrossPointSettings.h>
#include <FreeInkUICore.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalTiltSensor.h>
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

// ElementX edge light gestures: a vertical drag starting in a narrow strip
// along the left or right screen edge adjusts the frontlight without leaving
// the book — right edge = brightness, left edge = colour temperature
// (swapped when SETTINGS.edgeGesturesSwapped is set). One shared helper for
// both readers: the EPUB reader has its own loop() while XTC uses the base
// ReaderActivity::loop(), so each calls this from its own loop.
//
// Safeguards, each deliberate:
// - The reader-touch master switch gates everything (isReaderTouchEnabled):
//   the ToggleTouch shortcut turns these off with the rest of touch.
// - The drag only engages after predominantly vertical movement past the
//   tap-release slop (60 px: one past the SDK's 59 px tap-release slop):
//   until then the contact can still be a page-turn tap, so nothing is
//   applied and taps near the edge keep turning pages.
// - The press must start inside the edge strip and outside the top/bottom
//   edge bands (the SDK's 14% top/bottom fractions): the top band belongs
//   to the light-panel swipe (consumed by ActivityManager before the reader
//   runs) and the bottom band to the Home / reader-menu swipe; the top-right
//   corner bookmark is a tap inside the excluded top band, so a drag can
//   never steal it.
// - The drag aborts if the finger leaves the edge strip, handing a
//   horizontal swipe back to page-turn / back navigation.
// - Text selection and the dictionary run as child activities, so the reader
//   loop (and this handler) does not run while they own input; a long-press
//   fired mid-drag is checked before this handler in the EPUB loop and opens
//   selection instead. The state also self-resets whenever no contact is
//   held, so a drag can never survive an activity switch.
// - The light is applied straight to the HAL (Frontlight.setBrightness /
//   setWarmth, the same calls the frontlight panel uses) with no re-render:
//   the light itself is the feedback, so there is no page reflow and no
//   refresh cadence is spent. Settings are written once, when the contact
//   ends, not per step.
struct EdgeLightDrag {
  bool tracking = false;   // a press started in an edge strip
  bool engaged = false;    // past the tap-slop gate: steps apply
  bool brightness = true;  // true = brightness edge, false = warmth edge
  bool onRight = true;     // which strip the drag started in
  int startX = 0;
  int startY = 0;
  int lastY = 0;
  int carryPx = 0;       // sub-step pixel remainder, signed
  bool changed = false;  // a step was applied during this drag
};

// Pixel travel for one 1% light step: a full 0-100 drag spans the portrait
// screen height (800 px), so steps land smoothly instead of jumping per frame.
constexpr int EDGE_LIGHT_STEP_PX = 8;
// Engagement gate: the SDK tap-release slop (59 px) plus one, so an engaged
// drag can no longer be a tap.
constexpr int EDGE_LIGHT_ENGAGE_PX = 60;
// Edge strip width: about one fingertip (the corner-bookmark zone uses 64 px
// for the same reason). Deliberately narrower than the SDK's 25% edge-swipe
// anchor band: only a deliberate strip drag adjusts the light.
constexpr int EDGE_LIGHT_BAND_PX = 48;
// Minimum brightness the panel allows (FrontlightPanelActivity): 0 would
// mean "off" to the driver and lose the level.
constexpr int EDGE_LIGHT_MIN_BRIGHTNESS = 1;

// One applied step, mirroring FrontlightPanelActivity::adjustBrightness /
// adjustWarmth: clamp, write the HAL, keep SETTINGS in sync so the panel and
// the next boot see the dragged level, and (brightness only) switch the
// light on when it was off. Returns true when a level actually moved.
inline bool applyEdgeLightStep(const bool brightnessEdge, const int steps) {
  if (brightnessEdge) {
    int next = static_cast<int>(Frontlight.brightness()) + steps;
    if (next < EDGE_LIGHT_MIN_BRIGHTNESS) next = EDGE_LIGHT_MIN_BRIGHTNESS;
    if (next > 100) next = 100;
    if (next == static_cast<int>(Frontlight.brightness())) return false;
    Frontlight.setBrightness(static_cast<uint8_t>(next));
    SETTINGS.frontlightBrightness = static_cast<uint8_t>(next);
    if (!Frontlight.isOn() && !slideSwitchOwnsLight()) {
      Frontlight.setOn(true);
      SETTINGS.frontlightOn = 1;
    }
    return true;
  }
  int next = static_cast<int>(Frontlight.warmth()) + steps;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == static_cast<int>(Frontlight.warmth())) return false;
  Frontlight.setWarmth(static_cast<uint8_t>(next));
  SETTINGS.frontlightWarmth = static_cast<uint8_t>(next);
  return true;
}

// Per-frame edge-drag tracking. Call once per reader loop frame; returns true
// while a drag is in progress — tracked, whether or not it has engaged yet
// (the caller holds the auto page-turn interval from the press, so a slow
// drag can never turn the page under the finger). The handler never consumes
// input: taps, swipes, long-presses and button edges stay latched for the
// reader's other checks.
inline bool handleEdgeLightDrag(const GfxRenderer& renderer, const MappedInputManager& input, EdgeLightDrag& drag) {
  if (!SETTINGS.isReaderTouchEnabled() || !input.hasTouch() || !Frontlight.present()) {
    // A mapped ToggleTouch mid-drag (or touch going away) ends the drag here:
    // persist a dragged level first, or the in-memory change never reaches
    // the file.
    if (drag.changed) SETTINGS.saveToFile();
    drag = EdgeLightDrag{};
    return false;
  }

  int x = 0;
  int y = 0;
  if (drag.tracking) {
    if (!input.isScreenTouchHeld(x, y)) {
      // Contact ended: persist the dragged level(s) once, then reset.
      if (drag.changed) SETTINGS.saveToFile();
      drag = EdgeLightDrag{};
      return false;
    }
    const int width = renderer.getScreenWidth();
    const int bandLo = drag.onRight ? width - EDGE_LIGHT_BAND_PX : 0;
    const int bandHi = drag.onRight ? width : EDGE_LIGHT_BAND_PX;
    if (x < bandLo || x >= bandHi) {
      // Finger left the strip: a horizontal swipe owns the gesture now.
      if (drag.changed) SETTINGS.saveToFile();
      drag = EdgeLightDrag{};
      return false;
    }
    const int dy = y - drag.lastY;
    drag.lastY = y;
    if (!drag.engaged) {
      const int totalDy = y - drag.startY;
      const int totalDx = x - drag.startX;
      const int ady = totalDy < 0 ? -totalDy : totalDy;
      const int adx = totalDx < 0 ? -totalDx : totalDx;
      if (ady < EDGE_LIGHT_ENGAGE_PX) {
        // Still inside the tap-slop gate: no light step yet, but the drag is
        // already in progress — report it as active so the caller holds the
        // auto page-turn interval from the press, not only once engaged.
        return true;
      }
      if (ady <= adx) {
        // Moved far but horizontally dominant: not an edge drag.
        drag = EdgeLightDrag{};
        return false;
      }
      drag.engaged = true;
      // The overshoot past the gate is real drag distance: keep it so the
      // first step lands without a second dead zone.
      drag.carryPx = totalDy - (totalDy > 0 ? EDGE_LIGHT_ENGAGE_PX : -EDGE_LIGHT_ENGAGE_PX);
    } else {
      drag.carryPx += dy;
    }
    // Dragging up raises the level (dy negative): negate the pixel carry.
    const int steps = -drag.carryPx / EDGE_LIGHT_STEP_PX;
    if (steps == 0) return true;
    drag.carryPx += steps * EDGE_LIGHT_STEP_PX;
    if (applyEdgeLightStep(drag.brightness, steps)) drag.changed = true;
    return true;
  }

  // Idle: only a fresh press edge can start a candidate drag. A contact that
  // began while another activity owned input is never adopted mid-contact.
  if (!input.wasScreenTouchPressed(x, y)) return false;
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const bool onRight = x >= width - EDGE_LIGHT_BAND_PX;
  const bool onLeft = x < EDGE_LIGHT_BAND_PX;
  if (!onRight && !onLeft) return false;
  // Top/bottom edge bands belong to the light-panel swipe, Home, and the
  // reader-menu swipe: a drag starting there is one of those gestures.
  const int edgeBand = static_cast<int>(height * freeink::ui::EDGE_SWIPE_TOP_BOTTOM_FRAC);
  if (y <= edgeBand || y >= height - edgeBand) return false;
  // Right = brightness by default; the swap flips the sides.
  const bool brightnessEdge = onRight != (SETTINGS.edgeGesturesSwapped != 0);
  if (brightnessEdge) {
    if (!SETTINGS.edgeBrightnessEnabled) return false;
  } else {
    if (!SETTINGS.edgeWarmthEnabled || !Frontlight.hasColorTemperature()) return false;
  }
  drag.tracking = true;
  drag.engaged = false;
  drag.brightness = brightnessEdge;
  drag.onRight = onRight;
  drag.startX = x;
  drag.startY = y;
  drag.lastY = y;
  drag.carryPx = 0;
  drag.changed = false;
  return false;
}

// ElementX transient light-level indicator: a small card with the adjustment
// name, the current percentage, and a horizontal fill bar, shown only while
// an edge light drag is live and for a short linger after it ends (see
// LIGHT_INDICATOR_LINGER_MS). It paints straight onto the rendered page —
// never a reflow or a page re-render while dragging — and is erased by the
// next page render once it hides. The card sits against the edge being
// dragged, vertically centered, so it never covers the central text column.
// Night mode needs no handling: polarity is a global display inversion
// (ActivityManager render task), so the card inverts with the page exactly
// like the system popups do.
struct LightLevelIndicator {
  bool visible = false;             // card is on screen (live drag or lingering)
  bool dragging = false;            // a drag is in progress; the level updates live
  bool brightness = true;           // true = brightness edge, false = warmth edge
  bool onRight = true;              // which edge the drag started on
  int level = 0;                    // last drawn level (0-100)
  unsigned long lingerStartMs = 0;  // millis() when the drag ended; expiry uses the
                                    // (millis() - start) >= LINGER idiom like the other
                                    // transient messages, so it stays correct across
                                    // the millis() wrap
};

// Linger after the finger lifts: long enough to read the final level, short
// enough to be gone before the next page turn is noticed. Shorter than the
// 2.5 s transient-message standard on purpose: the card is live feedback
// for a gesture that just ended, not a notice to be read.
constexpr unsigned long LIGHT_INDICATOR_LINGER_MS = 1500;
constexpr int LIGHT_INDICATOR_MARGIN_X = 12;
constexpr int LIGHT_INDICATOR_MARGIN_Y = 10;
constexpr int LIGHT_INDICATOR_FRAME_PX = 2;
constexpr int LIGHT_INDICATOR_BAR_HEIGHT = 6;
constexpr int LIGHT_INDICATOR_TEXT_BAR_GAP = 8;
constexpr int LIGHT_INDICATOR_EDGE_GAP_PX = 8;
constexpr int LIGHT_INDICATOR_MIN_BAR_WIDTH = 120;

// Paints the indicator card into the framebuffer. Draw only: the caller
// pushes one blocking FAST refresh (mirroring GUI.fillPopupProgress). The
// card width is sized for the "100%" label of the same kind, so it never
// resizes mid-drag as the percentage grows from one digit to three.
inline void paintLightLevelIndicator(const GfxRenderer& renderer, const char* kindLabel, const int level,
                                     const bool onRight) {
  char label[32];
  char label100[32];
  std::snprintf(label, sizeof(label), "%s %d%%", kindLabel, level);
  std::snprintf(label100, sizeof(label100), "%s 100%%", kindLabel);
  const int labelWidth = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  const int textWidth = std::max(labelWidth, renderer.getTextWidth(UI_12_FONT_ID, label100, EpdFontFamily::BOLD));
  const int barWidth = std::max(LIGHT_INDICATOR_MIN_BAR_WIDTH, textWidth);
  const int cardW = barWidth + LIGHT_INDICATOR_MARGIN_X * 2;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int cardH =
      LIGHT_INDICATOR_MARGIN_Y * 2 + lineHeight + LIGHT_INDICATOR_TEXT_BAR_GAP + LIGHT_INDICATOR_BAR_HEIGHT;
  const int screenW = renderer.getScreenWidth();
  const int screenH = renderer.getScreenHeight();
  const int x = onRight ? screenW - cardW - LIGHT_INDICATOR_EDGE_GAP_PX : LIGHT_INDICATOR_EDGE_GAP_PX;
  const int y = (screenH - cardH) / 2;

  renderer.fillRect(x, y, cardW, cardH, true);
  renderer.fillRect(x + LIGHT_INDICATOR_FRAME_PX, y + LIGHT_INDICATOR_FRAME_PX, cardW - LIGHT_INDICATOR_FRAME_PX * 2,
                    cardH - LIGHT_INDICATOR_FRAME_PX * 2, false);
  // Centered label, same baseline convention as BaseTheme::drawPopup.
  const int textX = x + (cardW - labelWidth) / 2;
  const int textY = y + LIGHT_INDICATOR_MARGIN_Y - 2;
  renderer.drawText(UI_12_FONT_ID, textX, textY, label, true, EpdFontFamily::BOLD);
  const int barX = x + LIGHT_INDICATOR_MARGIN_X;
  const int barY = y + LIGHT_INDICATOR_MARGIN_Y + lineHeight + LIGHT_INDICATOR_TEXT_BAR_GAP;
  renderer.drawRect(barX, barY, barWidth, LIGHT_INDICATOR_BAR_HEIGHT, 1, true);
  const int fillWidth = (barWidth - 2) * level / 100;
  if (fillWidth > 0) {
    renderer.fillRect(barX + 1, barY + 1, fillWidth, LIGHT_INDICATOR_BAR_HEIGHT - 2, true);
  }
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
