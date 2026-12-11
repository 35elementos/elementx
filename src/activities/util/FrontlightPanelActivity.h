#pragma once

#include "CrossPointSettings.h"
#include "QuickBarUi.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// ElementX pull-down quick bar, opened by a top-edge down-swipe from a reader or the Desktop: a B+C card hanging
// from the top with the brightness / temperature sliders (drag live, no blocking) and a row of quick buttons:
// night mode, ghost-cleanup refresh, Girar (rotate 90 deg), reader touch lock and Bluetooth; plus "Bloquear
// tela". Drawing and hit-testing live in QuickBarUi (shared with the host preview).
class FrontlightPanelActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  qb::Bar bar;

  uint8_t brightness = 60;
  uint8_t warmth = 50;
  bool lightOn = false;
  // lightOn is seeded from the live hardware state, which legitimately diverges from the saved preference; only
  // persist it when the user touched it (see onExit()).
  bool lightOnChanged = false;
  // The touch tile toggles SETTINGS.touchReaderControls between off and this remembered mode.
  uint8_t touchModeRestore = CrossPointSettings::TOUCH_READER_ON;

  // Slider drag: which slider the finger is on (qb::Act::None = none) and the last live repaint.
  qb::Hit dragHit;
  bool pressShown = false;  // pressed-state frame is on the panel
  bool dragging = false;
  bool rotating = false;  // Girar tapped: the button is drawn inked until the bar closes
  unsigned long lastLiveMs = 0;
  int lastLiveX = -1;
  // One-shot: a tile that rewrote the whole frame (night mode) re-drives it with the ghost-cleanup waveform.
  bool cleanRefreshPending = false;

  qb::Data data() const;
  void applySlider(const qb::Hit& hit, int x);
  void runAct(qb::Act act);
  void adjustBrightness(int delta);
  void adjustWarmth(int delta);
  void toggleLight();
  void persistLightSettings();
  void close();

 public:
  explicit FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool handleHomeGesture() override;
};
