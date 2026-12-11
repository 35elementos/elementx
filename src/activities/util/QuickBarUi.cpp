#include "QuickBarUi.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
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
void btn(const GfxRenderer& r, Box b, Ic ic, bool active) {
  if (active) r.fillRoundedRect(b.x, b.y, b.w, b.h, b.h / 2, Color::Black);
  else ex::roundBox(r, b, b.h / 2, true, 1, 3);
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
  const int W = r.getScreenWidth();
  const int cw = std::min(W - 32, 560);
  const int cx = (W - cw) / 2;
  const int pad = 24, inner = cw - 2 * pad;
  const int top = 12;
  int y = top + 20;
  // Layout first (height), then paint.
  const bool light = d.hasLight;
  const int rows = (light ? 1 : 0) + (light && d.hasWarmth ? 1 : 0);
  const int h = 20 + rows * 84 + 76 /*buttons*/ + 16 + 56 /*lock*/ + 20 + 14 /*grabber*/;
  panel_ = Box{cx, top, cw, h};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);

  const auto row = [&](const char* label, int value, Act act, bool withToggle) {
    ex::textCY(r, ex::F_14_SB, cx + pad, y + 12, label, Align::Left);
    char v[12];
    snprintf(v, sizeof(v), "%d%%", value);
    ex::textCY(r, ex::F_14_SB, cx + cw - pad - (withToggle ? 64 : 0), y + 12, v, Align::Right);
    const int trackX1 = cx + cw - pad - (withToggle ? 64 : 0);
    slider(r, cx + pad, trackX1, y + 52, value * 10);
    add(Box{cx + pad - 8, y + 28, trackX1 - cx - pad + 16, 56}, act, 8 + kThumb / 2);
    if (withToggle) {
      const Box t{cx + cw - pad - 52, y + 26, 52, 52};
      btn(r, t, Ic::Sun, d.lightOn);
      add(t, Act::LightToggle);
    }
    y += 84;
  };
  if (light) {
    row(ex::T("Brilho", "Brightness"), d.brightness, Act::Brightness, d.lightToggle);
    if (d.hasWarmth) row(ex::T("Temperatura", "Temperature"), d.warmth, Act::Warmth, false);
  }

  // Quick buttons: night, refresh, rotate (Girar), touch lock, Bluetooth.
  struct Tile { Ic ic; Act act; bool on; };
  std::vector<Tile> tiles = {{Ic::Moon, Act::Night, d.night},
                             {Ic::Refresh, Act::Refresh, false},
                             {Ic::Rotate, Act::Rotate, false},
                             {d.touchOn ? Ic::Pointer : Ic::Unlock, Act::Touch, d.touchOn}};
  if (d.bleAvail) tiles.push_back({d.ble ? Ic::Bluetooth : Ic::BluetoothOff, Act::Ble, d.ble});
  const int n = static_cast<int>(tiles.size());
  const int bs = 56;
  for (int i = 0; i < n; i++) {
    const int bx = cx + pad + (inner - bs) * i / std::max(1, n - 1);
    const Box b{bx, y + 6, bs, bs};
    btn(r, b, tiles[i].ic, tiles[i].on);
    add(Box{bx - 4, y + 2, bs + 8, bs + 8}, tiles[i].act);
  }
  y += 76 + 16;
  const Box lock{cx + pad, y, inner, 56};
  ex::roundBox(r, lock, 28, true, 1, 3);
  ex::iconCenter(r, Ic::Lock, 24, lock.x + lock.w / 2 - 66, lock.y + lock.h / 2);
  ex::textCY(r, ex::F_14_SB, lock.x + lock.w / 2 - 44, lock.y + lock.h / 2, ex::T("Bloquear tela", "Lock screen"),
             Align::Left);
  add(lock, Act::Lock);
  y += 56 + 20;
  r.fillRoundedRect(cx + cw / 2 - 22, y, 44, 4, 2, Color::Black);  // grabber: swipe up closes
}

}  // namespace qb
