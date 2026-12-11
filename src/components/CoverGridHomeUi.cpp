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

// The whole free area above the card: the faces differ in height and are centred there.
Box CoverGridHomeUi::clockZone() { return Box{X(40), 44, 480 - 2 * X(40), cardBox().y - 12 - 44}; }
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
constexpr float kPi = 3.14159265f;

// UTF-8 upper case for ASCII and Latin-1 letters (ç, á, ã... -> Ç, Á, Ã...).
void upper(char* s) {
  for (auto* p = reinterpret_cast<unsigned char*>(s); *p; ++p) {
    if (*p >= 'a' && *p <= 'z') {
      *p -= 32;
    } else if (*p == 0xC3 && p[1] >= 0xA0 && p[1] <= 0xBE && p[1] != 0xB7) {
      p[1] -= 0x20;
      ++p;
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

// Draws from the left edge x; returns the x after the last cell.
int drawDigitsAt(const GfxRenderer& r, int font, const char* s, int x, int baseline, int ls, bool black = true) {
  const int cell = cellWidth(r, font);
  for (const char* p = s; *p; ++p) {
    char ch[2] = {*p, 0};
    const int gw = r.getTextWidth(font, ch);
    const int adv = (*p == ':') ? gw : cell;
    // Digit faces use Montserrat's tabular (tnum) glyphs: equal advances, '1' has its foot.
    textBL(r, font, x + (adv - gw) / 2, baseline, ch, Align::Left, black);
    x += adv + ls;
  }
  return x - ls;
}

void drawDigits(const GfxRenderer& r, int font, const char* s, int centerX, int baseline, int ls, bool black = true) {
  drawDigitsAt(r, font, s, centerX - digitsWidth(r, font, s, ls) / 2, baseline, ls, black);
}

// Small caps-style label with letter tracking.
void trackedBL(const GfxRenderer& r, int font, int x, int baseline, const char* src, int tracking, Align a) {
  // Tracking is not applied around spaces by the renderer: widen word gaps explicitly.
  std::string wide;
  for (const char* q = src; *q; ++q) {
    wide += *q;
    if (*q == ' ') wide += "  ";
  }
  const char* s = wide.c_str();
  const int w = r.getTextAdvanceX(font, s, EpdFontFamily::REGULAR, static_cast<int8_t>(tracking));
  if (a == Align::Center) x -= w / 2;
  if (a == Align::Right) x -= w;
  r.drawText(font, x, baseline - r.getFontAscenderSize(font), s, true, EpdFontFamily::REGULAR,
             BidiUtils::BidiBaseDir::AUTO, static_cast<int8_t>(tracking));
}

// 1 px line (Bresenham) keeping only the pixels the predicate accepts.
template <class Keep>
void plotLine(const GfxRenderer& r, int x0, int y0, int x1, int y1, bool black, const Keep& keep) {
  const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    if (keep(x0, y0)) r.drawPixel(x0, y0, black);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

// A ribbon of n fine curves that sweep across [x0, x1] and twist around a common wave, so the strands
// gather and fan out like the lines in the ElementX wallpapers.
struct Ribbon {
  int x0, x1, yMid, amp, spread, n;
  float waves, phase, twist, twistPhase;
};

template <class Keep>
void ribbon(const GfxRenderer& r, const Ribbon& rb, bool black, const Keep& keep) {
  const float span = static_cast<float>(rb.x1 - rb.x0);
  for (int i = 0; i < rb.n; i++) {
    const float f = rb.n > 1 ? static_cast<float>(i) / (rb.n - 1) - 0.5f : 0.0f;
    int px = 0, py = 0;
    for (int x = rb.x0;; x += 3) {
      if (x > rb.x1) x = rb.x1;
      const float t = (x - rb.x0) / span;
      const float base = rb.yMid + rb.amp * sinf(2 * kPi * rb.waves * t + rb.phase);
      const float s = rb.spread * (0.45f + 0.55f * t);
      const int y = static_cast<int>(base + f * s * cosf(kPi * rb.twist * t + rb.twistPhase + f * 0.9f));
      if (x > rb.x0) plotLine(r, px, py, x, y, black, keep);
      px = x;
      py = y;
      if (x == rb.x1) break;
    }
  }
}

// Ring of radius R, thickness th, keeping only pixels the predicate accepts (dx, dy from the centre).
template <class Keep>
void ring(const GfxRenderer& r, int cx, int cy, float R, float th, bool black, const Keep& keep) {
  const int e = static_cast<int>(R) + 1;
  for (int dy = -e; dy <= e; dy++) {
    for (int dx = -e; dx <= e; dx++) {
      const float d = sqrtf(static_cast<float>(dx * dx + dy * dy));
      if (d <= R && d > R - th && keep(dx, dy)) r.drawPixel(cx + dx, cy + dy, black);
    }
  }
}

// Four-point star with concave sides (half-length a).
void sparkle(const GfxRenderer& r, int cx, int cy, int a) {
  for (int dy = -a; dy <= a; dy++) {
    for (int dx = -a; dx <= a; dx++) {
      const float u = sqrtf(std::abs(dx) / static_cast<float>(a)) + sqrtf(std::abs(dy) / static_cast<float>(a));
      if (u <= 1.0f) r.drawPixel(cx + dx, cy + dy, true);
    }
  }
}

// Line icon for the time of day: sunrise (morning), sun (afternoon), moon (evening and night).
// (cx, horizon) is the centre of the horizon line.
void dayIcon(const GfxRenderer& r, int cx, int horizon, int h24) {
  const auto all = [](int, int) { return true; };
  if (h24 >= 5 && h24 < 12) {
    r.fillRect(cx - 24, horizon, 48, 2, true);
    const int sy = horizon - 3;
    ring(r, cx, sy, 11.0f, 2.0f, true, [](int, int dy) { return dy <= 0; });
    for (int k = 0; k < 5; k++) {
      const float a = kPi * (k + 1) / 6.0f;
      r.drawLine(cx + static_cast<int>(16 * cosf(a)), sy - static_cast<int>(16 * sinf(a)),
                 cx + static_cast<int>(22 * cosf(a)), sy - static_cast<int>(22 * sinf(a)), 2, true);
    }
  } else if (h24 >= 12 && h24 < 18) {
    const int sy = horizon - 14;
    ring(r, cx, sy, 8.0f, 2.0f, true, all);
    for (int k = 0; k < 8; k++) {
      const float a = kPi * k / 4.0f;
      r.drawLine(cx + static_cast<int>(12 * cosf(a)), sy - static_cast<int>(12 * sinf(a)),
                 cx + static_cast<int>(17 * cosf(a)), sy - static_cast<int>(17 * sinf(a)), 2, true);
    }
  } else {
    const int sy = horizon - 13, ox = 6, oy = -4;
    constexpr float R1 = 12.0f, R2 = 10.0f;
    ring(r, cx, sy, R1, 2.0f, true, [&](int dx, int dy) {
      return (dx - ox) * (dx - ox) + (dy - oy) * (dy - oy) > R2 * R2;
    });
    ring(r, cx + ox, sy + oy, R2, 2.0f, true, [&](int dx, int dy) {
      return (dx + ox) * (dx + ox) + (dy + oy) * (dy + oy) < R1 * R1;
    });
  }
}
}  // namespace

// Heights are measured from the top of the block (y) to the bottom of the greeting.
int CoverGridHomeUi::desktopHeaderHeight(GfxRenderer&) {
  if (!halClock.isAvailable()) return 0;
  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_ORBIT: return 362;
    case CrossPointSettings::CLOCK_STYLE_CONTRAST: return 168;
    case CrossPointSettings::CLOCK_STYLE_DIAGONAL: return 314;
    case CrossPointSettings::CLOCK_STYLE_SPARK: return 266;
    case CrossPointSettings::CLOCK_STYLE_ECLIPSE: return 392;
    default: return 350;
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
  // Date in two spaced-caps lines: weekday, then day and month.
  char day[24], date[32];
  snprintf(day, sizeof(day), "%s", pt ? DAYS_PT[t.tm_wday % 7] : DAYS_EN[t.tm_wday % 7]);
  if (pt) snprintf(date, sizeof(date), "%d de %s", t.tm_mday, MONTHS_PT[t.tm_mon % 12]);
  else snprintf(date, sizeof(date), "%s %d", MONTHS_EN[t.tm_mon % 12], t.tm_mday);
  upper(day);
  upper(date);

  const int h24 = t.tm_hour;
  const bool h12 = SETTINGS.clockFormat == 1;
  const int hShown = h12 ? (h24 % 12 == 0 ? 12 : h24 % 12) : h24;
  char hh[4], mm[4], hhmm[8], cmm[6];
  snprintf(hh, sizeof(hh), "%02d", hShown);
  snprintf(mm, sizeof(mm), "%02d", t.tm_min);
  snprintf(hhmm, sizeof(hhmm), "%s:%s", hh, mm);
  snprintf(cmm, sizeof(cmm), ":%s", mm);

  // Greeting: h<6 madrugada, <12 manhã, <18 tarde, else noite (+ name when set).
  const char* greet;
  if (pt) greet = h24 < 6 ? "Boa madrugada" : (h24 < 12 ? "Bom dia" : (h24 < 18 ? "Boa tarde" : "Boa noite"));
  else greet = h24 < 5 ? "Good night" : (h24 < 12 ? "Good morning" : (h24 < 18 ? "Good afternoon" : "Good evening"));
  char greeting[72];
  if (SETTINGS.userName[0]) snprintf(greeting, sizeof(greeting), "%s, %s", greet, SETTINGS.userName);
  else snprintf(greeting, sizeof(greeting), "%s", greet);

  // Every face is laid out from y (top of the block); the Desktop centres the block between the status bar and
  // the card. Shared language: Montserrat Light digits, the date in two spaced-caps lines, the greeting below and
  // one graphic element per face.
  const int W = r.getScreenWidth();
  const int cx = W / 2;
  auto dateLines = [&](int baseline) {
    trackedBL(r, F_14_SB, cx, baseline, day, 3, Align::Center);
    trackedBL(r, F_14_SB, cx, baseline + 21, date, 3, Align::Center);
  };
  auto greetLine = [&](int cy) { textCY(r, F_17_SB, cx, y + cy, greeting, Align::Center); };
  const auto all = [](int, int) { return true; };

  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_ORBIT: {
      // Stacked hours over minutes inside an orbit; the ring is solid for the minutes gone, dotted for the rest,
      // and the planet sits on the current minute.
      dateLines(y + 10);
      constexpr int R = 152;
      const int ocy = y + 50 + R;
      drawDigits(r, F_CLOCK_L, hh, cx, ocy - 40, 6);
      r.fillRect(cx - 62, ocy - 21, 124, 2, true);
      drawDigits(r, F_CLOCK_L, mm, cx, ocy + 78, 6);
      textCY(r, F_17_SB, cx, ocy + 114, greeting, Align::Center);
      const float frac = t.tm_min / 60.0f;
      const int steps = static_cast<int>(2 * kPi * R);
      for (int k = 0; k < steps; k++) {
        const float p = static_cast<float>(k) / steps, a = 2 * kPi * p;
        const int px = cx + static_cast<int>(lroundf(R * sinf(a))), py = ocy - static_cast<int>(lroundf(R * cosf(a)));
        if (p <= frac) {
          r.drawPixel(px, py, true);
          r.drawPixel(cx + static_cast<int>(lroundf((R - 1) * sinf(a))),
                      ocy - static_cast<int>(lroundf((R - 1) * cosf(a))), true);
        } else if (k % 6 < 2) {
          r.drawPixel(px, py, true);
        }
      }
      const float a = 2 * kPi * frac;
      const int dx = cx + static_cast<int>(lroundf(R * sinf(a))), dy = ocy - static_cast<int>(lroundf(R * cosf(a)));
      disc(r, dx, dy, 24, false);
      disc(r, dx, dy, 15, true);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_CONTRAST: {
      // Extra-bold hours, light minutes, and the day in five parts with the current one inked.
      const int base = y + 80;
      const int wH = digitsWidth(r, F_CLOCK_XB, hh, 4), wM = digitsWidth(r, F_CLOCK_L, cmm, 4);
      const int x0 = cx - (wH + 6 + wM) / 2;
      const int x1 = drawDigitsAt(r, F_CLOCK_XB, hh, x0, base, 4);
      drawDigitsAt(r, F_CLOCK_L, cmm, x1 + 6, base, 4);
      constexpr int SEGS = 5, sw = 36, sh = 7, sg = 8;
      const int cur = std::min(SEGS - 1, (h24 * 60 + t.tm_min) * SEGS / 1440);
      const int sx = cx - (SEGS * sw + (SEGS - 1) * sg) / 2;
      for (int i = 0; i < SEGS; i++) {
        r.fillRoundedRect(sx + i * (sw + sg), base + 30, sw, sh, 3, i == cur ? Color::Black : Color::LightGray);
      }
      greetLine(base - y + 30 + sh + 44);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_DIAGONAL: {
      // Hours up left, bigger minutes down right, split by a slash; a sun or moon marks the time of day.
      dateLines(y + 10);
      const int hb = y + 142, mb = y + 266;
      const int top = y + 64, bot = y + 270, xT = cx + 44, xB = cx - 114;
      const auto slashX = [&](int yy) { return xT + (xB - xT) * (yy - top) / (bot - top); };
      // Digits are tabular, so these clearances hold for every time.
      drawDigitsAt(r, F_CLOCK_L, hh, slashX(hb) - 12 - digitsWidth(r, F_CLOCK_L, hh, 4), hb, 4);
      drawDigitsAt(r, F_TYPO_L, mm, slashX(mb - 104) + 10, mb, 4);
      r.drawLine(xT, top, xB, bot, 2, true);
      dayIcon(r, cx - 150, mb - 6, h24);
      greetLine(mb - y + 42);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_SPARK: {
      // The time in a rounded frame that opens at two corners, each held by a four-point spark.
      dateLines(y + 10);
      const Box b{cx - 200, y + 62, 400, 150};
      constexpr int rad = 58, gap = 22;
      // Rounded at top-left and bottom-right; square corners at top-right and bottom-left, where the sparks sit.
      r.drawRoundedRect(b.x, b.y, b.w, b.h, 2, rad, true, false, false, true, true);
      r.fillRect(b.x + b.w - gap, b.y - gap, 2 * gap, 2 * gap, false);
      r.fillRect(b.x - gap, b.y + b.h - gap, 2 * gap, 2 * gap, false);
      sparkle(r, b.x + b.w - 1, b.y + 1, 25);
      sparkle(r, b.x + 1, b.y + b.h - 1, 21);
      drawDigits(r, F_CLOCK_L, hhmm, cx, b.y + b.h / 2 + 39, 4);
      greetLine(b.y + b.h - y + 42);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_ECLIPSE: {
      // A black disc with the time in white over a ribbon of white strands.
      dateLines(y + 10);
      constexpr int R = 152;
      const int ecy = y + 52 + R;
      disc(r, cx, ecy, 2 * R, true);
      drawDigits(r, F_CLOCK_S_L, hhmm, cx, ecy - 6, 3, false);
      const Ribbon rb{cx - R, cx + R, ecy + 70, 24, 96, 26, 0.75f, 2.4f, 1.2f, 0.3f};
      const float lim = (R - 2.0f) * (R - 2.0f);
      ribbon(r, rb, false, [&](int x, int yy) {
        return static_cast<float>((x - cx) * (x - cx) + (yy - ecy) * (yy - ecy)) < lim;
      });
      greetLine(ecy + R - y + 30);
      break;
    }
    default: {
      // Onda: the date between two short rules, the time, and a ribbon of fine lines across the screen.
      r.fillRect(cx - 22, y, 44, 1, true);
      dateLines(y + 30);
      r.fillRect(cx - 22, y + 70, 44, 1, true);
      drawDigits(r, F_CLOCK_L, hhmm, cx - 3, y + 180, 4);
      greetLine(222);
      const Ribbon rb{0, W - 1, y + 300, 34, 104, 16, 0.85f, 3.6f, 1.0f, 0.5f};
      ribbon(r, rb, true, all);
      break;
    }
  }
}
