#include <I18n.h>
#include "ExUi.h"

#include "network/UpdateNotice.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <BlePageTurner.h>
#include <WiFi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "CrossPointSettings.h"
#include "StatusIcons.h"

namespace ex {
namespace {
constexpr float kW = 480.0f / 454.0f;
constexpr float kH = 800.0f / 774.0f;
constexpr float kS = 1.045f;

// Option B: crisp black-and-white. Every outline is a solid 1 px black line; no dither, no shadows.
Color grayOf(int) { return Color::Black; }
}  // namespace

int X(float css) { return static_cast<int>(lroundf(css * kW)); }
int Y(float css) { return static_cast<int>(lroundf(css * kH)); }
int S(float css) { return static_cast<int>(lroundf(css * kS)); }

const char* T(const char* pt, const char* en) {
  const auto lang = I18n::getInstance().getLanguage();
  return (lang == Language::PT || lang == Language::P2) ? pt : en;
}

int fontPx(int fontId) {
  switch (fontId) {
    case F_14_SB: return 14;
    case F_17_SB: return 17;
    case F_20_SB: return 20;
    case F_28_SB: return 28;
    case F_CLOCK_L:
    case F_CLOCK_XB: return 112;
    case F_CLOCK_S_L: return 80;
    default: return 14;
  }
}

void textBL(const GfxRenderer& r, int fontId, int x, int baseline, const char* text, Align a, bool black) {
  if (!text || !*text) return;
  const int w = r.getTextWidth(fontId, text);
  if (a == Align::Center) x -= w / 2;
  if (a == Align::Right) x -= w;
  r.drawText(fontId, x, baseline - r.getFontAscenderSize(fontId), text, black);
}

void textCY(const GfxRenderer& r, int fontId, int x, int cy, const char* text, Align a, bool black) {
  // Montserrat cap height is 0.70 em; centre that band on cy.
  const int cap = static_cast<int>(fontPx(fontId) * 0.70f + 0.5f);
  textBL(r, fontId, x, cy + cap / 2, text, a, black);
}

std::string fit(const GfxRenderer& r, int fontId, const char* text, int maxW) {
  return r.truncatedText(fontId, text, maxW);
}

void icon(const GfxRenderer& r, Ic id, int size, int x, int y, bool ink) {
  const IconBitmap& ib = kIcons[static_cast<int>(id)];
  const IconSized* best = &ib.s[0];
  for (const auto& s : ib.s)
    if (s.size <= size) best = &s;
  const int sz = best->size;
  const int rowBytes = (sz + 7) / 8;
  for (int row = 0; row < sz; row++)
    for (int col = 0; col < sz; col++)
      if ((best->bits[row * rowBytes + (col >> 3)] >> (7 - (col & 7))) & 1) r.drawPixel(x + col, y + row, ink);
}

void iconCenter(const GfxRenderer& r, Ic id, int size, int cx, int cy, bool ink) {
  // Centre the bitmap that is really drawn (the nearest size <= requested), never the requested box, so a size
  // without its own bitmap does not land half a pixel off.
  const IconBitmap& ib = kIcons[static_cast<int>(id)];
  int sz = ib.s[0].size;
  for (const auto& s : ib.s)
    if (s.size <= size) sz = s.size;
  icon(r, id, sz, cx - sz / 2, cy - sz / 2, ink);
}

void disc(const GfxRenderer& r, int cx, int cy, int d, bool black) {
  r.fillRoundedRect(cx - d / 2, cy - d / 2, d, d, d / 2, black ? Color::Black : Color::White);
}

void roundBox(const GfxRenderer& r, Box b, int rad, bool fillWhite, int borderPx, int borderGray) {
  if (borderGray > 0 && borderPx > 0) {
    r.fillRoundedRect(b.x, b.y, b.w, b.h, rad, grayOf(borderGray));
    r.fillRoundedRect(b.x + borderPx, b.y + borderPx, b.w - 2 * borderPx, b.h - 2 * borderPx,
                      std::max(0, rad - borderPx), Color::White);
  } else if (fillWhite) {
    r.fillRoundedRect(b.x, b.y, b.w, b.h, rad, Color::White);
  }
}

void hardShadow(const GfxRenderer& r, Box b, int rad) { r.fillRoundedRect(b.x + 1, b.y + 3, b.w, b.h, rad, Color::Black); }

void card(const GfxRenderer& r, Box b, int rad, bool focus, bool floating) {
  if (floating) hardShadow(r, b, rad);
  roundBox(r, b, rad, true, 1, 2);
  if (focus) {
    r.fillRoundedRect(b.x - 3, b.y - 3, b.w + 6, b.h + 6, rad + 3, Color::Black);
    r.fillRoundedRect(b.x - 1, b.y - 1, b.w + 2, b.h + 2, rad + 1, Color::White);
    roundBox(r, b, rad, true, 1, 2);
  }
}

void tile(const GfxRenderer& r, Box b, int rad, bool active, bool focus) {
  if (active) {
    r.fillRoundedRect(b.x, b.y, b.w, b.h, rad, Color::Black);
  } else {
    roundBox(r, b, rad, true, 1, 2);
  }
  if (focus) {
    r.fillRoundedRect(b.x - 3, b.y - 3, b.w + 6, b.h + 6, rad + 3, Color::Black);
    r.fillRoundedRect(b.x - 1, b.y - 1, b.w + 2, b.h + 2, rad + 1, Color::White);
    if (active) r.fillRoundedRect(b.x, b.y, b.w, b.h, rad, Color::Black);
    else roundBox(r, b, rad, true, 1, 2);
  }
}

void iconCircle(const GfxRenderer& r, int cx, int cy, int d, Ic id, int iconSize, bool active, bool focus) {
  const Box b{cx - d / 2, cy - d / 2, d, d};
  tile(r, b, d / 2, active, focus);
  iconCenter(r, id, iconSize, cx, cy, !active);
}

void progress(const GfxRenderer& r, Box b, int percent) {
  percent = std::clamp(percent, 0, 100);
  // Track: solid 1 px black hairline centred on the bar; fill: solid black bar of full thickness, rounded ends.
  r.fillRect(b.x, b.y + b.h / 2, b.w, 1, true);
  const int fw = b.w * percent / 100;
  if (fw > 0) r.fillRoundedRect(b.x, b.y, std::max(fw, b.h), b.h, b.h / 2, Color::Black);
}

RadioIcon currentWifiIcon();
RadioIcon currentBleIcon();

namespace {
const void* statusBarContext = nullptr;
const void* statusBarOwner = nullptr;
}  // namespace

void statusBar(const GfxRenderer& r) {
  const int cy = 23;  // text centre (device px, measured on the prototype screenshot)
  struct tm t{};
  if (halClock.isAvailable() && halClock.localTime(t)) {
    char buf[12];
    if (!halClock.formatTime(buf, sizeof(buf), SETTINGS.clockFormat == 1)) buf[0] = '\0';
    textCY(r, F_14_SB, X(18), cy, buf, Align::Left);
  }
  const int right = r.getScreenWidth() - X(18);
  char pct[8];
  const int level = std::clamp<int>(powerManager.getBatteryPercentage(), 0, 100);
  snprintf(pct, sizeof(pct), "%d%%", level);
  textCY(r, F_14_SB, right, cy, pct, Align::Right);
  const int tw = r.getTextWidth(F_14_SB, pct);
  // Battery glyph 23x12 css: outline body, proportional fill, nub.
  const int bw = S(23), bh = S(12);
  const int bx = right - tw - S(4) - bw, by = cy - bh / 2;
  const int body = bw - 2;
  r.fillRoundedRect(bx, by, body, bh, 3, Color::Black);
  r.fillRoundedRect(bx + 1, by + 1, body - 2, bh - 2, 2, Color::White);
  r.fillRect(bx + body, by + bh / 2 - 2, 2, 4, true);
  if (!gpio.isUsbConnected()) {
    const int fillW = (body - 4) * level / 100;
    if (fillW > 0) r.fillRoundedRect(bx + 2, by + 2, std::max(fillW, 2), bh - 4, 1, Color::Black);
  } else {
    // Owner: a lightning bolt in the battery while the USB cable is plugged in. The battery is too small to show the
    // bolt over a level bar, so it replaces the bar; the percentage next to it still gives the level.
    static constexpr const char* kBolt[] = {".....##", "....##.", "...##..", "..##...", ".######",
                                            "######.", "...##..", "..##...", ".##....", "##....."};
    constexpr int kBoltW = 7, kBoltH = 10;
    const int ox = bx + (body - kBoltW) / 2, oy = by + (bh - kBoltH) / 2;
    for (int yy = 0; yy < kBoltH; ++yy)
      for (int xx = 0; xx < kBoltW; ++xx)
        if (kBolt[yy][xx] == '#') r.drawPixel(ox + xx, oy + yy, true);
  }
  // Radio icons, right to left of the battery. Wi-Fi shows whenever the radio is on: weak (inner arc and dot
  // cleared) while it is not linked yet, full when linked. Bluetooth likewise, with a dot when a remote is linked.
  statusBarOwner = statusBarContext;
  int ix = bx - S(8);
  const int isz = 20;
  const RadioIcon w = currentWifiIcon();
  if (w != RadioIcon::Hidden) {
    ix -= isz;
    icon(r, Ic::Wifi, isz, ix, cy - isz / 2, true);
    if (w == RadioIcon::Searching) r.fillRect(ix + isz / 4, cy - isz / 2 + isz * 9 / 16, isz / 2, isz - isz * 9 / 16, false);
    ix -= S(6);
  }
  const RadioIcon b = currentBleIcon();
  if (b != RadioIcon::Hidden) {
    ix -= isz;
    icon(r, Ic::Bluetooth, isz, ix, cy - isz / 2, true);
    if (b == RadioIcon::Linked) r.fillRect(ix + isz - 3, cy + isz / 2 - 4, 3, 3, true);
    ix -= S(6);
  }
  // New ElementX release found on the last Wi-Fi visit: a download glyph until it is installed.
  if (!updatenotice::available().empty()) {
    ix -= isz;
    icon(r, Ic::Download, isz, ix, cy - isz / 2, true);
  }
}

RadioIcon currentWifiIcon() {
  return wifiIconState(WiFi.getMode() != WIFI_OFF, WiFi.status() == WL_CONNECTED);
}

RadioIcon currentBleIcon() {
  const auto st = bleturner::status();
  return bleIconState(SETTINGS.ble.enabled != 0 && st.compiledIn, st.running, st.starting, st.connected);
}

int radioIconSignature() { return radioSignature(currentWifiIcon(), currentBleIcon()); }

void setStatusBarContext(const void* activity) { statusBarContext = activity; }
bool statusBarShownBy(const void* activity) { return activity != nullptr && statusBarOwner == activity; }

Box dockBox() {
  const int w = X(380), h = Y(92);  // owner: bigger dock (64 px buttons, 32 px icons)
  return Box{(480 - w) / 2, Y(676), w, h};
}

Box dockButton(int i) {
  const Box d = dockBox();
  const int bd = S(64);
  const int step = X(72);
  const int x0 = d.x + X(14);
  return Box{x0 + i * step, d.y + (d.h - bd) / 2, bd, bd};
}

int dockIndexAt(int x, int y) {
  const Box d = dockBox();
  if (y < d.y - 4 || y >= d.y + d.h + 4) return -1;
  for (int i = 0; i < DOCK_COUNT; i++) {
    const Box b = dockButton(i);
    if (x >= b.x - X(4) && x < b.x + b.w + X(4)) return i;
  }
  return -1;
}

bool dockPress(int x, int y, Box& b, int& rad) {
  const int i = dockIndexAt(x, y);
  if (i < 0) return false;
  b = dockButton(i);
  rad = b.w / 2;
  return true;
}

void dock(const GfxRenderer& r, int active, int focus) {
  static constexpr Ic kIc[DOCK_COUNT] = {Ic::House, Ic::Bookmark, Ic::BookOpen, Ic::Nut, Ic::Sliders};
  const Box d = dockBox();
  hardShadow(r, d, d.h / 2);
  roundBox(r, d, d.h / 2, true, 1, 2);
  for (int i = 0; i < DOCK_COUNT; i++) {
    const Box b = dockButton(i);
    const int cx = b.x + b.w / 2, cy = b.y + b.h / 2;
    iconCircle(r, cx, cy, b.w, kIc[i], 32, i == active, i == focus);
    if (i == active) disc(r, cx, b.y + b.h - S(8), 4, false);
  }
}

// Pressed-state feedback is off (owner, Dec 2026): the extra FAST refresh per tap made navigation slower and could
// leave black controls behind on quick taps. Kept as a no-op so the call sites stay simple; returns false = nothing
// drawn, so callers schedule no repaint for it.
bool pressFlash(const GfxRenderer&, Box, int) { return false; }

void listRow(const GfxRenderer& r, Box b, Ic id, const char* title, const char* subtitle, bool focus) {
  card(r, b, 16, focus);
  const int d = S(38);
  const int cx = b.x + X(14) + d / 2, cy = b.y + b.h / 2;
  iconCircle(r, cx, cy, d, id, S(20), false);
  const int tx = cx + d / 2 + X(12);
  const int chev = 20;
  const int maxW = b.x + b.w - X(14) - chev - X(8) - tx;
  if (subtitle && *subtitle) {
    textCY(r, F_14_SB, tx, cy - S(8), fit(r, F_14_SB, title, maxW).c_str());
    textCY(r, F_14_SB, tx, cy + S(9), fit(r, F_14_SB, subtitle, maxW).c_str());
  } else {
    textCY(r, F_14_SB, tx, cy, fit(r, F_14_SB, title, maxW).c_str());
  }
  iconCenter(r, Ic::ChevronRight, chev, b.x + b.w - X(14) - chev / 2, cy);
}

}  // namespace ex
