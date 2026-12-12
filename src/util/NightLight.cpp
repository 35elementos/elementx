#include "NightLight.h"

#include <Arduino.h>
#include <HalClock.h>
#include <HalFrontlight.h>

#include <ctime>

#include "CrossPointSettings.h"

namespace nightlight {
namespace {
bool g_active = false;
uint8_t g_normal = 50;  // the user's normal warmth, kept while the window is applied
unsigned long g_lastMs = 0;
bool g_checked = false;
}  // namespace

bool timeReady() {
  struct tm t{};
  return halClock.isAvailable() && halClock.localTime(t) && t.tm_year >= 125;  // 2025 or later
}

bool active() { return g_active; }

bool inWindow(int hour, int from, int until) {
  if (from == until) return false;
  if (from < until) return hour >= from && hour < until;
  return hour >= from || hour < until;
}

void tick(bool force) {
  const unsigned long now = millis();
  if (!force && g_checked && now - g_lastMs < 60000UL) return;
  g_checked = true;
  g_lastMs = now;
  if (!Frontlight.present() || !Frontlight.hasColorTemperature()) return;

  bool want = false;
  struct tm t{};
  if (SETTINGS.nightLightEnabled && halClock.isAvailable() && halClock.localTime(t) && t.tm_year >= 125)
    want = inWindow(t.tm_hour, SETTINGS.nightLightFrom, SETTINGS.nightLightUntil);

  if (want && !g_active) {
    g_normal = SETTINGS.frontlightWarmth;
    g_active = true;
    Frontlight.setWarmth(SETTINGS.nightLightWarmth);
  } else if (!want && g_active) {
    g_active = false;
    SETTINGS.frontlightWarmth = g_normal;
    Frontlight.setWarmth(g_normal);
    SETTINGS.saveToFile();
  }
}

}  // namespace nightlight
