#include "CoverGridHomeUi.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "UiAppHelpers.h"
#include "util/BookProgress.h"

using namespace ex;

CoverGridHomeUi::CoverGridHomeUi(GfxRenderer& renderer) : UiAppHost(renderer), renderer(renderer) {}

void CoverGridHomeUi::begin(const std::vector<RecentBook>& recent, bool /*opds*/, bool continuing) {
  books = &recent;
  hasBook = continuing && !recent.empty();
  resetUi();
  app.setScreen(&CoverGridHomeUi::screenFn, this);
  progress = hasBook ? loadBookProgress(books->front().path) : -1;
  if (progress >= 0) snprintf(progressText, sizeof(progressText), "%d%%", progress);
}

void CoverGridHomeUi::screenFn(UiScreen& screen, void* user) { static_cast<CoverGridHomeUi*>(user)->draw(screen); }

Box CoverGridHomeUi::clockZone() { return Box{X(40), Y(78), 480 - 2 * X(40), Y(215) - Y(78)}; }
Box CoverGridHomeUi::cardBox() { return Box{X(20), Y(582), X(414), Y(74)}; }

int CoverGridHomeUi::selectedAction(const MappedInputManager& input) {
  const auto touch = routeTouch(input, /*withLongPress=*/true);
  if (!touch.routed || !touch.snap.touchReleased) return HIT_NONE;
  const int tx = touch.snap.touchX, ty = touch.snap.touchY;
  const Box d = dockBox();
  if (ty >= d.y - 4 && ty < d.y + d.h + 4) {
    for (int i = 0; i < DOCK_COUNT; i++) {
      const Box b = dockButton(i);
      if (tx >= b.x - X(3) && tx < b.x + X(55) - X(3)) return i;
    }
    return HIT_NONE;
  }
  if (cardBox().contains(tx, ty)) return HIT_CARD;
  if (touch.snap.longPress && clockZone().contains(tx, ty)) return HIT_CLOCK_LONG;
  return HIT_NONE;
}

void CoverGridHomeUi::draw(UiScreen&) {
  statusBar(renderer);
  drawDesktopHeader(renderer, 86);
  drawCard();
  dock(renderer, DOCK_HOME, focusVisible && focusIndex >= 1 ? focusIndex - 1 : -1);
}

void CoverGridHomeUi::drawCard() {
  const Box c = cardBox();
  card(renderer, c, 22, focusVisible && focusIndex == FOCUS_CARD);
  const int cy = c.y + c.h / 2;
  const int tile = S(42);
  const int tcx = c.x + X(15) + tile / 2;
  const Box tb{tcx - tile / 2, cy - tile / 2, tile, tile};
  roundBox(renderer, tb, S(13), true, 1, 2);
  iconCenter(renderer, Ic::BookOpen, 24, tcx, cy);
  const int tx = c.x + X(15) + tile + X(13);
  const int chev = 18;
  const int right = c.x + c.w - X(15);
  const int maxW = right - chev - X(10) - tx;
  const bool pt = [] {
    const auto l = I18n::getInstance().getLanguage();
    return l == Language::PT || l == Language::P2;
  }();
  if (hasBook) {
    const auto& b = books->front();
    textCY(renderer, F_14_SB, tx, c.y + 22, fit(renderer, F_14_SB, b.title.c_str(), maxW).c_str());
    const char* lead = pt ? "Continuar lendo" : "Continue reading";
    char pre[40];
    snprintf(pre, sizeof(pre), progress >= 0 ? "%s \xC2\xB7" : "%s", lead);
    const int subY = c.y + 38;
    textCY(renderer, F_12_MD, tx, subY, pre);
    if (progress >= 0) textCY(renderer, F_13_SB, tx + renderer.getTextWidth(F_12_MD, pre) + 5, subY, progressText);
    progress >= 0 ? ex::progress(renderer, Box{tx, c.y + 55, right - chev - X(14) - tx, S(7)}, progress) : void();
  } else {
    textCY(renderer, F_14_SB, tx, c.y + 26, fit(renderer, F_14_SB, tr(STR_NO_OPEN_BOOK), maxW).c_str());
    textCY(renderer, F_12_MD, tx, c.y + 46, fit(renderer, F_12_MD, tr(STR_START_READING), maxW).c_str());
  }
  iconCenter(renderer, Ic::ChevronRight, chev, right - chev / 2, cy);
}

namespace {
const char* const NUM_PT[] = {"zero",   "um",       "dois",      "três",     "quatro",   "cinco",   "seis",
                              "sete",   "oito",     "nove",      "dez",      "onze",     "doze",    "treze",
                              "catorze", "quinze",  "dezesseis", "dezessete", "dezoito", "dezenove"};
const char* const TENS_PT[] = {"vinte", "trinta", "quarenta", "cinquenta"};
const char* const NUM_EN[] = {"zero",    "one",     "two",       "three",    "four",    "five",    "six",
                              "seven",   "eight",   "nine",      "ten",      "eleven",  "twelve",  "thirteen",
                              "fourteen", "fifteen", "sixteen",  "seventeen", "eighteen", "nineteen"};
const char* const TENS_EN[] = {"twenty", "thirty", "forty", "fifty"};

void numberWords(char* out, size_t n, int v, bool pt) {
  if (v < 20) {
    snprintf(out, n, "%s", pt ? NUM_PT[v] : NUM_EN[v]);
  } else {
    const int u = v % 10;
    if (u == 0) {
      snprintf(out, n, "%s", pt ? TENS_PT[v / 10 - 2] : TENS_EN[v / 10 - 2]);
    } else {
      snprintf(out, n, pt ? "%s e %s" : "%s-%s", pt ? TENS_PT[v / 10 - 2] : TENS_EN[v / 10 - 2],
               pt ? NUM_PT[u] : NUM_EN[u]);
    }
  }
}

// Tabular digit run: each digit centred in a fixed cell (widest digit), letter-spacing ls between cells.
int cellWidth(const GfxRenderer& r, int font) { return r.getTextWidth(font, "0"); }

int digitsWidth(const GfxRenderer& r, int font, const char* s, int ls) {
  const int cell = cellWidth(r, font);
  int w = 0;
  for (const char* p = s; *p; ++p) {
    char ch[2] = {*p, 0};
    w += (*p == ':' ? r.getTextWidth(font, ch) : cell) + ls;
  }
  return w - ls;
}

void drawDigits(const GfxRenderer& r, int font, const char* s, int centerX, int baseline, int ls) {
  const int cell = cellWidth(r, font);
  int x = centerX - digitsWidth(r, font, s, ls) / 2;
  for (const char* p = s; *p; ++p) {
    char ch[2] = {*p, 0};
    const int gw = r.getTextWidth(font, ch);
    const int adv = (*p == ':') ? gw : cell;
    // Digit faces use Montserrat's tabular (tnum) glyphs, as the prototype: equal advances, '1' has its foot.
    textBL(r, font, x + (adv - gw) / 2, baseline, ch, Align::Left);
    x += adv + ls;
  }
}

// Ordered-dither (Bayer 4x4) thinning of whatever black ink lies in the box: a pixel stays black only when its
// threshold is below ink(y) (0..1). White pixels are untouched, so it only lightens text drawn into the box.
template <typename F>
void thinInk(const GfxRenderer& r, int x0, int y0, int w, int h, F ink) {
  static const uint8_t B[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  for (int y = y0; y < y0 + h; ++y) {
    const float k = ink(y);
    for (int x = x0; x < x0 + w; ++x)
      if ((B[y & 3][x & 3] + 0.5f) / 16.0f > k) r.drawPixel(x, y, false);
  }
}

// Small caps-style label with letter tracking.
void trackedBL(const GfxRenderer& r, int font, int x, int baseline, const char* src, int tracking, Align a) {
  // Tracking is not applied around spaces by the renderer: widen word gaps explicitly.
  std::string wide;
  for (const char* q = src; *q; ++q) {
    wide += *q;
    if (*q == ' ') wide += ' ';
  }
  const char* s = wide.c_str();
  const int w = r.getTextAdvanceX(font, s, EpdFontFamily::REGULAR, static_cast<int8_t>(tracking));
  if (a == Align::Center) x -= w / 2;
  if (a == Align::Right) x -= w;
  r.drawText(font, x, baseline - r.getFontAscenderSize(font), s, true, EpdFontFamily::REGULAR,
             BidiUtils::BidiBaseDir::AUTO, static_cast<int8_t>(tracking));
}

void upper(char* s) {
  for (; *s; ++s) {
    if (*s >= 'a' && *s <= 'z') *s -= 32;
  }
}
}  // namespace

// Heights are measured from the top of the date line (y) to the bottom of the greeting.
int CoverGridHomeUi::desktopHeaderHeight(GfxRenderer&) {
  if (!halClock.isAvailable()) return 0;
  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_RETRO: return 172;
    case CrossPointSettings::CLOCK_STYLE_CARDS: return 173;
    case CrossPointSettings::CLOCK_STYLE_WORDS: return 188;
    case CrossPointSettings::CLOCK_STYLE_MINIMAL: return 344;
    case CrossPointSettings::CLOCK_STYLE_ARC: return 253;
    case CrossPointSettings::CLOCK_STYLE_TYPO: return 229;
    default: return 135;
  }
}

void CoverGridHomeUi::drawDesktopHeader(GfxRenderer& r, int y) {
  struct tm t{};
  if (!halClock.isAvailable() || !halClock.localTime(t)) return;
  const auto lang = I18n::getInstance().getLanguage();
  const bool pt = lang == Language::PT || lang == Language::P2;
  static const char* const DAYS_EN[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  static const char* const DAYS_PT[] = {"Domingo", "Segunda-feira", "Terça-feira", "Quarta-feira",
                                        "Quinta-feira", "Sexta-feira", "Sábado"};
  static const char* const MONTHS_EN[] = {"January", "February", "March",     "April",   "May",      "June",
                                          "July",    "August",   "September", "October", "November", "December"};
  static const char* const MONTHS_PT[] = {"janeiro", "fevereiro", "março",   "abril",   "maio",     "junho",
                                          "julho",   "agosto",    "setembro", "outubro", "novembro", "dezembro"};
  static const char* const DOW3_PT[] = {"DOM", "SEG", "TER", "QUA", "QUI", "SEX", "SÁB"};
  static const char* const DOW3_EN[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* const MON3_PT[] = {"JAN", "FEV", "MAR", "ABR", "MAI", "JUN", "JUL", "AGO", "SET", "OUT", "NOV", "DEZ"};
  static const char* const MON3_EN[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  char date[56];
  if (pt) {
    snprintf(date, sizeof(date), "%s, %d de %s", DAYS_PT[t.tm_wday % 7], t.tm_mday, MONTHS_PT[t.tm_mon % 12]);
  } else {
    snprintf(date, sizeof(date), "%s, %s %d", DAYS_EN[t.tm_wday % 7], MONTHS_EN[t.tm_mon % 12], t.tm_mday);
  }
  const int h24 = t.tm_hour;
  const bool h12 = SETTINGS.clockFormat == 1;
  const int hShown = h12 ? (h24 % 12 == 0 ? 12 : h24 % 12) : h24;
  char hh[4], mm[4], hhmm[8];
  snprintf(hh, sizeof(hh), "%02d", hShown);
  snprintf(mm, sizeof(mm), "%02d", t.tm_min);
  snprintf(hhmm, sizeof(hhmm), "%s:%s", hh, mm);

  // Greeting: h<6 madrugada, <12 manhã, <18 tarde, else noite (+ name when set).
  const char* greet;
  if (pt) greet = h24 < 6 ? "Boa madrugada" : (h24 < 12 ? "Bom dia" : (h24 < 18 ? "Boa tarde" : "Boa noite"));
  else greet = h24 < 5 ? "Good night" : (h24 < 12 ? "Good morning" : (h24 < 18 ? "Good afternoon" : "Good evening"));
  char greeting[72];
  if (SETTINGS.userName[0]) snprintf(greeting, sizeof(greeting), "%s, %s", greet, SETTINGS.userName);
  else snprintf(greeting, sizeof(greeting), "%s", greet);

  const int W = r.getScreenWidth();
  const int cx = W / 2;
  const int dy = y - 86;  // shift relative to the Desktop placement (lock screen starts higher)
  auto dateLine = [&](int cyCss) { textCY(r, F_14_MD, cx, Y(cyCss) + dy, date, Align::Center); };
  auto greetLine = [&](int cyCss) { textCY(r, F_13_MD, cx, Y(cyCss) + dy, greeting, Align::Center); };

  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_RETRO: {
      dateLine(93);
      const Box b{105, 120 + dy, 270, 107};
      card(r, b, S(24));
      char meta[24];
      snprintf(meta, sizeof(meta), "%s \xC2\xB7 %d %s", pt ? DOW3_PT[t.tm_wday % 7] : DOW3_EN[t.tm_wday % 7],
               t.tm_mday, pt ? MON3_PT[t.tm_mon % 12] : MON3_EN[t.tm_mon % 12]);
      trackedBL(r, F_11_B, b.x + 24, b.y + 22, meta, 2, Align::Left);
      trackedBL(r, F_11_B, b.x + b.w - 24, b.y + 22, h12 ? "12H" : "24H", 2, Align::Right);
      const int cell = r.getTextWidth(F_RETRO_67_MONO, "0") + 6;  // prototype digits sit in wider cells
      const int tw = 5 * cell - 6;
      int x = b.x + (b.w - tw) / 2;
      {  // faint "88:88" ghost (8% in the prototype -> ~12% dither), drawn under the digits
        int gx = x;
        for (const char* p = "88:88"; *p; ++p) {
          char ch[2] = {*p, 0};
          textBL(r, F_RETRO_67_MONO, gx + (cell - 6 - r.getTextWidth(F_RETRO_67_MONO, ch)) / 2, b.y + 84, ch);
          gx += cell;
        }
        thinInk(r, x - 2, b.y + 84 - 60, tw + 4, 66, [](int) { return 0.07f; });
      }
      for (const char* p = hhmm; *p; ++p) {
        char ch[2] = {*p, 0};
        textBL(r, F_RETRO_67_MONO, x + (cell - 6 - r.getTextWidth(F_RETRO_67_MONO, ch)) / 2, b.y + 84, ch);
        x += cell;
      }
      greetLine(237);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_CARDS: {
      dateLine(93);
      const int cw = 93, ch = 114, gap = 28;
      const int x0 = cx - (2 * cw + gap) / 2;
      const int top = 121 + dy;
      for (int i = 0; i < 2; i++) {
        const Box b{x0 + i * (cw + gap), top, cw, ch};
        card(r, b, S(22));
        r.fillRect(b.x + 4, b.y + b.h / 2, b.w - 8, 1, true);  // fold line
        r.fillRect(b.x + 4, b.y + b.h / 2 + 1, b.w - 8, 1, false);
        textBL(r, F_CARD_60_SB, b.x + b.w / 2, b.y + b.h / 2 + S(21), i == 0 ? hh : mm, Align::Center);
      }
      textBL(r, F_CARDC_40_SB, cx, top + ch / 2 + S(14), ":", Align::Center);
      greetLine(238);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_WORDS: {
      dateLine(93);
      char num[28], light[40], strong[28];
      const int hour12 = h24 % 12;
      const char* hw;
      if (pt) {
        hw = h24 == 0 ? "meia-noite" : (h24 == 12 ? "meio-dia" : (hour12 == 1 ? "uma" : (hour12 == 2 ? "duas" : NUM_PT[hour12])));
      } else {
        hw = NUM_EN[hour12 == 0 ? 12 : hour12];
      }
      if (t.tm_min == 0) {
        if (pt && (h24 == 0 || h24 == 12)) {
          light[0] = '\0';
          snprintf(strong, sizeof(strong), "%s", hw);
        } else {
          snprintf(light, sizeof(light), "%s", hw);
          snprintf(strong, sizeof(strong), "%s", pt ? (hour12 == 1 ? "hora" : "horas") : "o'clock");
        }
      } else {
        snprintf(light, sizeof(light), pt ? "%s e" : "%s", hw);
        if (!pt && t.tm_min < 10) {
          numberWords(num, sizeof(num), t.tm_min, false);
          snprintf(strong, sizeof(strong), "oh %s", num);
        } else {
          numberWords(strong, sizeof(strong), t.tm_min, pt);
        }
      }
      textBL(r, F_WORDS_43_L, cx, 158 + dy, light, Align::Center);
      textBL(r, F_WORDS_43_B, cx, 208 + dy, strong, Align::Center);
      char d2[40];
      if (pt) snprintf(d2, sizeof(d2), "%d DE %s", t.tm_mday, MONTHS_PT[t.tm_mon % 12]);
      else snprintf(d2, sizeof(d2), "%s %d", MONTHS_EN[t.tm_mon % 12], t.tm_mday);
      upper(d2);
      trackedBL(r, F_11_B, cx, 242 + dy, d2, 2, Align::Center);
      greetLine(252);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_MINIMAL:
      dateLine(93);
      drawDigits(r, F_MIN_148_XB, hh, cx, 227 + dy, 7);
      drawDigits(r, F_MIN_148_XB, mm, cx - 4, 359 + dy, -7);
      {  // vertical gradient g170 -> g100 -> g45 approximated with a dither ramp
        const int top = 227 + dy - 108, bot = 359 + dy + 2;
        thinInk(r, cx - 130, top, 260, bot - top, [&](int yy) {
          const float t = static_cast<float>(yy - top) / (bot - top);
          const float g = t < 0.5f ? 170 - (170 - 100) * (t / 0.5f) : 100 - (100 - 45) * ((t - 0.5f) / 0.5f);
          return 0.3f + 0.7f * (255.0f - g) / 255.0f;
        });
      }
      dateLine(386);
      greetLine(405);
      break;
    case CrossPointSettings::CLOCK_STYLE_ARC: {
      dateLine(93);
      const int R = 131, acx = cx, acy = 274 + dy;
      constexpr int RISE = 5 * 60 + 48, SET = 18 * 60 + 12;  // fixed example sunrise/sunset (as the prototype)
      const int cur = t.tm_hour * 60 + t.tm_min;
      float p = static_cast<float>(cur - RISE) / (SET - RISE);
      p = p < 0 ? 0 : (p > 1 ? 1 : p);
      constexpr int SEG = 48;
      const int segsDone = static_cast<int>(p * SEG + 0.5f);
      for (int i = 0; i < SEG; i++) {
        const float a0 = 3.14159265f * (1.0f - static_cast<float>(i) / SEG);
        const float a1 = 3.14159265f * (1.0f - static_cast<float>(i + 1) / SEG);
        r.drawLine(acx + static_cast<int>(R * cosf(a0)), acy - static_cast<int>(R * sinf(a0)),
                   acx + static_cast<int>(R * cosf(a1)), acy - static_cast<int>(R * sinf(a1)), i < segsDone ? 5 : 2,
                   true);
      }
      disc(r, acx - R, acy, 8, true);
      disc(r, acx + R, acy, 8, true);
      const float a = 3.14159265f * (1.0f - p);
      const int sx = acx + static_cast<int>(R * cosf(a)), sy = acy - static_cast<int>(R * sinf(a));
      disc(r, sx, sy, 24, false);
      disc(r, sx, sy, 19, true);
      disc(r, sx, sy, 6, false);
      textBL(r, F_ARC_45_L, cx, 240 + dy, hhmm, Align::Center);
      const int lx = cx - 169, rx = cx + 169;
      textBL(r, F_13_SB, lx, 298 + dy, "05:48", Align::Left);
      textBL(r, F_13_SB, rx, 298 + dy, "18:12", Align::Right);
      trackedBL(r, F_10_XB, lx, 310 + dy, pt ? "NASCER DO SOL" : "SUNRISE", 1, Align::Left);
      trackedBL(r, F_10_XB, rx, 310 + dy, pt ? "P\xC3\x94R DO SOL" : "SUNSET", 1, Align::Right);
      greetLine(315);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_TYPO:
      dateLine(93);
      drawDigits(r, F_TYPO_82_B, hh, cx, 177 + dy, 7);
      r.fillRect(cx - 32, 196 + dy, 64, 4, true);
      drawDigits(r, F_TYPO_82_L, mm, cx - 3, 278 + dy, 1);
      greetLine(292);
      break;
    default:
      dateLine(93);
      drawDigits(r, F_CLOCK_90_L, hhmm, cx - 3, 182 + dy, 4);
      greetLine(201);
      break;
  }
}
