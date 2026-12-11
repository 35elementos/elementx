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
Box CoverGridHomeUi::cardBox() {
  // Same width and centre line as the dock, with a clear gap above it.
  const Box d = dockBox();
  return Box{d.x, d.y - Y(28) - Y(74), d.w, Y(74)};
}

int CoverGridHomeUi::selectedAction(const MappedInputManager& input) {
  const auto touch = routeTouch(input, /*withLongPress=*/true);
  if (!touch.routed || !touch.snap.touchReleased) return HIT_NONE;
  const int tx = touch.snap.touchX, ty = touch.snap.touchY;
  const Box d = dockBox();
  if (ty >= d.y - 4 && ty < d.y + d.h + 4) {
    const int i = dockIndexAt(tx, ty);
    return i >= 0 ? i : HIT_NONE;
  }
  if (cardBox().contains(tx, ty)) return HIT_CARD;
  if (touch.snap.longPress && clockZone().contains(tx, ty)) return HIT_CLOCK_LONG;
  return HIT_NONE;
}

void CoverGridHomeUi::draw(UiScreen&) {
  statusBar(renderer);
  {
    // Centre the clock block in the free area between the status bar and the continue-reading card.
    const int top = 44, bottom = cardBox().y - 12;
    const int h = desktopHeaderHeight(renderer);
    drawDesktopHeader(renderer, std::max(top, top + (bottom - top - h) / 2));
  }
  drawCard();
  dock(renderer, DOCK_HOME, focusVisible && focusIndex >= 1 ? focusIndex - 1 : -1);
}

void CoverGridHomeUi::drawCard() {
  const Box c = cardBox();
  card(renderer, c, 22, focusVisible && focusIndex == FOCUS_CARD, true);
  const int cy = c.y + c.h / 2;
  const int tile = S(42);
  const int tcx = c.x + X(15) + tile / 2;
  const Box tb{tcx - tile / 2, cy - tile / 2, tile, tile};
  roundBox(renderer, tb, S(13), true, 1, 2);
  iconCenter(renderer, Ic::BookOpen, 24, tcx, cy);
  const int tx = c.x + X(15) + tile + X(13);
  const int chev = 20;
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
    textCY(renderer, F_14_SB, tx, subY, pre);
    if (progress >= 0) textCY(renderer, F_14_SB, tx + renderer.getTextWidth(F_14_SB, pre) + 5, subY, progressText);
    progress >= 0 ? ex::progress(renderer, Box{tx, c.y + 55, right - chev - X(14) - tx, S(7)}, progress) : void();
  } else {
    textCY(renderer, F_14_SB, tx, c.y + 26, fit(renderer, F_14_SB, tr(STR_NO_OPEN_BOOK), maxW).c_str());
    textCY(renderer, F_14_SB, tx, c.y + 46, fit(renderer, F_14_SB, tr(STR_START_READING), maxW).c_str());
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

// Sunrise / sunset in minutes after local midnight for day-of-year `yday` (NOAA simplified formula). Default place:
// Sao Paulo (-23.55, -46.63), UTC-3, until the device has a location setting.
void sunTimes(int yday, int& riseMin, int& setMin) {
  constexpr float kPi = 3.14159265f, kLat = -23.55f, kLon = -46.63f, kTz = -3.0f;
  const float g = 2.0f * kPi / 365.0f * static_cast<float>(yday);
  const float eq = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g) - 0.014615f * cosf(2 * g) -
                              0.040849f * sinf(2 * g));
  const float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g) - 0.006758f * cosf(2 * g) +
                     0.000907f * sinf(2 * g) - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);
  const float lat = kLat * kPi / 180.0f;
  float c = cosf(90.833f * kPi / 180.0f) / (cosf(lat) * cosf(decl)) - tanf(lat) * tanf(decl);
  c = c < -1 ? -1 : (c > 1 ? 1 : c);
  const float ha = acosf(c) * 180.0f / kPi;
  riseMin = static_cast<int>(720.0f - 4.0f * (kLon + ha) - eq + kTz * 60.0f + 0.5f);
  setMin = static_cast<int>(720.0f - 4.0f * (kLon - ha) - eq + kTz * 60.0f + 0.5f);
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
    case CrossPointSettings::CLOCK_STYLE_RETRO: return 214;
    case CrossPointSettings::CLOCK_STYLE_CARDS: return 248;
    case CrossPointSettings::CLOCK_STYLE_WORDS: return 188;
    case CrossPointSettings::CLOCK_STYLE_MINIMAL: return 344;
    case CrossPointSettings::CLOCK_STYLE_ARC: return 280;
    case CrossPointSettings::CLOCK_STYLE_TYPO: return 332;
    default: return 164;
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

  // B12-7: every style is laid out relative to y (top of the date line) with its time block at ~60-70 % of the screen
  // width (stacked styles: the 148 px faces); the Desktop centres the block between the status bar and the card.
  const int W = r.getScreenWidth();
  const int cx = W / 2;
  auto dateLine = [&](int cy) { textCY(r, F_14_SB, cx, y + cy, date, Align::Center); };
  auto greetLine = [&](int cy) { textCY(r, F_14_SB, cx, y + cy, greeting, Align::Center); };

  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_RETRO: {
      dateLine(10);
      const Box b{cx - 160, y + 34, 320, 136};
      card(r, b, 24);
      char meta[24];
      snprintf(meta, sizeof(meta), "%s \xC2\xB7 %d %s", pt ? DOW3_PT[t.tm_wday % 7] : DOW3_EN[t.tm_wday % 7],
               t.tm_mday, pt ? MON3_PT[t.tm_mon % 12] : MON3_EN[t.tm_mon % 12]);
      trackedBL(r, F_14_SB, b.x + 24, b.y + 30, meta, 1, Align::Left);
      trackedBL(r, F_14_SB, b.x + b.w - 24, b.y + 30, h12 ? "12H" : "24H", 1, Align::Right);
      const int cell = r.getTextWidth(F_RETRO_MONO, "0") + 6;
      const int tw = 5 * cell - 6;
      int x = b.x + (b.w - tw) / 2;
      for (const char* p = hhmm; *p; ++p) {
        char ch[2] = {*p, 0};
        textBL(r, F_RETRO_MONO, x + (cell - 6 - r.getTextWidth(F_RETRO_MONO, ch)) / 2, b.y + 112, ch);
        x += cell;
      }
      greetLine(194);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_CARDS: {
      dateLine(10);
      const int cw = 140, ch = 170, gap = 36;
      const int x0 = cx - (2 * cw + gap) / 2;
      const int top = y + 34;
      for (int i = 0; i < 2; i++) {
        const Box b{x0 + i * (cw + gap), top, cw, ch};
        card(r, b, 26);
        r.fillRect(b.x + 4, b.y + b.h / 2, b.w - 8, 1, true);  // fold line
        r.fillRect(b.x + 4, b.y + b.h / 2 + 1, b.w - 8, 1, false);
        textBL(r, F_CARD_SB, b.x + b.w / 2, b.y + b.h / 2 + 31, i == 0 ? hh : mm, Align::Center);
      }
      textBL(r, F_CARDC_SB, cx, top + ch / 2 + 20, ":", Align::Center);
      greetLine(34 + ch + 28);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_WORDS: {
      dateLine(10);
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
      textBL(r, F_WORDS_43_L, cx, y + 72, light, Align::Center);
      textBL(r, F_WORDS_43_B, cx, y + 122, strong, Align::Center);
      char d2[40];
      if (pt) snprintf(d2, sizeof(d2), "%d DE %s", t.tm_mday, MONTHS_PT[t.tm_mon % 12]);
      else snprintf(d2, sizeof(d2), "%s %d", MONTHS_EN[t.tm_mon % 12], t.tm_mday);
      upper(d2);
      trackedBL(r, F_14_SB, cx, y + 156, d2, 1, Align::Center);
      greetLine(180);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_MINIMAL:
      dateLine(10);
      drawDigits(r, F_MIN_148_XB, hh, cx, y + 141, 7);
      drawDigits(r, F_MIN_148_XB, mm, cx - 4, y + 273, -7);
      dateLine(312);
      greetLine(334);
      break;
    case CrossPointSettings::CLOCK_STYLE_ARC: {
      dateLine(10);
      const int R = 150, acx = cx, acy = y + 36 + R;
      int RISE = 0, SET = 0;
      sunTimes(t.tm_yday, RISE, SET);
      char riseTxt[8], setTxt[8];
      snprintf(riseTxt, sizeof(riseTxt), "%02d:%02d", RISE / 60, RISE % 60);
      snprintf(setTxt, sizeof(setTxt), "%02d:%02d", SET / 60, SET % 60);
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
      textBL(r, F_ARC_L, cx, acy - 14, hhmm, Align::Center);
      const int lx = acx - R - 8, rx = acx + R + 8;
      textBL(r, F_14_SB, lx, acy + 30, riseTxt, Align::Left);
      textBL(r, F_14_SB, rx, acy + 30, setTxt, Align::Right);
      trackedBL(r, F_14_SB, lx, acy + 52, pt ? "NASCER" : "SUNRISE", 1, Align::Left);
      trackedBL(r, F_14_SB, rx, acy + 52, pt ? "P\xC3\x94R" : "SUNSET", 1, Align::Right);
      greetLine(acy - y + 84);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_TYPO:
      dateLine(10);
      drawDigits(r, F_MIN_148_XB, hh, cx, y + 138, 7);
      r.fillRect(cx - 40, y + 152, 80, 4, true);
      drawDigits(r, F_TYPO_L, mm, cx - 3, y + 282, 1);
      greetLine(318);
      break;
    default:
      dateLine(10);
      drawDigits(r, F_CLOCK_L, hhmm, cx - 3, y + 120, 4);
      greetLine(150);
      break;
  }
}
