#include "LockScreenActivity.h"

#include "components/elementx/ExWallpaper.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/CoverGridHomeUi.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/LockPin.h"

namespace {
constexpr unsigned long COOLDOWN_MS = 30000;
constexpr uint8_t MAX_TRIES = 5;
// Key indices: 0..8 = digits 1..9, 9 = delete, 10 = digit 0, 11 = OK.
constexpr int KEY_DEL = 9;
constexpr int KEY_ZERO = 10;
constexpr int KEY_OK = 11;

bool isPt() {
  const auto lang = I18n::getInstance().getLanguage();
  return lang == Language::PT || lang == Language::P2;
}
}  // namespace

LockScreenActivity::LockScreenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Mode mode,
                                       std::function<void()> onUnlocked, bool cleanFirstPaint)
    : Activity(mode == Mode::Unlock ? "Lock" : "LockSetPin", renderer, mappedInput),
      mode(mode),
      onUnlocked(std::move(onUnlocked)),
      cleanFirstPaint(cleanFirstPaint) {}

void LockScreenActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

LockScreenActivity::Geometry LockScreenActivity::layout() const {
  const int W = renderer.getScreenWidth();
  const int H = renderer.getScreenHeight();
  Geometry g{};
  const int top = mode == Mode::Unlock ? 12 + CoverGridHomeUi::desktopHeaderHeight(renderer) + 8 : 24;
  const int c18 = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int c14 = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  // Title + (set mode: two hint lines) + dots sit between the header and the pad.
  const int infoH = c18 + 10 + 20 + 10 + (mode == Mode::SetPin ? 2 * c14 + 6 : c14 + 6);
  const int margin = 20;
  g.gap = 10;
  const int byWidth = (W - 2 * margin - 2 * g.gap) / 3;
  const int byHeight = (H - top - infoH - margin - 3 * g.gap) / 4;
  g.keySize = std::max(34, std::min({byWidth, byHeight, 110}));
  const int padW = 3 * g.keySize + 2 * g.gap;
  const int padH = 4 * g.keySize + 3 * g.gap;
  g.padX = (W - padW) / 2;
  g.padY = H - margin - padH;
  g.titleY = top;
  g.dotsY = top + c18 + 10;
  return g;
}

int LockScreenActivity::keyAt(int x, int y) const {
  const Geometry g = layout();
  const int rx = x - g.padX;
  const int ry = y - g.padY;
  if (rx < 0 || ry < 0) return -1;
  const int step = g.keySize + g.gap;
  const int col = rx / step;
  const int row = ry / step;
  if (col > 2 || row > 3) return -1;
  if (rx % step >= g.keySize || ry % step >= g.keySize) return -1;
  return row * 3 + col;
}

const char* LockScreenActivity::title() const {
  if (message) return message;
  const bool pt = isPt();
  if (mode == Mode::SetPin) {
    if (step == 0) return pt ? "Defina um PIN de 4 dígitos" : "Choose a 4-digit PIN";
    return pt ? "Repita o PIN para confirmar" : "Repeat the PIN to confirm";
  }
  return pt ? "Digite o PIN" : "Enter PIN";
}

void LockScreenActivity::submit() {
  if (len != 4) return;
  if (mode == Mode::Unlock) {
    if (lockpin::verify(entry)) {
      LOG_INF("LOCK", "Unlocked");
      if (onUnlocked) onUnlocked();
      return;
    }
    wrongTries++;
    len = 0;
    entry[0] = '\0';
    if (wrongTries >= MAX_TRIES) {
      wrongTries = 0;
      cooldownUntil = millis() + COOLDOWN_MS;
      message = isPt() ? "Muitas tentativas. Aguarde 30 s" : "Too many tries. Wait 30 s";
    } else {
      message = isPt() ? "PIN incorreto" : "Wrong PIN";
    }
    requestUpdate();
    return;
  }
  // SetPin
  if (step == 0) {
    memcpy(firstPin, entry, sizeof(firstPin));
    len = 0;
    entry[0] = '\0';
    step = 1;
    message = nullptr;
  } else if (strcmp(firstPin, entry) == 0) {
    if (lockpin::setPin(entry)) SETTINGS.saveToFile();
    finish();
    return;
  } else {
    len = 0;
    entry[0] = '\0';
    step = 0;
    firstPin[0] = '\0';
    message = isPt() ? "Os PINs não coincidem" : "PINs do not match";
  }
  requestUpdate();
}

void LockScreenActivity::pressKey(int key) {
  if (key < 0) return;
  if (cooldownUntil != 0) return;
  message = nullptr;
  if (key == KEY_DEL) {
    if (len > 0) entry[--len] = '\0';
  } else if (key == KEY_OK) {
    submit();
    return;
  } else if (len < 4) {
    entry[len++] = static_cast<char>('0' + (key == KEY_ZERO ? 0 : key + 1));
    entry[len] = '\0';
  }
  requestUpdate();
}

void LockScreenActivity::loop() {
  if (cooldownUntil != 0) {
    if (static_cast<long>(millis() - cooldownUntil) >= 0) {
      cooldownUntil = 0;
      message = nullptr;
      requestUpdate();
    }
    return;  // inputs ignored during the cooldown
  }

  int x = 0, y = 0;
  if (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y)) {
    const int key = keyAt(x, y);
    if (key >= 0) {
      selected = key;
      showSelection = false;
      pressKey(key);
    }
    return;
  }

  using B = MappedInputManager::Button;
  if (mappedInput.wasPressed(B::Up) || mappedInput.wasPressed(B::Down) || mappedInput.wasPressed(B::Left) ||
      mappedInput.wasPressed(B::Right) || mappedInput.wasPressed(B::Confirm)) {
    showSelection = true;
  }
  if (mappedInput.wasPressed(B::Up)) {
    selected = (selected + 9) % 12;
    requestUpdate();
  } else if (mappedInput.wasPressed(B::Down)) {
    selected = (selected + 3) % 12;
    requestUpdate();
  } else if (mappedInput.wasPressed(B::Left)) {
    selected = (selected / 3) * 3 + (selected % 3 + 2) % 3;
    requestUpdate();
  } else if (mappedInput.wasPressed(B::Right)) {
    selected = (selected / 3) * 3 + (selected % 3 + 1) % 3;
    requestUpdate();
  } else if (mappedInput.wasPressed(B::Confirm)) {
    pressKey(selected);
  } else if (mappedInput.wasPressed(B::Back)) {
    if (mode == Mode::SetPin && len == 0 && step == 0) {
      finish();  // cancel
    } else {
      pressKey(KEY_DEL);
    }
  }
}

void LockScreenActivity::render(RenderLock&&) {
  const int W = renderer.getScreenWidth();
  const Geometry g = layout();
  const auto B = EpdFontFamily::BOLD;
  renderer.clearScreen();

  // Wallpaper behind the PIN pad (spec: image on top, white panel for the pad); no header over the picture.
  bool wallpaperShown = false;
  if (mode == Mode::Unlock && wallpaper::drawFull(renderer)) {
    wallpaperShown = true;
    const int panelTop = std::max(0, g.titleY - 22);
    renderer.fillRect(0, panelTop, W, renderer.getScreenHeight() - panelTop, false);
    renderer.drawLine(0, panelTop, W - 1, panelTop);
  }

  if (!wallpaperShown && mode == Mode::Unlock && halClock.isAvailable()) {
    halClock.refresh();
    CoverGridHomeUi::drawDesktopHeader(renderer, 12);
  }
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, g.titleY, title(), true, B);

  // PIN dots.
  const int dot = 20, dotGap = 16;
  const int dotsW = 4 * dot + 3 * dotGap;
  for (int i = 0; i < 4; i++) {
    const int dx = (W - dotsW) / 2 + i * (dot + dotGap);
    if (i < len) {
      renderer.fillRoundedRect(dx, g.dotsY, dot, dot, dot / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(dx, g.dotsY, dot, dot, 2, dot / 2, true);
    }
  }

  const int c14 = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const int hintY = g.dotsY + dot + 10;
  if (mode == Mode::SetPin) {
    const bool pt = isPt();
    renderer.drawCenteredText(NOTOSANS_14_FONT_ID, hintY, pt ? "Esqueceu o PIN? Crie o arquivo" : "Forgot the PIN? Create the file",
                              true);
    renderer.drawCenteredText(NOTOSANS_14_FONT_ID, hintY + c14 + 2,
                              pt ? "/elementx-reset-pin.txt no cartão SD" : "/elementx-reset-pin.txt on the SD card", true);
  } else if (cooldownUntil == 0 && wrongTries > 0) {
    char buf[40];
    snprintf(buf, sizeof(buf), isPt() ? "%d de %d tentativas" : "%d of %d tries", wrongTries, MAX_TRIES);
    renderer.drawCenteredText(NOTOSANS_14_FONT_ID, hintY, buf, true);
  }

  // Keypad.
  const int fontId = NOTOSANS_18_FONT_ID;
  const int lh = renderer.getLineHeight(fontId);
  for (int k = 0; k < 12; k++) {
    const int kx = g.padX + (k % 3) * (g.keySize + g.gap);
    const int ky = g.padY + (k / 3) * (g.keySize + g.gap);
    const int radius = g.keySize / 2;
    if (showSelection && k == selected) {
      renderer.fillRoundedRect(kx, ky, g.keySize, g.keySize, radius, Color::LightGray);
    }
    renderer.drawRoundedRect(kx, ky, g.keySize, g.keySize, 2, radius, true);
    char label[8];
    if (k == KEY_DEL) {
      snprintf(label, sizeof(label), "<");
    } else if (k == KEY_OK) {
      snprintf(label, sizeof(label), "OK");
    } else {
      snprintf(label, sizeof(label), "%d", k == KEY_ZERO ? 0 : k + 1);
    }
    const int tw = renderer.getTextWidth(fontId, label, B);
    renderer.drawText(fontId, kx + (g.keySize - tw) / 2, ky + (g.keySize - lh) / 2, label, true, B);
  }

  // A fresh wake still shows the retained sleep image: clean it on the first paint.
  const bool full = cleanFirstPaint && !firstPaintDone;
  firstPaintDone = true;
  renderer.displayBuffer(full ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}
