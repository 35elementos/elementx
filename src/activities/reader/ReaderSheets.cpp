#include "ReaderSheets.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "CrossPointSettings.h"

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

// Rotation mini phone (20x28 portrait) turned by quarter steps, with a home-bar mark on its bottom edge.
void drawPhone(const GfxRenderer& r, int cx, int cy, int rot, bool ink) {
  const bool land = rot == 1 || rot == 3;
  const int w = land ? 28 : 20, h = land ? 20 : 28;
  const Box b{cx - w / 2, cy - h / 2, w, h};
  r.fillRoundedRect(b.x, b.y, b.w, b.h, 5, ink ? Color::Black : Color::White);
  r.fillRoundedRect(b.x + 2, b.y + 2, b.w - 4, b.h - 4, 3, ink ? Color::White : Color::Black);
  // The "bottom" of the device after rotation: 0 -> bottom, 1 -> left, 2 -> top, 3 -> right.
  switch (rot) {
    case 0: r.fillRect(cx - 4, b.y + b.h - 6, 8, 2, ink); break;
    case 1: r.fillRect(b.x + 4, cy - 4, 2, 8, ink); break;
    case 2: r.fillRect(cx - 4, b.y + 4, 8, 2, ink); break;
    default: r.fillRect(b.x + b.w - 6, cy - 4, 2, 8, ink); break;
  }
}

std::string pct(int v) {
  char b[16];
  snprintf(b, sizeof(b), "%d%%", v);
  return b;
}

// Wrapped paragraph, returns number of lines drawn.
int wrapText(const GfxRenderer& r, int font, int x, int y0, int step, int maxW, const char* text, bool draw) {
  std::string line, word;
  int lines = 0, cy = y0;
  const std::string src = text;
  size_t i = 0;
  auto flush = [&] {
    if (draw) ex::textCY(r, font, x, cy, line.c_str(), Align::Left);
    cy += step;
    lines++;
    line.clear();
  };
  while (i <= src.size()) {
    if (i == src.size() || src[i] == ' ') {
      if (!word.empty()) {
        const std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && r.getTextWidth(font, cand.c_str()) > maxW) {
          flush();
          line = word;
        } else {
          line = cand;
        }
        word.clear();
      }
    } else {
      word += src[i];
    }
    i++;
  }
  if (!line.empty()) flush();
  return lines;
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
void Sheets::drawText(const GfxRenderer& r, const Data& d) {
  const int top = 207;
  panel_ = Box{kSheetX, top, kSheetW, kSheetBottom - top};
  ex::card(r, panel_, 22, false, true);
  add(panel_, Act::Panel);
  constexpr int kContentH = 848;
  maxScroll_ = std::max(0, kContentH - panel_.h);
  scroll = std::clamp(scroll, 0, maxScroll_);

  const auto oldClip = r.getClipRect();
  r.setClipRect(panel_.x + 1, panel_.y + 2, panel_.w - 2, panel_.h - 4);
  const int oy = top - scroll;  // content origin
  const auto Y = [&](int rel) { return oy + rel; };
  const auto vis = [&](Box b) { return b.y + b.h > top + 2 && b.y < kSheetBottom - 2; };
  const auto addv = [&](Box b, Act a, int v = 0, int pad = 0) {
    if (vis(b)) add(b, a, v, pad);
  };

  // Head
  ex::textCY(r, ex::F_14_SB, kPadX, Y(24), T("Texto", "Text"), Align::Left);
  ex::textCY(r, ex::F_11_B, 408, Y(25), T("PR\xC3\x89VIA AO VIVO", "LIVE PREVIEW"), Align::Right);
  ex::iconCircle(r, 435, Y(28), 36, Ic::Close, 16, false);
  addv(Box{413, Y(6), 44, 44}, Act::Close);

  // Preview line
  const Box pv{33, Y(44), 414, 50};
  ex::roundBox(r, pv, 14, true, 1, 3);
  const std::string prev = ex::fit(r, ex::F_14_MD, "Capitu olhou para mim com olhos de ressaca\xE2\x80\xA6", pv.w - 28);
  ex::textCY(r, ex::F_14_MD, pv.x + 14, pv.y + pv.h / 2, prev.c_str(), Align::Left);

  // Font chips (horizontally scrollable)
  const int nFonts = static_cast<int>(d.fonts.size());
  const int perRow = 4;
  chipScroll = std::clamp(chipScroll, 0, std::max(0, nFonts - perRow));
  for (int k = 0; k < perRow + 1 && chipScroll + k < nFonts; k++) {
    const int i = chipScroll + k;
    const Box c{33 + k * 91, Y(106), 82, 60};
    const bool sel = i == d.fontIdx;
    ex::tile(r, c, 16, sel);
    ex::textCY(r, ex::F_20_SB, c.x + c.w / 2, c.y + 24, "Aa", Align::Center, !sel);
    const std::string nm = ex::fit(r, ex::F_11_B, d.fonts[i].c_str(), c.w - 8);
    ex::textCY(r, ex::F_11_B, c.x + c.w / 2, c.y + 46, nm.c_str(), Align::Center, !sel);
    addv(c, Act::Font, i);
  }

  // Tamanho
  ex::textCY(r, ex::F_11_B, kPadX, Y(198), T("TAMANHO", "SIZE"), Align::Left);
  ex::tile(r, Box{231, Y(179), 38, 38}, 19, false);
  ex::textCY(r, ex::F_13_SB, 250, Y(198), "A\xE2\x80\x93", Align::Center);
  addv(Box{229, Y(177), 42, 42}, Act::SizeMinus);
  {
    char b[32];
    snprintf(b, sizeof(b), "%d%% \xC2\xB7 %d,%d pt", d.sizePct, d.sizeDeci / 10, d.sizeDeci % 10);
    const Box p{277, Y(184), 125, 28};
    ex::roundBox(r, p, 14, true, 1, 3);
    ex::textCY(r, ex::F_13_SB, p.x + p.w / 2, p.y + p.h / 2, b, Align::Center);
  }
  ex::tile(r, Box{409, Y(179), 38, 38}, 19, false);
  ex::textCY(r, ex::F_13_SB, 428, Y(198), "A+", Align::Center);
  addv(Box{407, Y(177), 42, 42}, Act::SizePlus);

  // Ajuste fino
  ex::textCY(r, ex::F_11_B, kPadX, Y(245), T("AJUSTE FINO", "FINE TUNE"), Align::Left);
  {
    const int pm = std::clamp((d.sizePct - 70) * 1000 / 150, 0, 1000);
    drawSlider(r, 150, 417, Y(245), pm);
    addv(Box{142, Y(225), 283, 40}, Act::SizeSlider, 0, 13);
    ex::textCY(r, ex::F_11_B, 150, Y(269), T("70% \xC2\xB7 menor", "70% \xC2\xB7 smaller"), Align::Left);
    ex::textCY(r, ex::F_11_B, 417, Y(269), T("220% \xC2\xB7 maior", "220% \xC2\xB7 larger"), Align::Right);
  }
  wrapText(r, ex::F_12_MD, kPadX, Y(291), 17, 412,
           T("Pin\xC3\xA7" "a sobre o texto tamb\xC3\xA9m ajusta o tamanho. Segurar a lateral de p\xC3\xA1gina (> aumenta, "
             "< diminui) idem \xE2\x80\x94 vale em toda a faixa, de 70% a 220%.",
             "Pinching the text also adjusts the size. Holding the page side (> bigger, < smaller) "
             "does too \xE2\x80\x94 anywhere from 70% to 220%."),
           true);

  // Segmented rows
  const char* const spacing[] = {T("Compacto", "Compact"), "Normal", T("Amplo", "Wide")};
  const char* const margins[] = {T("Estreita", "Narrow"), "Normal", T("Larga", "Wide")};
  const char* const autos[] = {"Off", "15s", "30s", "45s", "60s"};
  struct SegRow {
    int rel;
    const char* label;
    const char* const* labels;
    int n;
    int sel;
    Act act;
  };
  const SegRow rows[] = {
      {359, T("ESPA\xC3\x87" "AMENTO", "SPACING"), spacing, 3, d.spacing, Act::Spacing},
      {457, T("MARGENS", "MARGINS"), margins, 3, d.margin, Act::Margin},
  };
  const auto segHits = [&](const SegRow& s, Box b) {
    const int sw = b.w / s.n;
    for (int i = 0; i < s.n; i++) addv(Box{b.x + i * sw, b.y, sw, b.h}, s.act, i);
  };
  for (const SegRow& s : rows) {
    ex::textCY(r, ex::F_11_B, kPadX, Y(s.rel), s.label, Align::Left);
    const Box b{181, Y(s.rel - 19), 266, 38};
    drawSeg(r, b, s.labels, s.n, s.sel);
    segHits(s, b);
  }
  // Alignment (glyph segments)
  {
    ex::textCY(r, ex::F_11_B, kPadX, Y(408), T("ALINHAMENTO", "ALIGNMENT"), Align::Left);
    const Box b{181, Y(389), 266, 38};
    ex::roundBox(r, b, 19, true, 1, 3);
    const int sw = b.w / 3;
    for (int i = 0; i < 3; i++) {
      const bool sel = d.align == (i == 0 ? 0 : (i == 1 ? 1 : 2));
      if (sel) r.fillRoundedRect(b.x + i * sw + 2, b.y + 2, sw - 4, b.h - 4, 17, Color::Black);
      drawAlignGlyph(r, b.x + i * sw + sw / 2, b.y + b.h / 2, i, !sel);
      addv(Box{b.x + i * sw, b.y, sw, b.h}, Act::Align, i);
    }
  }
  r.fillRect(33, Y(488), 414, 1, true);
  // Bionic
  ex::textCY(r, ex::F_11_B, kPadX, Y(508), T("LEITURA BI\xC3\x94NICA", "BIONIC READING"), Align::Left);
  ex::textCY(r, ex::F_12_MD, kPadX, Y(526),
             T("Primeiras letras em negrito guiam o olhar e aceleram a leitura",
               "Bold first letters guide the eye and speed up reading"),
             Align::Left);
  drawSwitch(r, 420, Y(508), d.bionic);
  addv(Box{380, Y(488), 76, 44}, Act::Bionic);
  // Auto turn
  ex::textCY(r, ex::F_11_B, kPadX, Y(560), T("VIRADA AUTO", "AUTO TURN"), Align::Left);
  {
    const SegRow s{560, nullptr, autos, 5, d.autoIdx, Act::Auto};
    const Box b{181, Y(541), 266, 38};
    drawSeg(r, b, autos, 5, d.autoIdx);
    segHits(s, b);
  }
  r.fillRect(33, Y(594), 414, 1, true);
  // Rotation
  ex::textCY(r, ex::F_11_B, kPadX, Y(613), T("ROTA\xC3\x87\xC3\x83O", "ROTATION"), Align::Left);
  {
    static const char* const cur[] = {"Retrato \xC2\xB7 0\xC2\xB0", "Paisagem \xC2\xB7 90\xC2\xB0",
                                      "Retrato invertido \xC2\xB7 180\xC2\xB0", "Paisagem invertida \xC2\xB7 270\xC2\xB0"};
    static const char* const curEn[] = {"Portrait \xC2\xB7 0\xC2\xB0", "Landscape \xC2\xB7 90\xC2\xB0",
                                        "Inverted \xC2\xB7 180\xC2\xB0", "Inv. landscape \xC2\xB7 270\xC2\xB0"};
    const char* label = d.rotAuto ? T("Autom\xC3\xA1tica", "Automatic") : (pt() ? cur[d.rot] : curEn[d.rot]);
    ex::textCY(r, ex::F_13_SB, kRight, Y(613), label, Align::Right);
    static const char* const l1[] = {"Retrato", "Paisagem", "Invertido", "Pais. inv."};
    static const char* const l1e[] = {"Portrait", "Landscape", "Inverted", "Inv. land."};
    static const char* const l2[] = {"0\xC2\xB0", "90\xC2\xB0", "180\xC2\xB0", "270\xC2\xB0"};
    for (int i = 0; i < 4; i++) {
      const Box t{33 + i * 107, Y(630), 94, 80};
      const bool sel = !d.rotAuto && d.rot == i;
      ex::tile(r, t, 14, sel);
      drawPhone(r, t.x + t.w / 2, t.y + 27, i, !sel);
      ex::textCY(r, ex::F_11_B, t.x + t.w / 2, t.y + 52, pt() ? l1[i] : l1e[i], Align::Center, !sel);
      ex::textCY(r, ex::F_11_B, t.x + t.w / 2, t.y + 66, l2[i], Align::Center, !sel);
      addv(t, Act::Rot, i);
    }
  }
  ex::textCY(r, ex::F_11_B, kPadX, Y(731), T("AUTOM\xC3\x81TICA", "AUTOMATIC"), Align::Left);
  drawSwitch(r, 420, Y(731), d.rotAuto);
  addv(Box{380, Y(711), 76, 44}, Act::RotAuto);
  // Presets
  ex::textCY(r, ex::F_11_B, kPadX, Y(775), T("ATALHOS", "PRESETS"), Align::Left);
  {
    const char* const names[] = {T("Conforto", "Comfort"), T("Compacto", "Compact"), T("Acess\xC3\xADvel", "Accessible")};
    const int xs[] = {144, 249, 351}, ws[] = {99, 96, 96};
    for (int i = 0; i < 3; i++) {
      const Box b{xs[i], Y(758), ws[i], 34};
      ex::roundBox(r, b, 17, true, 1, 3);
      ex::textCY(r, ex::F_13_SB, b.x + b.w / 2, b.y + b.h / 2 + 1, names[i], Align::Center);
      addv(b, Act::Preset, i);
    }
  }
  {
    const char* bl = T("Voltar \xC3\xA0 Biblioteca", "Back to Library");
    const int bw = r.getTextWidth(ex::F_12_MD, bl);
    ex::iconCenter(r, Ic::ChevronLeft, 16, 240 - bw / 2 - 12, Y(818));
    ex::textCY(r, ex::F_12_MD, 240 - bw / 2 + 4, Y(818), bl, Align::Left);
  }
  addv(Box{100, Y(802), 280, 32}, Act::BackLibrary);
  r.setClipRect(oldClip[0], oldClip[1], oldClip[2], oldClip[3]);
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
  const int viewH = 434;
  maxScroll_ = std::max(0, d.chapCount * rowStep - viewH);
  chapScroll = std::clamp(chapScroll, 0, maxScroll_);
  const auto oldClip = r.getClipRect();
  r.setClipRect(panel_.x + 1, listTop - 4, panel_.w - 2, viewH + 4);
  for (int i = 0; i < d.chapCount; i++) {
    const int y = listTop + i * rowStep - chapScroll;
    if (y + rowH < listTop - 4 || y > listTop + viewH) continue;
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
    const Box vb{b.x, std::max(b.y, listTop - 4), b.w, b.h};
    if (y + rowH > listTop && y < listTop + viewH) add(vb, Act::Chapter, i);
  }
  r.setClipRect(oldClip[0], oldClip[1], oldClip[2], oldClip[3]);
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
  const int maxRows = 4;
  const int nRows = std::min<int>(maxRows, static_cast<int>(d.results.size()) - resultScroll);
  const int rowsH = nRows > 0 ? nRows * 42 + 4 : 0;
  const int h = 146 + rowsH;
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
    const int i = resultScroll + k;
    const int y = top + 138 + k * 42;
    r.fillRect(35, y, 410, 1, true);
    char pg[16];
    snprintf(pg, sizeof(pg), "p. %d", d.results[i].page);
    ex::textCY(r, ex::F_11_B, kPadX + 4, y + 21, pg, Align::Left);
    const std::string sn = ex::fit(r, ex::F_12_MD, d.results[i].snippet.c_str(), 340);
    ex::textCY(r, ex::F_12_MD, 90, y + 21, sn.c_str(), Align::Left);
    add(Box{35, y, 410, 42}, Act::SearchResult, i);
  }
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

void drawRibbon(const GfxRenderer& r, bool leftHand) {
  const int w = 26, h = 40;
  const int x = leftHand ? 23 : r.getScreenWidth() - 23 - w;
  const int y = 36;
  r.fillRect(x, y, w, h, true);
  // V notch at the bottom
  for (int k = 0; k < 9; k++) r.fillRect(x + w / 2 - k, y + h - 9 + k, 2 * k, 1, false);
}

}  // namespace rs
