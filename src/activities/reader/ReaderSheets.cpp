#include "ReaderSheets.h"
#include "ReaderStylePresets.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "CrossPointSettings.h"
#include "components/elementx/ExFontChips.h"

extern HalClock halClock;
extern HalPowerManager powerManager;

namespace rs {
namespace {
using ex::Align;
using ex::Box;
using ex::Ic;

bool pt() {
  const auto lang = I18n::getInstance().getLanguage();
  return lang == Language::PT || lang == Language::P2;
}
const char* T(const char* p, const char* e) { return pt() ? p : e; }

constexpr int kSheetX = 16, kSheetW = 448, kSheetBottom = 786;
constexpr int kPadX = 34;  // content left (sheet x + 18)
constexpr int kRight = 446;

// Switch 54x30, centred on (cx, cy).
void drawSwitch(const GfxRenderer& r, int cx, int cy, bool on) {
  const Box b{cx - 27, cy - 15, 54, 30};
  if (on) {
    r.fillRoundedRect(b.x, b.y, b.w, b.h, 15, Color::Black);
    ex::disc(r, cx + 12, cy, 22, false);
  } else {
    ex::roundBox(r, b, 15, true, 1, 3);
    ex::disc(r, cx - 12, cy, 22, true);
    ex::disc(r, cx - 12, cy, 20, false);
  }
}

// Slider: track x0..x1 (incl. thumb room), centred on cy.
void drawSlider(const GfxRenderer& r, int x0, int x1, int cy, int permille) {
  constexpr int kThumb = 26;
  const int tx0 = x0 + kThumb / 2, tx1 = x1 - kThumb / 2;
  const int tx = tx0 + (tx1 - tx0) * std::clamp(permille, 0, 1000) / 1000;
  ex::roundBox(r, Box{x0, cy - 4, x1 - x0, 8}, 4, true, 1, 3);
  if (tx > x0 + 4) r.fillRoundedRect(x0, cy - 4, tx - x0, 8, 4, Color::Black);
  ex::disc(r, tx, cy, kThumb, true);
  ex::disc(r, tx, cy, kThumb - 4, false);
}

// Value balloon above a slider thumb.
void drawBalloon(const GfxRenderer& r, int x0, int x1, int cy, int permille, const char* text) {
  constexpr int kThumb = 26;
  const int tx = x0 + kThumb / 2 + (x1 - x0 - kThumb) * std::clamp(permille, 0, 1000) / 1000;
  const int w = r.getTextWidth(ex::F_14_SB, text) + 20;
  const Box b{tx - w / 2, cy - 38, w, 24};
  ex::hardShadow(r, b, 12);
  ex::roundBox(r, b, 12, true, 1, 3);
  ex::textCY(r, ex::F_14_SB, tx, cy - 26, text, Align::Center);
}

// Segmented control inside box b; selected segment solid black.
void drawSeg(const GfxRenderer& r, Box b, const char* const* labels, int n, int sel) {
  ex::roundBox(r, b, b.h / 2, true, 1, 3);
  const int sw = b.w / n;
  for (int i = 0; i < n; i++) {
    const Box s{b.x + i * sw, b.y, sw, b.h};
    if (i == sel) r.fillRoundedRect(s.x + 2, s.y + 2, s.w - 4, s.h - 4, (s.h - 4) / 2, Color::Black);
    ex::textCY(r, i == sel ? ex::F_14_SB : ex::F_14_SB, s.x + s.w / 2, s.y + s.h / 2 + 1, labels[i], Align::Center,
               i != sel);
  }
}

// Alignment glyph (17x13): four 2 px lines.
void drawAlignGlyph(const GfxRenderer& r, int cx, int cy, int mode, bool ink) {
  // 0 Esquerda, 1 Centro, 2 Justificado.
  static const int widths[3][4] = {{17, 11, 17, 8}, {17, 11, 15, 9}, {17, 17, 17, 17}};
  for (int i = 0; i < 4; i++) {
    const int w = widths[mode][i];
    const int x = mode == 1 ? cx - w / 2 : cx - 8;
    r.fillRect(x, cy - 7 + i * 5, w, 2, ink);
  }
}

std::string pct(int v) {
  char b[16];
  snprintf(b, sizeof(b), "%d%%", v);
  return b;
}

}  // namespace

int Sheets::permille(const Hit& h, int x) {
  const int x0 = h.box.x + h.pad, x1 = h.box.x + h.box.w - h.pad;
  if (x1 <= x0) return 0;
  return std::clamp((x - x0) * 1000 / (x1 - x0), 0, 1000);
}

int Sheets::chapterListRows() { return 7; }

Hit Sheets::hit(int x, int y) const {
  for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i)
    if (hits_[i].box.contains(x, y)) return hits_[i];
  return Hit{};
}

uint8_t marginSetting(int idx) {
  static const uint8_t v[] = {5, 15, 30};
  return v[std::clamp(idx, 0, 2)];
}
int marginIndex(uint8_t s) { return s <= 10 ? 0 : (s <= 20 ? 1 : 2); }

void Sheets::header(const GfxRenderer& r, const char* title, const char* sub, int top) {
  ex::textCY(r, ex::F_14_SB, kPadX, top + 29, title, Align::Left);
  if (sub) ex::textCY(r, ex::F_14_SB, kPadX, top + 50, sub, Align::Left);
  ex::iconCircle(r, 435, top + 29, 36, Ic::Close, 20, false);
  add(Box{409, top + 3, 52, 52}, Act::Close);
}

void Sheets::draw(const GfxRenderer& r, const Data& d) {
  hits_.clear();
  switch (kind) {
    case Kind::Menu: drawMenu(r, d); break;
    case Kind::Text: drawText(r, d); break;
    case Kind::Light: drawLight(r, d); break;
    case Kind::Chapters: drawChapters(r, d); break;
    case Kind::Search: drawSearch(r, d); break;
    default: break;
  }
}

// ---------------------------------------------------------------- tap menu (7 tiles)
void Sheets::drawMenu(const GfxRenderer& r, const Data& d) {
  panel_ = Box{16, 563, 448, 148};
  ex::card(r, panel_, 22, false, true);
  struct Tile {
    Box b;
    Ic ic;
    const char* label;
    Act act;
    bool active;
  };
  const Tile tiles[7] = {
      {{27, 577, 102, 57}, Ic::Grid, T("Biblioteca", "Library"), Act::Library, false},
      {{135, 577, 102, 57}, Ic::Count, T("Fonte", "Font"), Act::OpenText, false},
      {{244, 577, 101, 57}, Ic::Sun, T("Luz", "Light"), Act::OpenLight, false},
      {{352, 577, 101, 57}, d.bookmarked ? Ic::BookmarkFill : Ic::Bookmark, T("Marcador", "Bookmark"), Act::Bookmark,
       d.bookmarked},
      {{27, 641, 138, 57}, Ic::List, T("Cap\xC3\xADtulos", "Chapters"), Act::OpenChapters, false},
      {{171, 641, 138, 57}, Ic::Search, T("Buscar", "Search"), Act::OpenSearch, false},
      {{315, 641, 138, 57}, Ic::Sliders, T("Mais", "More"), Act::Classic, false},
  };
  add(panel_, Act::Panel);
  for (int i = 0; i < 7; i++) {
    const Tile& t = tiles[i];
    ex::tile(r, t.b, 18, t.active, focus == i);
    const int cx = t.b.x + t.b.w / 2;
    if (t.ic == Ic::Count) {
      ex::textCY(r, ex::F_20_SB, cx, t.b.y + 19, "Aa", Align::Center, !t.active);
    } else {
      ex::iconCenter(r, t.ic, 24, cx, t.b.y + 20, !t.active);
    }
    ex::textCY(r, ex::F_14_SB, cx, t.b.y + 41, t.label, Align::Center, !t.active);
    add(t.b, t.act);
  }
}

// ---------------------------------------------------------------- Luz
void Sheets::drawLight(const GfxRenderer& r, const Data& d) {
  const int top = 455;
  panel_ = Box{kSheetX, top, kSheetW, kSheetBottom - top};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  header(r, T("Luz frontal", "Frontlight"), nullptr, top);
  ex::textCY(r, ex::F_14_SB, kPadX, top + 93, T("Luz ligada", "Light on"), Align::Left);
  drawSwitch(r, 418, top + 93, d.lightOn);
  add(Box{356, top + 65, 100, 52}, Act::LightOn);
  ex::textCY(r, ex::F_14_SB, kPadX, top + 118, T("Modo escuro", "Dark mode"), Align::Left);
  ex::textCY(r, ex::F_14_SB, kPadX, top + 136, T("Página escura, texto claro", "Dark page, light text"), Align::Left);
  drawSwitch(r, 418, top + 127, d.dark);
  add(Box{356, top + 117, 100, 52}, Act::Dark);

  ex::textCY(r, ex::F_14_SB, kPadX, top + 165, T("Brilho", "Brightness"), Align::Left);
  const std::string bp = pct(d.brightness);
  ex::textCY(r, ex::F_14_SB, kRight, top + 165, bp.c_str(), Align::Right);
  drawBalloon(r, 37, 447, top + 220, d.brightness * 10, bp.c_str());
  drawSlider(r, 37, 447, top + 220, d.brightness * 10);
  add(Box{29, top + 200, 426, 40}, Act::Brightness, 0, 13);

  ex::textCY(r, ex::F_14_SB, kPadX, top + 263, T("Temperatura", "Temperature"), Align::Left);
  const char* tw = d.warmth < 34 ? T("Fria", "Cool") : (d.warmth > 66 ? T("Quente", "Warm") : T("Neutra", "Neutral"));
  ex::textCY(r, ex::F_14_SB, kRight, top + 263, tw, Align::Right);
  drawSlider(r, 37, 447, top + 290, d.warmth * 10);
  add(Box{29, top + 270, 426, 40}, Act::Warmth, 0, 13);
}

// ---------------------------------------------------------------- Fonte / Texto
// Compact floating sheet (docs/design/DECISIONS.md, item 2): everything fits without scrolling and the page stays
// visible above it so live changes can be seen. Rows, top to bottom: font chips, size steps, spacing | alignment,
// margins | bionic, presets, auto turn, "Mais opcoes".
namespace {
constexpr int kTextSheetH = 470;      // portrait bottom sheet (main and Mais panels share the height)
constexpr int kTextSheetHLand = 252;  // landscape: full-width bottom strip

// Rounded control with a black hairline (active = solid black); focus adds the key-navigation ring behind it.
void ctl(const GfxRenderer& r, Box b, int rad, bool active, bool focus) {
  if (focus) {
    r.fillRoundedRect(b.x - 3, b.y - 3, b.w + 6, b.h + 6, rad + 3, Color::Black);
    r.fillRoundedRect(b.x - 1, b.y - 1, b.w + 2, b.h + 2, rad + 1, Color::White);
  }
  if (active) r.fillRoundedRect(b.x, b.y, b.w, b.h, rad, Color::Black);
  else ex::roundBox(r, b, rad, true, 1, 3);
}

// Line-spacing glyph: four 2 px lines, gap 3 / 5 / 7 px.
void drawSpacingGlyph(const GfxRenderer& r, int cx, int cy, int mode, bool ink) {
  const int step = 5 + mode * 2;
  const int total = 3 * step + 2;
  for (int i = 0; i < 4; i++) r.fillRect(cx - 8, cy - total / 2 + i * step, 16, 2, ink);
}

// Margin glyph: page outline with a text block inset by 2 / 4 / 6 px.
void drawMarginGlyph(const GfxRenderer& r, int cx, int cy, int mode, bool ink) {
  const int w = 20, h = 26, x = cx - w / 2, y = cy - h / 2;
  r.drawRect(x, y, w, h, 1, ink);
  const int inset = 3 + mode * 2;
  for (int i = 0; i < 3; i++) r.fillRect(x + inset, y + 6 + i * 6, w - 2 * inset, 2, ink);
}

// "Aa" specimen of one font chip: the baked glyphs, or the family's initials when none were baked.
void drawChipFace(const GfxRenderer& r, const Box& c, const char* family, bool ink) {
  const ex::ChipSpecimen* sp = ex::chipSpecimen(family);
  if (!sp) {
    char ini[3] = {family[0], family[0] ? family[1] : '\0', '\0'};
    ex::textCY(r, ex::F_14_SB, c.x + c.w / 2, c.y + c.h / 2, ini, Align::Center, ink);
    return;
  }
  const int x0 = c.x + (c.w - sp->w) / 2, y0 = c.y + (c.h - sp->h) / 2;
  const int stride = (sp->w + 7) / 8;
  for (int y = 0; y < sp->h; y++)
    for (int x = 0; x < sp->w; x++)
      if (sp->bits[y * stride + x / 8] & (0x80 >> (x % 8))) r.drawPixel(x0 + x, y0 + y, ink);
}
}  // namespace

namespace {
using GlyphFn = void (*)(const GfxRenderer&, int, int, int, bool);
}

void Sheets::drawText(const GfxRenderer& r, const Data& d) {
  const bool land = r.getScreenWidth() > r.getScreenHeight();
  const int W = r.getScreenWidth(), H = r.getScreenHeight();
  const bool more = textPage == 1;
  // Portrait: bottom sheet that keeps a good share of the book visible. Landscape: full-width bottom strip.
  const int sheetH = land ? kTextSheetHLand : kTextSheetH;
  const int sx = land ? 8 : kSheetX, sw = land ? W - 16 : kSheetW;
  const int bottom = land ? H - 8 : kSheetBottom;
  const int top = bottom - sheetH;
  panel_ = Box{sx, top, sw, sheetH};
  ex::card(r, panel_, land ? 18 : 22, false, true);
  add(panel_, Act::Panel);
  r.fillRoundedRect(sx + sw / 2 - 22, top + 8, 44, 4, 2, Color::Black);  // grabber: swipe the sheet down to close
  maxScroll_ = 0;
  scroll = 0;
  focusList_.clear();
  int fi = 0;  // running focus index
  // Registers a hit that the physical keys can reach; returns whether it holds the focus ring.
  const auto foc = [&](Box b, Act a, int v = 0) {
    add(b, a, v);
    focusList_.push_back({b, a, v, 0});
    return focus == fi++;
  };
  const auto seg = [&](Box b, int n, int sel, Act act, GlyphFn glyph) {
    ex::roundBox(r, b, b.h / 2, true, 1, 3);
    const int segW = b.w / n;
    for (int i = 0; i < n; i++) {
      const Box s{b.x + i * segW, b.y, segW, b.h};
      const bool f = foc(s, act, i);
      if (f) {
        r.fillRoundedRect(s.x, s.y, s.w, s.h, s.h / 2, Color::Black);
        r.fillRoundedRect(s.x + 2, s.y + 2, s.w - 4, s.h - 4, (s.h - 4) / 2, Color::White);
      }
      const bool on = i == sel;
      if (on) r.fillRoundedRect(s.x + 2, s.y + 2, s.w - 4, s.h - 4, (s.h - 4) / 2, Color::Black);
      glyph(r, s.x + s.w / 2, s.y + s.h / 2, i, !on);
    }
  };
  // Round button with a centred icon.
  const auto iconBtn = [&](Box b, Act a, int v, Ic ic, int isz) {
    const bool f = foc(b, a, v);
    ctl(r, b, b.h / 2, false, f);
    ex::iconCenter(r, ic, isz, b.x + b.w / 2, b.y + b.h / 2);
  };
  // Font chips: round "Aa" buttons; paged with chevrons only when they do not fit one row.
  const auto chips = [&](int areaX, int areaW, int cy, int maxD) {
    const int n = static_cast<int>(d.fonts.size());
    const bool paged = n > kChipsOneRow;
    const int perPage = paged ? kChipsPerPage : n;
    chipScroll = std::clamp(chipScroll, 0, std::max(0, n - perPage));
    const int arrow = 52;
    const int ax = paged ? areaX + arrow + 4 : areaX, aw = paged ? areaW - 2 * (arrow + 4) : areaW;
    const int kD = std::clamp((aw - (perPage - 1) * 8) / std::max(1, perPage), 52, maxD);
    const int gap = perPage > 1 ? std::min(16, (aw - perPage * kD) / (perPage - 1)) : 0;
    const int groupW = perPage * kD + (perPage - 1) * gap;
    const int x0 = ax + (aw - groupW) / 2;
    const int pad = std::min(4, gap / 2);
    for (int k = 0; k < perPage && chipScroll + k < n; k++) {
      const int i = chipScroll + k;
      const Box c{x0 + k * (kD + gap), cy - kD / 2, kD, kD};
      const bool sel = i == d.fontIdx;
      const bool f = foc(c, Act::Font, i);
      (void)pad;
      ctl(r, c, kD / 2, sel, f);
      // The built-in font (always the first chip) gets a heavier ring to set it apart from the card fonts.
      if (i == 0 && !sel) r.drawRoundedRect(c.x, c.y, c.w, c.h, 3, kD / 2, true);
      drawChipFace(r, c, d.fonts[i].c_str(), !sel);
    }
    if (paged) {
      for (int dir = -1; dir <= 1; dir += 2) {
        const bool can = dir < 0 ? chipScroll > 0 : chipScroll + perPage < n;
        if (!can) continue;
        const Box cb{dir < 0 ? areaX : areaX + areaW - arrow, cy - arrow / 2, arrow, arrow};
        iconBtn(cb, Act::ChipPage, dir, dir < 0 ? Ic::ChevronLeft : Ic::ChevronRight, 20);
      }
    }
  };
  // Style presets, icons only: three "A" glyphs of growing size (Conforto 128 % | Padrao 142 % | Grande 192 %) and
  // a star for "Meu estilo". Black = the active one.
  const auto presets = [&](int x0, int y, int totalW, int h) {
    constexpr int kGap = 8;
    const int n = kStylePresetCount + 1;
    const int bw = (totalW - (n - 1) * kGap) / n;
    static const int glyphFont[kStylePresetCount] = {ex::F_14_SB, ex::F_20_SB, ex::F_28_SB};
    for (int i = 0; i < n; i++) {
      const Box b{x0 + i * (bw + kGap), y, bw, h};
      const bool on = d.preset == i;
      const bool f = foc(b, Act::Style, i);
      ctl(r, b, h / 2, on, f);
      if (i < kStylePresetCount)
        ex::textCY(r, glyphFont[i], b.x + b.w / 2, b.y + b.h / 2, "A", Align::Center, !on);
      else
        ex::iconCenter(r, Ic::Star, 24, b.x + b.w / 2, b.y + b.h / 2, !on);
    }
  };
  // Size: round "-" / "+" buttons (10 % steps, hold repeats) at both ends of a compact 70..220 % slider, the live
  // value on the right. The page keys still step one font size.
  const auto sizeSlider = [&](int x0, int x1, int cy, int hh) {
    constexpr int kB = 48, kGap = 12;
    const Box minus{x0 - 8, cy - kB / 2, kB, kB};
    const Box plus{x1 - 72 - kB, cy - kB / 2, kB, kB};
    const int trackX0 = minus.x + kB + kGap, trackX1 = plus.x - kGap;
    for (int i = 0; i < 2; i++) {
      const Box& b = i == 0 ? minus : plus;
      const bool f = foc(b, i == 0 ? Act::SizeMinus : Act::SizePlus, 10);
      ctl(r, b, kB / 2, false, f);
      const int cx = b.x + kB / 2;
      r.fillRect(cx - 9, cy - 1, 18, 3, true);
      if (i == 1) r.fillRect(cx - 1, cy - 9, 3, 18, true);
    }
    const int pm = std::clamp((d.sizePct - 70) * 1000 / 150, 0, 1000);
    drawSlider(r, trackX0, trackX1, cy, pm);
    add(Box{trackX0 - 8, cy - hh / 2, trackX1 - trackX0 + 16, hh}, Act::SizeSlider, 0, 8 + 13);
    char b[16];
    snprintf(b, sizeof(b), "%d%%", d.sizePct);
    ex::textCY(r, ex::F_20_SB, x1, cy, b, Align::Right);
  };
  const auto bionicBtn = [&](Box b, bool withLabel) {
    const bool f = foc(b, Act::Bionic);
    ctl(r, b, b.h / 2, d.bionic, f);
    if (!withLabel) {
      ex::textCY(r, ex::F_20_SB, b.x + b.w / 2, b.y + b.h / 2, "B", Align::Center, !d.bionic);
      return;
    }
    ex::textCY(r, ex::F_14_SB, b.x + 22, b.y + b.h / 2, T("Leitura bi\xC3\xB4nica", "Bionic reading"), Align::Left,
               !d.bionic);
    const int sx2 = b.x + b.w - 20 - 22, sy = b.y + b.h / 2;
    if (d.bionic) {
      ex::roundBox(r, Box{sx2 - 22, sy - 13, 44, 26}, 13, true, 1, 3);
      ex::disc(r, sx2 + 11, sy, 20, false);
    } else {
      ex::roundBox(r, Box{sx2 - 22, sy - 13, 44, 26}, 13, true, 1, 3);
      ex::disc(r, sx2 - 11, sy, 20, true);
    }
  };
  const auto autoSeg = [&](Box b) {
    static const char* const autos[] = {"Off", "15s", "30s", "45s", "60s"};
    drawSeg(r, b, autos, 5, d.autoIdx);
    const int segW = b.w / 5;
    for (int i = 0; i < 5; i++) {
      const Box s{b.x + i * segW, b.y, segW, b.h};
      if (foc(s, Act::Auto, i)) ex::roundBox(r, Box{s.x + 1, s.y + 1, s.w - 2, s.h - 2}, (s.h - 2) / 2, false, 2, 3);
    }
  };
  const auto backBtn = [&](Box b) {
    const bool f = foc(b, Act::TextPage, 0);
    ctl(r, b, b.h / 2, false, f);
    ex::iconCenter(r, Ic::ChevronLeft, 20, b.x + 26, b.y + b.h / 2);
    ex::textCY(r, ex::F_14_SB, b.x + 48, b.y + b.h / 2, T("Mais", "More"), Align::Left);
  };
  const auto settingsBtn = [&](Box b) {
    const bool f = foc(b, Act::More);
    ctl(r, b, b.h / 2, false, f);
    ex::iconCenter(r, Ic::Settings2, 20, b.x + 30, b.y + b.h / 2);
    ex::textCY(r, ex::F_14_SB, b.x + 54, b.y + b.h / 2, T("Ajustes", "Settings"), Align::Left);
  };
  const auto moreBtn = [&](Box b) {
    const bool f = foc(b, Act::TextPage, 1);
    ctl(r, b, b.h / 2, false, f);
    ex::textCY(r, ex::F_14_SB, b.x + b.w / 2 - 10, b.y + b.h / 2, T("Mais", "More"), Align::Center);
    ex::iconCenter(r, Ic::ChevronRight, 20, b.x + b.w / 2 + 28, b.y + b.h / 2);
  };

  if (land) {
    constexpr int kPad = 20, kColGap = 24;
    const int colW = (sw - 2 * kPad - kColGap) / 2;
    const int lx = sx + kPad, rx = lx + colW + kColGap;
    if (!more) {
      presets(lx, top + 22, sw - 2 * kPad, 56);
      chips(lx, colW, top + 122, 60);
      seg(Box{rx, top + 92, colW, 60}, 3, d.spacing, Act::Spacing, drawSpacingGlyph);
      sizeSlider(lx + 8, lx + colW - 4, top + 204, 60);
      moreBtn(Box{rx, top + 174, colW, 60});
    } else {
      backBtn(Box{lx, top + 22, colW, 56});
      seg(Box{rx, top + 22, colW, 56}, 3, d.margin, Act::Margin, drawMarginGlyph);
      settingsBtn(Box{lx, top + 96, colW, 56});
      seg(Box{rx, top + 96, colW, 56}, 3, d.align, Act::Align, drawAlignGlyph);
      bionicBtn(Box{lx, top + 170, 96, 56}, false);
      autoSeg(Box{lx + 108, top + 170, colW - 108, 56});
    }
    if (d.busy) ex::textCY(r, ex::F_14_SB, sx + sw / 2, top + 20, "\xE2\x80\xA6", Align::Center);
    return;
  }

  // ---- portrait (content x 34..446)
  if (!more) {
    presets(34, top + 28, 412, 56);
    chips(34, 412, top + 146, 68);
    sizeSlider(42, 446, top + 238, 64);
    seg(Box{34, top + 292, 412, 64}, 3, d.spacing, Act::Spacing, drawSpacingGlyph);
    moreBtn(Box{34, top + 392, 412, 60});
  } else {
    backBtn(Box{34, top + 28, 180, 56});
    seg(Box{34, top + 100, 412, 60}, 3, d.margin, Act::Margin, drawMarginGlyph);
    seg(Box{34, top + 176, 412, 60}, 3, d.align, Act::Align, drawAlignGlyph);
    bionicBtn(Box{34, top + 252, 412, 56}, true);
    ex::textCY(r, ex::F_14_SB, 34, top + 344, T("VIRADA AUTO", "AUTO TURN"), Align::Left);
    autoSeg(Box{160, top + 318, 286, 52});
    r.fillRect(34, top + 386, 412, 1, true);
    settingsBtn(Box{34, top + 402, 412, 56});
  }
  if (d.busy) ex::textCY(r, ex::F_14_SB, sx + sw - 40, top + 20, "\xE2\x80\xA6", Align::Right);
}

// "<  x/y  >" row (whole-page paging for Capitulos / Buscar); arrows are touch targets.
void Sheets::drawListPager(const GfxRenderer& r, int cy, int page, int pages) {
  char t[16];
  snprintf(t, sizeof(t), "%d/%d", page + 1, pages);
  ex::textCY(r, ex::F_14_SB, 240, cy, t, Align::Center);
  if (page > 0) {
    ex::iconCircle(r, 240 - 70, cy, ex::S(38), Ic::ChevronLeft, 20, false);
    add(Box{240 - 112, cy - 28, 80, 56}, Act::ListPage, -1);
  }
  if (page < pages - 1) {
    ex::iconCircle(r, 240 + 70, cy, ex::S(38), Ic::ChevronRight, 20, false);
    add(Box{240 + 32, cy - 28, 80, 56}, Act::ListPage, 1);
  }
}

bool Sheets::turnListPage(int dir, int chapCount, int resultCount) {
  int& pg = kind == Kind::Chapters ? chapPage : resultPage;
  const int count = kind == Kind::Chapters ? chapCount : resultCount;
  const int per = kind == Kind::Chapters ? kChapsPerPage : kResultsPerPage;
  const int pages = std::max(1, (count + per - 1) / per);
  const int np = std::clamp(pg + dir, 0, pages - 1);
  if (np == pg) return false;
  pg = np;
  return true;
}

// ---------------------------------------------------------------- Capitulos
void Sheets::drawChapters(const GfxRenderer& r, const Data& d) {
  const int top = 190;
  panel_ = Box{kSheetX, top, kSheetW, kSheetBottom - top};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  const std::string subF = ex::fit(r, ex::F_14_SB, d.bookTitle.c_str(), 360);
  header(r, T("Cap\xC3\xADtulos", "Chapters"), subF.c_str(), top);

  const int listTop = 265, rowH = 56, rowStep = 63;
  const int pages = std::max(1, (d.chapCount + kChapsPerPage - 1) / kChapsPerPage);
  chapPage = std::clamp(chapPage, 0, pages - 1);
  maxScroll_ = 0;
  const int first = chapPage * kChapsPerPage, last = std::min(d.chapCount, first + kChapsPerPage);
  for (int i = first; i < last; i++) {
    const int y = listTop + (i - first) * rowStep;
    const ChapRow cr = d.chapRow ? d.chapRow(i) : ChapRow{};
    const bool cur = i == d.chapCur;
    const bool read = i < d.chapCur;
    const Box b{37, y, 406, rowH};
    ex::tile(r, b, 16, cur);
    const bool ink = !cur;
    ex::disc(r, 64, y + rowH / 2, 34, !cur);
    if (!cur) ex::disc(r, 64, y + rowH / 2, 32, false);
    // Numeral
    char n[8];
    snprintf(n, sizeof(n), "%d", i + 1);
    ex::textCY(r, ex::F_14_SB, 64, y + rowH / 2, n, Align::Center, true);
    const std::string t = ex::fit(r, ex::F_14_SB, cr.title.c_str(), read ? 300 : 322);
    ex::textCY(r, ex::F_14_SB, 96, y + 18, t.c_str(), Align::Left, ink);
    if (read) ex::iconCenter(r, Ic::Check, 20, 425, y + 18, ink);
    char cap[40];
    if (cur) snprintf(cap, sizeof(cap), "%s \xC2\xB7 %d%%", T("Lendo", "Reading"), d.bookPct);
    else if (read) snprintf(cap, sizeof(cap), "%s \xC2\xB7 %d%%", T("In\xC3\xADcio", "Starts"), cr.pct);
    else snprintf(cap, sizeof(cap), "%d%%", cr.pct);
    const int cw = r.getTextWidth(ex::F_14_SB, cap);
    ex::textCY(r, ex::F_14_SB, 429, y + 40, cap, Align::Right, ink);
    // Progress hairline bar
    const int bx0 = 96, bx1 = 429 - cw - 10;
    int prog = read ? 100 : 0;
    if (cur) {  // real progress inside the chapter: book position between this chapter start and the next one
      const int nextPct = (i + 1 < d.chapCount && d.chapRow) ? d.chapRow(i + 1).pct : 100;
      prog = nextPct > cr.pct ? std::clamp((d.bookPct - cr.pct) * 100 / (nextPct - cr.pct), 1, 100) : 50;
    }
    r.fillRect(bx0, y + 40, bx1 - bx0, 1, ink);
    if (prog > 0) r.fillRoundedRect(bx0, y + 38, std::max(4, (bx1 - bx0) * prog / 100), 5, 2, ink ? Color::Black : Color::White);
    add(b, Act::Chapter, i);
  }
  drawListPager(r, 670, chapPage, pages);
  // Ir para
  r.fillRect(35, 699, 410, 1, true);
  ex::textCY(r, ex::F_14_SB, kPadX, 720, T("Ir para", "Go to"), Align::Left);
  const int shown = goPct >= 0 ? goPct : d.bookPct;
  const std::string sp = pct(shown);
  ex::textCY(r, ex::F_14_SB, kRight, 720, sp.c_str(), Align::Right);
  drawSlider(r, 37, 372, 750, shown * 10);
  add(Box{29, 730, 351, 40}, Act::GoSlider, 0, 13);
  ex::tile(r, Box{392, 724, 52, 52}, 26, true);
  ex::textCY(r, ex::F_14_SB, 418, 750, "Ir", Align::Center, false);
  add(Box{392, 724, 52, 52}, Act::GoApply);
}

// ---------------------------------------------------------------- Buscar
void Sheets::drawSearch(const GfxRenderer& r, const Data& d) {
  const int total = static_cast<int>(d.results.size());
  const int pages = std::max(1, (total + kResultsPerPage - 1) / kResultsPerPage);
  resultPage = std::clamp(resultPage, 0, pages - 1);
  const int first = resultPage * kResultsPerPage;
  const int nRows = std::max(0, std::min(kResultsPerPage, total - first));
  const int rowsH = nRows > 0 ? nRows * 52 + 4 : 0;
  const int pagerH = pages > 1 ? 56 : 0;
  const int h = 162 + rowsH + pagerH;
  const int top = kSheetBottom - h;
  panel_ = Box{kSheetX, top, kSheetW, h};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  header(r, T("Buscar no livro", "Search the book"), nullptr, top);
  // Input
  const Box in{35, top + 64, 306, 52};
  ex::roundBox(r, in, 26, true, 1, 3);
  if (d.query.empty()) {
    ex::textCY(r, ex::F_14_SB, in.x + 16, in.y + in.h / 2, T("Buscar no livro\xE2\x80\xA6", "Search the book\xE2\x80\xA6"),
               Align::Left);
  } else {
    const std::string q = ex::fit(r, ex::F_14_SB, d.query.c_str(), in.w - 32);
    ex::textCY(r, ex::F_14_SB, in.x + 16, in.y + in.h / 2, q.c_str(), Align::Left);
  }
  add(in, Act::SearchInput);
  const Box go{349, top + 64, 96, 52};
  r.fillRoundedRect(go.x, go.y, go.w, go.h, 26, Color::Black);
  ex::textCY(r, ex::F_14_SB, go.x + go.w / 2, go.y + go.h / 2 + 1, T("Buscar", "Search"), Align::Center, false);
  add(go, Act::SearchGo);
  // Result line
  char line[80];
  const int n = static_cast<int>(d.results.size());
  if (!d.searched) snprintf(line, sizeof(line), "%s", T("Digite uma palavra para buscar.", "Type a word to search."));
  else if (n == 0) snprintf(line, sizeof(line), "%s", T("Nenhuma ocorr\xC3\xAAncia neste cap\xC3\xADtulo.", "No matches in this chapter."));
  else snprintf(line, sizeof(line), pt() ? "%d ocorr\xC3\xAAncia(s) neste cap\xC3\xADtulo." : "%d match(es) in this chapter.", n);
  ex::textCY(r, ex::F_14_SB, kPadX, top + 138, line, Align::Left);
  for (int k = 0; k < nRows; k++) {
    const int i = first + k;
    const int y = top + 154 + k * 52;
    r.fillRect(35, y, 410, 1, true);
    char pg[16];
    snprintf(pg, sizeof(pg), "p. %d", d.results[i].page);
    ex::textCY(r, ex::F_14_SB, kPadX + 4, y + 26, pg, Align::Left);
    const std::string sn = ex::fit(r, ex::F_14_SB, d.results[i].snippet.c_str(), 340);
    ex::textCY(r, ex::F_14_SB, 90, y + 26, sn.c_str(), Align::Left);
    add(Box{35, y, 410, 52}, Act::SearchResult, i);
  }
  if (pages > 1) drawListPager(r, top + 154 + rowsH + 28, resultPage, pages);
}

// ---------------------------------------------------------------- page chrome
void drawFooter(const GfxRenderer& r, const char* chapterTitle, bool dark) {
  const int cy = r.getScreenHeight() - 21;  // 779 on the 800 px portrait panel
  const bool ink = !dark;
  const int fL = 32, fR = r.getScreenWidth() - 32;
  const std::string t = ex::fit(r, ex::F_14_SB, chapterTitle ? chapterTitle : "", 250);
  ex::textCY(r, ex::F_14_SB, fL, cy, t.c_str(), Align::Left, ink);
  struct tm tm{};
  char buf[12];
  if (halClock.isAvailable() && halClock.localTime(tm) &&
      halClock.formatTime(buf, sizeof(buf), SETTINGS.clockFormat == 1))
    ex::textCY(r, ex::F_14_SB, r.getScreenWidth() / 2, cy, buf, Align::Center, ink);
  char p[8];
  const int level = std::clamp<int>(powerManager.getBatteryPercentage(), 0, 100);
  snprintf(p, sizeof(p), "%d%%", level);
  ex::textCY(r, ex::F_14_SB, fR, cy, p, Align::Right, ink);
  const int tw = r.getTextWidth(ex::F_14_SB, p);
  const int bw = 22, bh = 11, bx = fR - tw - 5 - bw, by = cy - bh / 2;
  const int body = bw - 2;
  r.fillRoundedRect(bx, by, body, bh, 3, ink ? Color::Black : Color::White);
  r.fillRoundedRect(bx + 1, by + 1, body - 2, bh - 2, 2, ink ? Color::White : Color::Black);
  const int fillW = (body - 4) * level / 100;
  if (fillW > 0) r.fillRoundedRect(bx + 2, by + 2, std::max(fillW, 2), bh - 4, 1, ink ? Color::Black : Color::White);
  r.fillRect(bx + body, by + bh / 2 - 2, 2, 4, ink);
}

ex::Box indicatorBox(const GfxRenderer& r, const char* text) {
  const int w = r.getTextWidth(ex::F_14_SB, text) + 40, h = 34;
  return Box{(r.getScreenWidth() - w) / 2, r.getScreenHeight() - (r.getScreenWidth() > r.getScreenHeight() ? 96 : 150), w, h};
}

void drawIndicator(const GfxRenderer& r, const char* text) {
  const Box b = indicatorBox(r, text);
  ex::hardShadow(r, b, 17);
  r.fillRoundedRect(b.x, b.y, b.w, b.h, 17, Color::Black);
  ex::iconCenter(r, Ic::Sun, 20, b.x + 20, b.y + b.h / 2, false);
  ex::textCY(r, ex::F_14_SB, b.x + 34, b.y + b.h / 2, text, Align::Left, false);
}

void drawRibbon(const GfxRenderer& r, bool leftHand) {
  // Kindle-style bookmark: hangs from the very top edge of the screen (logical coordinates, independent of the page
  // margins), 26 x 48 px with a V notch at the bottom, 22 px in from the corner; inside the 80x80 corner tap zone.
  const int w = 26, h = 48, inset = 22;
  const int x = leftHand ? inset : r.getScreenWidth() - inset - w;
  const int y = 0;
  r.fillRect(x, y, w, h, true);
  for (int k = 0; k < 12; k++) r.fillRect(x + w / 2 - k, y + h - 12 + k, 2 * k, 1, false);  // V notch
}

}  // namespace rs
