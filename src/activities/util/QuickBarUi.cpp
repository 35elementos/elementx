#include "QuickBarUi.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "components/elementx/ExFonts.h"

namespace qb {
namespace {
using ex::Align;
using ex::Box;
using ex::Ic;

constexpr int kThumb = 26;

void slider(const GfxRenderer& r, int x0, int x1, int cy, int permille) {
  const int tx0 = x0 + kThumb / 2, tx1 = x1 - kThumb / 2;
  const int tx = tx0 + (tx1 - tx0) * std::clamp(permille, 0, 1000) / 1000;
  ex::roundBox(r, Box{x0, cy - 4, x1 - x0, 8}, 4, true, 1, 3);
  if (tx > x0 + 4) r.fillRoundedRect(x0, cy - 4, tx - x0, 8, 4, Color::Black);
  ex::disc(r, tx, cy, kThumb, true);
  ex::disc(r, tx, cy, kThumb - 4, false);
}

// Round / pill button with a centred icon; active = solid black.
// Girar glyph: a clockwise turn arrow (open at the top right, arrowhead at its end) wide enough to hold "90°".
void rotateGlyph(const GfxRenderer& r, int cx, int cy, bool ink) {
  constexpr float R = 18.0f, th = 2.2f, kPi = 3.14159265f;
  constexpr float gapFrom = -80.0f, gapTo = -28.0f;  // degrees, screen y down (-90 = top)
  for (int dy = -21; dy <= 21; ++dy)
    for (int dx = -21; dx <= 21; ++dx) {
      const float d = std::sqrt(static_cast<float>(dx * dx + dy * dy));
      if (d < R - th || d >= R) continue;
      const float a = std::atan2(static_cast<float>(dy), static_cast<float>(dx)) * 180.0f / kPi;
      if (a > gapFrom && a < gapTo) continue;
      r.drawPixel(cx + dx, cy + dy, ink);
    }
  // Arrowhead where the clockwise stroke ends (gapFrom), pointing along the turn.
  const float a = gapFrom * kPi / 180.0f, rm = R - th / 2;
  const float px = cx + rm * std::cos(a), py = cy + rm * std::sin(a);
  const float tx = -std::sin(a), ty = std::cos(a), nx = std::cos(a), ny = std::sin(a);
  const int xs[3] = {static_cast<int>(std::lround(px + tx * 6)), static_cast<int>(std::lround(px - nx * 5 - tx * 1)),
                     static_cast<int>(std::lround(px + nx * 5 - tx * 1))};
  const int ys[3] = {static_cast<int>(std::lround(py + ty * 6)), static_cast<int>(std::lround(py - ny * 5 - ty * 1)),
                     static_cast<int>(std::lround(py + ny * 5 - ty * 1))};
  r.fillPolygon(xs, ys, 3, ink);
}

void btn(const GfxRenderer& r, Box b, Ic ic, bool active) {
  if (active) r.fillRoundedRect(b.x, b.y, b.w, b.h, b.h / 2, Color::Black);
  else ex::roundBox(r, b, b.h / 2, true, 1, 3);
  if (ic == Ic::Rotate) {
    // Girar: a large turn arrow with "90°" inside, so it reads as "one quarter turn per tap".
    rotateGlyph(r, b.x + b.w / 2, b.y + b.h / 2, !active);
    ex::textCY(r, ex::F_14_SB, b.x + b.w / 2, b.y + b.h / 2 + 1, "90\xC2\xB0", Align::Center, !active);
    return;
  }
  ex::iconCenter(r, ic, 24, b.x + b.w / 2, b.y + b.h / 2, !active);
}
}  // namespace

int Bar::permille(const Hit& h, int x) {
  const int x0 = h.box.x + h.pad, x1 = h.box.x + h.box.w - h.pad;
  if (x1 <= x0) return 0;
  return std::clamp((x - x0) * 1000 / (x1 - x0), 0, 1000);
}

Hit Bar::hit(int x, int y) const {
  for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i)
    if (hits_[i].box.contains(x, y)) return hits_[i];
  return Hit{};
}

void Bar::draw(const GfxRenderer& r, const Data& d) {
  hits_.clear();
  const int W = r.getScreenWidth(), H = r.getScreenHeight();
  const bool wide = W > H;  // landscape: a compact full-width top strip, the counterpart of the text-sheet bottom strip
  const int cw = wide ? W - 16 : std::min(W - 32, 560);
  const int cx = (W - cw) / 2;
  const int pad = 24, inner = cw - 2 * pad;
  const int top = 12;
  int y = top + 20;
  const bool light = d.hasLight;
  const int sliders = (light ? 1 : 0) + (light && d.hasWarmth ? 1 : 0);
  // Layout first (height), then paint.
  const int sliderRows = wide ? (sliders ? 1 : 0) : sliders;
  const int h = wide ? 20 + sliderRows * 84 + 76 /*buttons + lock in one row*/ + 20 + 14 /*grabber*/
                     : 20 + sliderRows * 84 + 76 /*buttons*/ + 16 + 56 /*lock*/ + 20 + 14 /*grabber*/;
  panel_ = Box{cx, top, cw, h};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);

  // One labelled slider between x0 and x1 (+ optional toggle button at the right end).
  const auto row = [&](int x0, int x1, const char* label, int value, Act act, bool withToggle) {
    ex::textCY(r, ex::F_14_SB, x0, y + 12, label, Align::Left);
    char v[12];
    snprintf(v, sizeof(v), "%d%%", value);
    const int trackX1 = x1 - (withToggle ? 64 : 0);
    ex::textCY(r, ex::F_14_SB, trackX1, y + 12, v, Align::Right);
    slider(r, x0, trackX1, y + 52, value * 10);
    add(Box{x0 - 8, y + 28, trackX1 - x0 + 16, 56}, act, 8 + kThumb / 2);
    if (withToggle) {
      const Box t{x1 - 52, y + 26, 52, 52};
      btn(r, t, Ic::Sun, d.lightOn);
      add(t, Act::LightToggle);
    }
  };
  if (light) {
    if (wide) {
      const int gap = 32, half = (inner - gap) / 2;
      row(cx + pad, cx + pad + half, ex::T("Brilho", "Brightness"), d.brightness, Act::Brightness, d.lightToggle);
      if (d.hasWarmth)
        row(cx + pad + half + gap, cx + cw - pad, ex::T("Temperatura", "Temperature"), d.warmth, Act::Warmth, false);
      y += 84;
    } else {
      row(cx + pad, cx + cw - pad, ex::T("Brilho", "Brightness"), d.brightness, Act::Brightness, d.lightToggle);
      y += 84;
      if (d.hasWarmth) {
        row(cx + pad, cx + cw - pad, ex::T("Temperatura", "Temperature"), d.warmth, Act::Warmth, false);
        y += 84;
      }
    }
  }

  // Quick buttons: night, full refresh (Atualizar tela), rotate (Girar), touch lock, Bluetooth.
  struct Tile { Ic ic; Act act; bool on; };
  std::vector<Tile> tiles = {{Ic::Moon, Act::Night, d.night},
                             {Ic::Sparkles, Act::Refresh, false},  // Atualizar tela: clean-screen sparkle, unlike Girar
                             {Ic::Rotate, Act::Rotate, d.rotating},  // inked while the screen turns
                             {d.touchOn ? Ic::Pointer : Ic::Unlock, Act::Touch, d.touchOn}};
  if (d.bleAvail) tiles.push_back({d.ble ? Ic::Bluetooth : Ic::BluetoothOff, Act::Ble, d.ble});
  const int n = static_cast<int>(tiles.size());
  const int bs = 56;
  // Portrait: buttons span the card; landscape: they sit in the left part of the same row as "Bloquear tela".
  const int btnSpan = wide ? std::min(inner / 2, n * 88) : inner;
  for (int i = 0; i < n; i++) {
    const int bx = cx + pad + (btnSpan - bs) * i / std::max(1, n - 1);
    const Box b{bx, y + 6, bs, bs};
    btn(r, b, tiles[i].ic, tiles[i].on);
    add(b, tiles[i].act);
  }
  Box lock;
  if (wide) {
    const int lx = cx + pad + btnSpan + 32;
    lock = Box{lx, y + 6, cx + cw - pad - lx, 56};
    y += 76 + 20;
  } else {
    y += 76 + 16;
    lock = Box{cx + pad, y, inner, 56};
    y += 56 + 20;
  }
  ex::roundBox(r, lock, 28, true, 1, 3);
  ex::iconCenter(r, Ic::Lock, 24, lock.x + lock.w / 2 - 66, lock.y + lock.h / 2);
  ex::textCY(r, ex::F_14_SB, lock.x + lock.w / 2 - 44, lock.y + lock.h / 2, ex::T("Bloquear tela", "Lock screen"),
             Align::Left);
  add(lock, Act::Lock);
  r.fillRoundedRect(cx + cw / 2 - 22, y, 44, 4, 2, Color::Black);  // grabber: swipe up closes
}

}  // namespace qb
