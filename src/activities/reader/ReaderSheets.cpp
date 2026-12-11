#include "ReaderSheets.h"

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
  const int w = r.getTextWidth(ex::F_13_SB, text) + 20;
  const Box b{tx - w / 2, cy - 38, w, 24};
  ex::hardShadow(r, b, 12);
  ex::roundBox(r, b, 12, true, 1, 3);
  ex::textCY(r, ex::F_13_SB, tx, cy - 26, text, Align::Center);
}

// Segmented control inside box b; selected segment solid black.
void drawSeg(const GfxRenderer& r, Box b, const char* const* labels, int n, int sel) {
  ex::roundBox(r, b, b.h / 2, true, 1, 3);
  const int sw = b.w / n;
  for (int i = 0; i < n; i++) {
    const Box s{b.x + i * sw, b.y, sw, b.h};
    if (i == sel) r.fillRoundedRect(s.x + 2, s.y + 2, s.w - 4, s.h - 4, (s.h - 4) / 2, Color::Black);
    ex::textCY(r, i == sel ? ex::F_13_SB : ex::F_12_MD, s.x + s.w / 2, s.y + s.h / 2 + 1, labels[i], Align::Center,
               i != sel);
  }
}

// Alignment glyph (17x13): four 2 px lines.
void drawAlignGlyph(const GfxRenderer& r, int cx, int cy, int mode, bool ink) {
  static const int widths[3][4] = {{17, 11, 17, 8}, {17, 17, 17, 17}, {17, 11, 15, 9}};
  for (int i = 0; i < 4; i++) {
    const int w = widths[mode][i];
    const int x = mode == 2 ? cx - w / 2 : cx - 8;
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
  if (sub) ex::textCY(r, ex::F_12_MD, kPadX, top + 50, sub, Align::Left);
  ex::iconCircle(r, 435, top + 29, 36, Ic::Close, 16, false);
  add(Box{413, top + 7, 44, 44}, Act::Close);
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

// ---------------------------------------------------------------- tap menu (6 tiles)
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
  const Tile tiles[6] = {
      {{27, 577, 102, 57}, Ic::Grid, T("Biblioteca", "Library"), Act::Library, false},
      {{135, 577, 102, 57}, Ic::Count, T("Fonte", "Font"), Act::OpenText, false},
      {{244, 577, 101, 57}, Ic::Sun, T("Luz", "Light"), Act::OpenLight, false},
      {{352, 577, 101, 57}, d.bookmarked ? Ic::BookmarkFill : Ic::Bookmark, T("Marcador", "Bookmark"), Act::Bookmark,
       d.bookmarked},
      {{27, 641, 210, 57}, Ic::List, T("Cap\xC3\xADtulos", "Chapters"), Act::OpenChapters, false},
      {{244, 641, 209, 57}, Ic::Search, T("Buscar", "Search"), Act::OpenSearch, false},
  };
  add(panel_, Act::Panel);
  for (int i = 0; i < 6; i++) {
    const Tile& t = tiles[i];
    ex::tile(r, t.b, 18, t.active, focus == i);
    const int cx = t.b.x + t.b.w / 2;
    if (t.ic == Ic::Count) {
      ex::textCY(r, ex::F_20_SB, cx, t.b.y + 19, "Aa", Align::Center, !t.active);
    } else {
      ex::iconCenter(r, t.ic, 22, cx, t.b.y + 20, !t.active);
    }
    ex::textCY(r, ex::F_11_B, cx, t.b.y + 41, t.label, Align::Center, !t.active);
    add(t.b, t.act);
  }
}

// ---------------------------------------------------------------- Luz
void Sheets::drawLight(const GfxRenderer& r, const Data& d) {
  const int top = 455;
  panel_ = Box{kSheetX, top, kSheetW, kSheetBottom - top};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  header(r, T("Luz frontal", "Frontlight"), T("Tamb\xC3\xA9m dá para arrastar nas bordas da página.",
                                                 "You can also drag along the page edges."), top);
  ex::textCY(r, ex::F_13_SB, kPadX, top + 93, T("Luz ligada", "Light on"), Align::Left);
  drawSwitch(r, 418, top + 93, d.lightOn);
  add(Box{380, top + 73, 76, 40}, Act::LightOn);
  ex::textCY(r, ex::F_13_SB, kPadX, top + 118, T("Modo escuro", "Dark mode"), Align::Left);
  ex::textCY(r, ex::F_12_MD, kPadX, top + 136, T("Página escura, texto claro", "Dark page, light text"), Align::Left);
  drawSwitch(r, 418, top + 127, d.dark);
  add(Box{380, top + 107, 76, 40}, Act::Dark);

  ex::textCY(r, ex::F_13_SB, kPadX, top + 165, T("Brilho", "Brightness"), Align::Left);
  const std::string bp = pct(d.brightness);
  ex::textCY(r, ex::F_13_SB, kRight, top + 165, bp.c_str(), Align::Right);
  drawBalloon(r, 37, 447, top + 220, d.brightness * 10, bp.c_str());
  drawSlider(r, 37, 447, top + 220, d.brightness * 10);
  add(Box{29, top + 200, 426, 40}, Act::Brightness, 0, 13);

  ex::textCY(r, ex::F_13_SB, kPadX, top + 263, T("Temperatura", "Temperature"), Align::Left);
  const char* tw = d.warmth < 34 ? T("Fria", "Cool") : (d.warmth > 66 ? T("Quente", "Warm") : T("Neutra", "Neutral"));
  ex::textCY(r, ex::F_13_SB, kRight, top + 263, tw, Align::Right);
  drawSlider(r, 37, 447, top + 290, d.warmth * 10);
  add(Box{29, top + 270, 426, 40}, Act::Warmth, 0, 13);
}

// ---------------------------------------------------------------- Fonte / Texto
// Compact floating sheet (docs/design/DECISIONS.md, item 2): everything fits without scrolling and the page stays
// visible above it so live changes can be seen. Rows, top to bottom: font chips, size steps, spacing | alignment,
// margins | bionic, presets, auto turn, "Mais opcoes".
namespace {
constexpr int kTextSheetH = 416;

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

void Sheets::drawText(const GfxRenderer& r, const Data& d) {
  const int top = kSheetBottom - kTextSheetH;
  panel_ = Box{kSheetX, top, kSheetW, kTextSheetH};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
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

  // Head: title, selected family, close
  ex::textCY(r, ex::F_14_SB, kPadX, top + 25, T("Texto", "Text"), Align::Left);
  {
    const char* name = d.fontIdx >= 0 && d.fontIdx < static_cast<int>(d.fonts.size()) ? d.fonts[d.fontIdx].c_str() : "";
    const std::string shown = d.busy ? std::string("\xE2\x80\xA6") : ex::fit(r, ex::F_12_MD, name, 220);
    ex::textCY(r, ex::F_12_MD, 408, top + 26, shown.c_str(), Align::Right);
  }
  ex::iconCircle(r, 435, top + 28, 36, Ic::Close, 16, false);
  {
    const Box cb{413, top + 6, 44, 44};
    add(cb, Act::Close);
    focusList_.push_back({cb, Act::Close, 0, 0});
    if (focus == fi++) ex::iconCircle(r, 435, top + 28, 36, Ic::Close, 16, false, true);
  }

  // Font chips: round buttons, "Aa" in each family; paged with chevrons only when they do not fit one row.
  {
    const int n = static_cast<int>(d.fonts.size());
    constexpr int kD = 48;
    const bool paged = n > kChipsOneRow;
    const int perPage = paged ? kChipsPerPage : n;
    chipScroll = std::clamp(chipScroll, 0, std::max(0, n - perPage));
    const int areaX = paged ? 66 : 34, areaW = paged ? 348 : 412;
    const int gap = perPage > 1 ? std::min(20, (areaW - perPage * kD) / (perPage - 1)) : 0;
    const int groupW = perPage * kD + (perPage - 1) * gap;
    const int x0 = areaX + (areaW - groupW) / 2;
    const int cy = top + 74;
    for (int k = 0; k < perPage && chipScroll + k < n; k++) {
      const int i = chipScroll + k;
      const Box c{x0 + k * (kD + gap), cy - kD / 2, kD, kD};
      const bool sel = i == d.fontIdx;
      const bool f = foc(Box{c.x - 4, c.y - 2, kD + 8, kD + 4}, Act::Font, i);
      ctl(r, c, kD / 2, sel, f);
      drawChipFace(r, c, d.fonts[i].c_str(), !sel);
    }
    if (paged) {
      for (int dir = -1; dir <= 1; dir += 2) {
        const bool can = dir < 0 ? chipScroll > 0 : chipScroll + perPage < n;
        const Box cb{dir < 0 ? 34 : 418, cy - 14, 28, 28};
        if (!can) continue;
        const bool f = foc(Box{cb.x - 4, cb.y - 8, cb.w + 8, cb.h + 16}, Act::ChipPage, dir);
        ctl(r, cb, 14, false, f);
        ex::iconCenter(r, dir < 0 ? Ic::ChevronLeft : Ic::ChevronRight, 16, cb.x + cb.w / 2, cb.y + cb.h / 2);
      }
    }
  }

  // Size: A- / value / A+
  {
    const int cy = top + 127;
    ex::textCY(r, ex::F_11_B, kPadX, cy, T("TAMANHO", "SIZE"), Align::Left);
    const Box m{232, cy - 19, 56, 38}, p{390, cy - 19, 56, 38};
    bool f = foc(m, Act::SizeMinus);
    ctl(r, m, 19, false, f);
    ex::textCY(r, ex::F_13_SB, m.x + m.w / 2, cy, "A\xE2\x80\x93", Align::Center);
    char b[16];
    snprintf(b, sizeof(b), "%d%%", d.sizePct);
    ex::textCY(r, ex::F_14_SB, 339, cy, b, Align::Center);
    f = foc(p, Act::SizePlus);
    ctl(r, p, 19, false, f);
    ex::textCY(r, ex::F_13_SB, p.x + p.w / 2, cy, "A+", Align::Center);
  }

  // Icon segmented controls: spacing | alignment, then margins | bionic.
  const auto seg = [&](Box b, int sel, Act act, void (*glyph)(const GfxRenderer&, int, int, int, bool)) {
    ex::roundBox(r, b, b.h / 2, true, 1, 3);
    const int sw = b.w / 3;
    for (int i = 0; i < 3; i++) {
      const Box s{b.x + i * sw, b.y, sw, b.h};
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
  ex::textCY(r, ex::F_11_B, kPadX, top + 164, T("ESPA\xC3\x87" "AMENTO", "SPACING"), Align::Left);
  seg(Box{34, top + 174, 200, 36}, d.spacing, Act::Spacing, drawSpacingGlyph);
  ex::textCY(r, ex::F_11_B, 246, top + 164, T("ALINHAMENTO", "ALIGNMENT"), Align::Left);
  seg(Box{246, top + 174, 200, 36}, d.align, Act::Align, drawAlignGlyph);
  ex::textCY(r, ex::F_11_B, kPadX, top + 224, T("MARGENS", "MARGINS"), Align::Left);
  seg(Box{34, top + 234, 200, 36}, d.margin, Act::Margin, drawMarginGlyph);
  ex::textCY(r, ex::F_11_B, 246, top + 224, T("LEITURA BI\xC3\x94NICA", "BIONIC READING"), Align::Left);
  {
    const Box b{246, top + 234, 200, 36};
    const bool f = foc(b, Act::Bionic);
    ctl(r, b, 18, false, f);
    ex::textCY(r, ex::F_13_SB, b.x + 16, b.y + b.h / 2, d.bionic ? T("Ligada", "On") : T("Desligada", "Off"),
               Align::Left);
    const int sx = b.x + b.w - 14 - 22, sy = b.y + b.h / 2;
    if (d.bionic) {
      r.fillRoundedRect(sx - 22, sy - 11, 44, 22, 11, Color::Black);
      ex::disc(r, sx + 11, sy, 16, false);
    } else {
      ex::roundBox(r, Box{sx - 22, sy - 11, 44, 22}, 11, true, 1, 3);
      ex::disc(r, sx - 11, sy, 16, true);
    }
  }

  // Presets
  {
    const char* const names[] = {T("Conforto", "Comfort"), T("Compacto", "Compact"), T("Acess\xC3\xADvel", "Accessible")};
    for (int i = 0; i < 3; i++) {
      const Box b{34 + i * 140, top + 282, 132, 32};
      const bool f = foc(b, Act::Preset, i);
      ctl(r, b, 16, false, f);
      ex::textCY(r, ex::F_13_SB, b.x + b.w / 2, b.y + b.h / 2, names[i], Align::Center);
    }
  }

  // Auto turn
  {
    static const char* const autos[] = {"Off", "15s", "30s", "45s", "60s"};
    ex::textCY(r, ex::F_11_B, kPadX, top + 341, T("VIRADA AUTO", "AUTO TURN"), Align::Left);
    const Box b{160, top + 323, 286, 36};
    drawSeg(r, b, autos, 5, d.autoIdx);
    const int sw = b.w / 5;
    for (int i = 0; i < 5; i++) {
      const Box s{b.x + i * sw, b.y, sw, b.h};
      if (foc(s, Act::Auto, i)) {
        ex::roundBox(r, Box{s.x + 1, s.y + 1, s.w - 2, s.h - 2}, (s.h - 2) / 2, false, 2, 3);
      }
    }
  }

  // Bottom row: rotate button (each tap = 90 deg clockwise, label = current orientation) | "Mais opcoes" -> Ajustes > Leitura
  r.fillRect(34, top + 368, 412, 1, true);
  {
    static const char* const kRot[] = {"Retrato 0\xC2\xB0", "Paisagem 90\xC2\xB0", "Invertido 180\xC2\xB0", "Paisagem 270\xC2\xB0"};
    const Box rb{34, top + 374, 200, 34};
    const bool rf = foc(rb, Act::RotStep);
    ctl(r, rb, 17, false, rf);
    ex::iconCenter(r, Ic::Rotate, 18, rb.x + 22, rb.y + rb.h / 2);
    ex::textCY(r, ex::F_13_SB, rb.x + 40, rb.y + rb.h / 2, kRot[d.rot & 3], Align::Left);
    const Box b{246, top + 374, 200, 34};
    const bool f = foc(b, Act::More);
    if (f) ex::roundBox(r, b, 14, false, 2, 3);
    ex::textCY(r, ex::F_13_SB, b.x + 12, b.y + b.h / 2, T("Mais op\xC3\xA7\xC3\xB5" "es", "More options"), Align::Left);
    ex::iconCenter(r, Ic::ChevronRight, 16, b.x + b.w - 14, b.y + b.h / 2);
  }
}

// "<  x/y  >" row (whole-page paging for Capitulos / Buscar); arrows are touch targets.
void Sheets::drawListPager(const GfxRenderer& r, int cy, int page, int pages) {
  char t[16];
  snprintf(t, sizeof(t), "%d/%d", page + 1, pages);
  ex::textCY(r, ex::F_14_SB, 240, cy, t, Align::Center);
  if (page > 0) {
    ex::iconCircle(r, 240 - 70, cy, ex::S(38), Ic::ChevronLeft, 20, false);
    add(Box{240 - 100, cy - 22, 60, 44}, Act::ListPage, -1);
  }
  if (page < pages - 1) {
    ex::iconCircle(r, 240 + 70, cy, ex::S(38), Ic::ChevronRight, 20, false);
    add(Box{240 + 40, cy - 22, 60, 44}, Act::ListPage, 1);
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
  char sub[160];
  snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s", d.bookTitle.c_str(),
           T("toque em um cap\xC3\xADtulo para ir at\xC3\xA9 ele", "tap a chapter to go to it"));
  const std::string subF = ex::fit(r, ex::F_12_MD, sub, 360);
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
    ex::textCY(r, ex::F_12_MD, 64, y + rowH / 2, n, Align::Center, true);
    const std::string t = ex::fit(r, ex::F_13_SB, cr.title.c_str(), read ? 300 : 322);
    ex::textCY(r, ex::F_13_SB, 96, y + 18, t.c_str(), Align::Left, ink);
    if (read) ex::iconCenter(r, Ic::Check, 18, 425, y + 18, ink);
    char cap[40];
    if (cur) snprintf(cap, sizeof(cap), "%s \xC2\xB7 %d%%", T("Lendo", "Reading"), d.bookPct);
    else if (read) snprintf(cap, sizeof(cap), "%s \xC2\xB7 %d%%", T("Lido", "Read"), cr.pct);
    else snprintf(cap, sizeof(cap), "%d%%", cr.pct);
    const int cw = r.getTextWidth(ex::F_11_B, cap);
    ex::textCY(r, ex::F_11_B, 429, y + 40, cap, Align::Right, ink);
    // Progress hairline bar
    const int bx0 = 96, bx1 = 429 - cw - 10;
    const int prog = cur ? 42 : (read ? 100 : 0);
    r.fillRect(bx0, y + 40, bx1 - bx0, 1, ink);
    if (prog > 0) r.fillRoundedRect(bx0, y + 38, std::max(4, (bx1 - bx0) * prog / 100), 5, 2, ink ? Color::Black : Color::White);
    add(b, Act::Chapter, i);
  }
  drawListPager(r, 670, chapPage, pages);
  // Ir para
  r.fillRect(35, 699, 410, 1, true);
  ex::textCY(r, ex::F_13_SB, kPadX, 720, T("Ir para", "Go to"), Align::Left);
  const int shown = goPct >= 0 ? goPct : d.bookPct;
  const std::string sp = pct(shown);
  ex::textCY(r, ex::F_13_SB, kRight, 720, sp.c_str(), Align::Right);
  drawSlider(r, 37, 388, 750, shown * 10);
  add(Box{29, 730, 366, 40}, Act::GoSlider, 0, 13);
  ex::tile(r, Box{400, 728, 44, 44}, 22, true);
  ex::textCY(r, ex::F_13_SB, 422, 750, "Ir", Align::Center, false);
  add(Box{398, 726, 48, 48}, Act::GoApply);
}

// ---------------------------------------------------------------- Buscar
void Sheets::drawSearch(const GfxRenderer& r, const Data& d) {
  const int total = static_cast<int>(d.results.size());
  const int pages = std::max(1, (total + kResultsPerPage - 1) / kResultsPerPage);
  resultPage = std::clamp(resultPage, 0, pages - 1);
  const int first = resultPage * kResultsPerPage;
  const int nRows = std::max(0, std::min(kResultsPerPage, total - first));
  const int rowsH = nRows > 0 ? nRows * 42 + 4 : 0;
  const int pagerH = pages > 1 ? 40 : 0;
  const int h = 146 + rowsH + pagerH;
  const int top = kSheetBottom - h;
  panel_ = Box{kSheetX, top, kSheetW, h};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  header(r, T("Buscar no livro", "Search the book"), T("As ocorr\xC3\xAAncias ficam destacadas na p\xC3\xA1gina.",
                                                      "Matches are listed below."), top);
  // Input
  const Box in{35, top + 66, 314, 37};
  ex::roundBox(r, in, 18, true, 1, 3);
  if (d.query.empty()) {
    ex::textCY(r, ex::F_13_MD, in.x + 16, in.y + in.h / 2, T("Ex.: Capitu, ironia, lacuna\xE2\x80\xA6", "e.g. Capitu, irony\xE2\x80\xA6"),
               Align::Left);
  } else {
    const std::string q = ex::fit(r, ex::F_13_MD, d.query.c_str(), in.w - 32);
    ex::textCY(r, ex::F_13_MD, in.x + 16, in.y + in.h / 2, q.c_str(), Align::Left);
  }
  add(in, Act::SearchInput);
  const Box go{359, top + 65, 86, 38};
  r.fillRoundedRect(go.x, go.y, go.w, go.h, 19, Color::Black);
  ex::textCY(r, ex::F_13_SB, go.x + go.w / 2, go.y + go.h / 2 + 1, T("Buscar", "Search"), Align::Center, false);
  add(go, Act::SearchGo);
  // Result line
  char line[80];
  const int n = static_cast<int>(d.results.size());
  if (!d.searched) snprintf(line, sizeof(line), "%s", T("Digite uma palavra para buscar.", "Type a word to search."));
  else if (n == 0) snprintf(line, sizeof(line), "%s", T("Nenhuma ocorr\xC3\xAAncia neste cap\xC3\xADtulo.", "No matches in this chapter."));
  else snprintf(line, sizeof(line), pt() ? "%d ocorr\xC3\xAAncia(s) neste cap\xC3\xADtulo." : "%d match(es) in this chapter.", n);
  ex::textCY(r, ex::F_12_MD, kPadX, top + 122, line, Align::Left);
  for (int k = 0; k < nRows; k++) {
    const int i = first + k;
    const int y = top + 138 + k * 42;
    r.fillRect(35, y, 410, 1, true);
    char pg[16];
    snprintf(pg, sizeof(pg), "p. %d", d.results[i].page);
    ex::textCY(r, ex::F_11_B, kPadX + 4, y + 21, pg, Align::Left);
    const std::string sn = ex::fit(r, ex::F_12_MD, d.results[i].snippet.c_str(), 340);
    ex::textCY(r, ex::F_12_MD, 90, y + 21, sn.c_str(), Align::Left);
    add(Box{35, y, 410, 42}, Act::SearchResult, i);
  }
  if (pages > 1) drawListPager(r, top + 138 + rowsH + 14, resultPage, pages);
}

// ---------------------------------------------------------------- page chrome
void drawFooter(const GfxRenderer& r, const char* chapterTitle, bool dark) {
  const int cy = 779;
  const bool ink = !dark;
  const int fL = 32, fR = r.getScreenWidth() - 32;
  const std::string t = ex::fit(r, ex::F_12_MD, chapterTitle ? chapterTitle : "", 250);
  ex::textCY(r, ex::F_12_MD, fL, cy, t.c_str(), Align::Left, ink);
  struct tm tm{};
  char buf[12];
  if (halClock.isAvailable() && halClock.localTime(tm) &&
      halClock.formatTime(buf, sizeof(buf), SETTINGS.clockFormat == 1))
    ex::textCY(r, ex::F_12_MD, r.getScreenWidth() / 2, cy, buf, Align::Center, ink);
  char p[8];
  const int level = std::clamp<int>(powerManager.getBatteryPercentage(), 0, 100);
  snprintf(p, sizeof(p), "%d%%", level);
  ex::textCY(r, ex::F_12_MD, fR, cy, p, Align::Right, ink);
  const int tw = r.getTextWidth(ex::F_12_MD, p);
  const int bw = 22, bh = 11, bx = fR - tw - 5 - bw, by = cy - bh / 2;
  const int body = bw - 2;
  r.fillRoundedRect(bx, by, body, bh, 3, ink ? Color::Black : Color::White);
  r.fillRoundedRect(bx + 1, by + 1, body - 2, bh - 2, 2, ink ? Color::White : Color::Black);
  const int fillW = (body - 4) * level / 100;
  if (fillW > 0) r.fillRoundedRect(bx + 2, by + 2, std::max(fillW, 2), bh - 4, 1, ink ? Color::Black : Color::White);
  r.fillRect(bx + body, by + bh / 2 - 2, 2, 4, ink);
}

ex::Box indicatorBox(const GfxRenderer& r, const char* text) {
  const int w = r.getTextWidth(ex::F_12_MD, text) + 40, h = 34;
  return Box{(r.getScreenWidth() - w) / 2, r.getScreenHeight() - 150, w, h};
}

void drawIndicator(const GfxRenderer& r, const char* text) {
  const Box b = indicatorBox(r, text);
  ex::hardShadow(r, b, 17);
  r.fillRoundedRect(b.x, b.y, b.w, b.h, 17, Color::Black);
  ex::iconCenter(r, Ic::Sun, 14, b.x + 20, b.y + b.h / 2, false);
  ex::textCY(r, ex::F_12_MD, b.x + 34, b.y + b.h / 2, text, Align::Left, false);
}

void drawRibbon(const GfxRenderer& r, bool leftHand) {
  const int w = 26, h = 40;
  const int x = leftHand ? 23 : r.getScreenWidth() - 23 - w;
  const int y = 36;
  r.fillRect(x, y, w, h, true);
  // V notch at the bottom
  for (int k = 0; k < 9; k++) r.fillRect(x + w / 2 - k, y + h - 9 + k, 2 * k, 1, false);
}

}  // namespace rs
