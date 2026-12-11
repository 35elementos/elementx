#include "FrontlightPanelActivity.h"

#include <BlePageTurner.h>
#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "util/SlideSwitch.h"

extern bool g_elementxSleepRequested;

namespace {
// One percent per press on the physical Left/Right keys (both repeat while held).
constexpr int BRIGHTNESS_STEP = 1;
// The dimmest setting is 1%: turning the light off is what the lamp button is for.
constexpr uint8_t MIN_BRIGHTNESS = 1;
// Live thumb repaint throttle while dragging (one FAST refresh at a time, never blocks the finger).
constexpr unsigned long kLiveRepaintMs = 120;
}  // namespace

FrontlightPanelActivity::FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("FrontlightPanel", renderer, mappedInput) {}

void FrontlightPanelActivity::onEnter() {
  Activity::onEnter();
  brightness = std::max(MIN_BRIGHTNESS, Frontlight.brightness());
  warmth = Frontlight.warmth();
  lightOn = Frontlight.isOn();
  lightOnChanged = false;
  if (SETTINGS.touchReaderControls != CrossPointSettings::TOUCH_READER_OFF) {
    touchModeRestore = SETTINGS.touchReaderControls;
  }
  requestUpdate();
}

qb::Data FrontlightPanelActivity::data() const {
  qb::Data d;
  d.hasLight = Frontlight.present();
  d.hasWarmth = Frontlight.hasColorTemperature();
  d.lightToggle = !slideSwitchOwnsLight();
  d.brightness = brightness;
  d.warmth = warmth;
  d.lightOn = lightOn;
  d.night = SETTINGS.screenInverted != 0;
  d.touchOn = SETTINGS.isReaderTouchEnabled();
  d.rotating = rotating;
  d.ble = SETTINGS.ble.enabled != 0;
  d.bleAvail = bleturner::status().compiledIn;
  d.orientation = SETTINGS.orientation % CrossPointSettings::ORIENTATION_COUNT;
  return d;
}

void FrontlightPanelActivity::persistLightSettings() {
  if (!Frontlight.present()) return;
  // brightness/warmth are always restored unconditionally on boot (see
  // main.cpp), so they never diverge from SETTINGS at onEnter() — comparing
  // against SETTINGS here only fires on a genuine user change. lightOn has
  // no such guarantee (see lightOnChanged's declaration), so it's gated on
  // the user actually having touched it this session instead.
  const bool changed = SETTINGS.frontlightBrightness != brightness || SETTINGS.frontlightWarmth != warmth ||
                       (lightOnChanged && SETTINGS.frontlightOn != (lightOn ? 1 : 0));
  if (changed) {
    SETTINGS.frontlightBrightness = brightness;
    SETTINGS.frontlightWarmth = warmth;
    if (lightOnChanged) SETTINGS.frontlightOn = lightOn ? 1 : 0;
    SETTINGS.saveToFile();
  }
}

void FrontlightPanelActivity::onExit() {
  persistLightSettings();
  Activity::onExit();
}

void FrontlightPanelActivity::adjustBrightness(const int delta) {
  int next = static_cast<int>(brightness) + delta;
  if (next < MIN_BRIGHTNESS) next = MIN_BRIGHTNESS;
  if (next > 100) next = 100;
  if (next == brightness) return;
  brightness = static_cast<uint8_t>(next);
  Frontlight.setBrightness(brightness);
  if (!lightOn && !slideSwitchOwnsLight()) {
    lightOn = true;
    lightOnChanged = true;
    Frontlight.setOn(true);
  }
  requestUpdate();
}

void FrontlightPanelActivity::adjustWarmth(const int delta) {
  int next = static_cast<int>(warmth) + delta;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == warmth) return;
  warmth = static_cast<uint8_t>(next);
  Frontlight.setWarmth(warmth);
  requestUpdate();
}

void FrontlightPanelActivity::toggleLight() {
  lightOn = !lightOn;
  lightOnChanged = true;
  Frontlight.setOn(lightOn);
  requestUpdate();
}

void FrontlightPanelActivity::applySlider(const qb::Hit& hit, const int x) {
  const int pm = qb::Bar::permille(hit, x);
  const int pct = std::clamp((pm + 5) / 10, 0, 100);
  if (hit.act == qb::Act::Brightness) {
    brightness = static_cast<uint8_t>(std::max<int>(MIN_BRIGHTNESS, pct));
    Frontlight.setBrightness(brightness);
    if (!lightOn && !slideSwitchOwnsLight()) {
      lightOn = true;
      lightOnChanged = true;
      Frontlight.setOn(true);
    }
  } else if (hit.act == qb::Act::Warmth) {
    warmth = static_cast<uint8_t>(pct);
    Frontlight.setWarmth(warmth);
  }
}

void FrontlightPanelActivity::runAct(const qb::Act act) {
  switch (act) {
    case qb::Act::LightToggle:
      toggleLight();
      break;
    case qb::Act::Night:  // inverted output polarity, applied to the whole UI
      SETTINGS.screenInverted = SETTINGS.screenInverted ? 0 : 1;
      SETTINGS.saveToFile();
      cleanRefreshPending = true;  // inversion rewrites every pixel: take the clean waveform once
      requestUpdate();
      break;
    case qb::Act::Refresh:  // ghost-cleanup refresh: close first, the repaint underneath carries the clean waveform
      renderer.promoteNextRefresh(HalDisplay::FULL_REFRESH);
      close();
      break;
    case qb::Act::Rotate:
      // Girar: one 90 degree turn per tap. The button is inked at once (the sign that it is working), then the bar
      // closes and the reader underneath turns the page straight away; the inked bar stays on screen until the
      // turned page replaces it.
      SETTINGS.orientation = static_cast<uint8_t>((SETTINGS.orientation + 1) % CrossPointSettings::ORIENTATION_COUNT);
      SETTINGS.saveToFile();
      rotating = true;
      requestUpdateAndWait();
      close();
      break;
    case qb::Act::Touch:  // reader touch lock; Off remembers the mode so toggling back restores it
      if (SETTINGS.touchReaderControls != CrossPointSettings::TOUCH_READER_OFF) {
        touchModeRestore = SETTINGS.touchReaderControls;
        SETTINGS.touchReaderControls = CrossPointSettings::TOUCH_READER_OFF;
      } else {
        SETTINGS.touchReaderControls = touchModeRestore;
      }
      SETTINGS.saveToFile();
      requestUpdate();
      break;
    case qb::Act::Ble:
      if (!bleturner::status().compiledIn) break;
      SETTINGS.ble.enabled = SETTINGS.ble.enabled ? 0 : 1;
      if (!SETTINGS.ble.enabled) bleturner::switchOff();
      SETTINGS.saveToFile();
      requestUpdate();
      break;
    case qb::Act::Lock:
      g_elementxSleepRequested = true;
      break;
    default:
      break;
  }
}

void FrontlightPanelActivity::close() { finish(); }

bool FrontlightPanelActivity::handleHomeGesture() {
  close();
  return true;
}

void FrontlightPanelActivity::loop() {
  int tx = 0, ty = 0;
  const bool held = mappedInput.isScreenTouchHeld(tx, ty);
  if (held) {
    if (!dragging) {
      dragging = true;
      dragHit = bar.hit(tx, ty);
      lastLiveX = -1;
      // Instant tap feedback on the round buttons and the lock pill (not on sliders or the panel body).
      const auto a = dragHit.act;
      if (a != qb::Act::None && a != qb::Act::Panel && a != qb::Act::Brightness && a != qb::Act::Warmth) {
        pressShown = ex::pressFlash(renderer, dragHit.box, dragHit.box.h / 2);
      }
    }
    // Slider: the thumb follows the finger live; each repaint is one throttled FAST refresh.
    if ((dragHit.act == qb::Act::Brightness || dragHit.act == qb::Act::Warmth) && tx != lastLiveX &&
        millis() - lastLiveMs >= kLiveRepaintMs) {
      lastLiveX = tx;
      lastLiveMs = millis();
      applySlider(dragHit, tx);
      requestUpdate();
    }
    return;
  }
  if (dragging) {
    dragging = false;
    if (pressShown) {
      pressShown = false;
      int ux = 0, uy = 0;
      if (!mappedInput.wasScreenTapped(ux, uy)) requestUpdate();  // finger slid off: repaint the button
    }
    const bool wasSlider = dragHit.act == qb::Act::Brightness || dragHit.act == qb::Act::Warmth;
    if (wasSlider && lastLiveX >= 0) {
      requestUpdate();
      return;
    }
  }
  // Swipe up dismisses the card, the way it was pulled down from the top edge.
  if (mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up) {
    close();
    return;
  }
  int px = 0, py = 0;
  if (mappedInput.wasScreenTapped(px, py)) {
    const qb::Hit h = bar.hit(px, py);
    if (h.act == qb::Act::None) {
      if (bar.panel().w > 0) close();  // tap outside the card
      return;
    }
    if (h.act == qb::Act::Brightness || h.act == qb::Act::Warmth) {  // tap on the track jumps there
      applySlider(h, px);
      requestUpdate();
    } else if (h.act != qb::Act::Panel) {
      runAct(h.act);
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return;
  }
  if (!Frontlight.present()) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (!slideSwitchOwnsLight()) toggleLight();
    return;
  }
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left},
                                       [this] { adjustBrightness(-BRIGHTNESS_STEP); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right},
                                       [this] { adjustBrightness(BRIGHTNESS_STEP); });
}

void FrontlightPanelActivity::render(RenderLock&&) {
  bar.draw(renderer, data());
  // HALF only for the one-shot ghost cleanup (night mode / slider release); ordinary repaints stay FAST.
  renderer.displayBuffer(cleanRefreshPending ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  cleanRefreshPending = false;
}
