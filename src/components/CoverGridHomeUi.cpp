#include "CoverGridHomeUi.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalPowerManager.h>
#include <WiFi.h>
#include <I18n.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "fontIds.h"
#include "UITheme.h"
#include "icons/blocks.h"
#include "icons/book.h"
#include "icons/folder.h"
#include "icons/library.h"
#include "icons/settings2.h"
#include "icons/transfer.h"
#include "icons/wifi.h"
#include "util/BookProgress.h"

namespace fui = freeink::ui;
namespace {
constexpr fui::ActionId SELECT = 1;
// Grid cell padding around each cover; also feeds the screen's horizontal
// inset so the cover columns land on the header chrome's inset line.
constexpr int16_t COVER_CELL_INSET = 6;
constexpr int COVER_ROW_EXTRA_HEIGHT = 8;
}  // namespace

CoverGridHomeUi::CoverGridHomeUi(GfxRenderer& renderer)
    : UiAppHost(renderer), coverCache(renderer), renderer(renderer) {}

void CoverGridHomeUi::begin(const std::vector<RecentBook>& recent, bool opds, bool continuing) {
  books = &recent;
  hasOpds = opds;
  hasContinueReading = continuing;
  if (!recent.empty()) coverCache.begin();
  resetUi();
  app.on(SELECT, &CoverGridHomeUi::onAction, this);
  app.setScreen(&CoverGridHomeUi::screenFn, this);
  refreshCoverPaths();
  progress = hasContinueReading && !books->empty() ? loadBookProgress(books->front().path) : -1;
  if (progress >= 0) snprintf(progressText, sizeof(progressText), "%d%%", progress);
}

void CoverGridHomeUi::refreshCoverPaths() {
  coverCache.invalidate();
  for (size_t i = 0; i < books->size() && i < coverPaths.size(); ++i) refreshCoverPath(i);
}

void CoverGridHomeUi::refreshCoverPath(size_t index) {
  if (index >= books->size() || index >= coverPaths.size()) return;
  coverCache.invalidate(index);
  coverPaths[index] =
      thumbHeight > 0 ? UITheme::getCoverThumbPath((*books)[index].coverBmpPath, thumbHeight) : std::string();
}

int CoverGridHomeUi::thumbHeightFor() const { return thumbHeight > 0 ? thumbHeight : THUMB_HEIGHT; }

bool CoverGridHomeUi::takeThumbHeightChanged() { return std::exchange(thumbHeightChanged, false); }

void CoverGridHomeUi::noteThumbHeight(int slotHeight) {
  // One shared height for every slot (hero and grid covers are the same
  // size). The +8 surplus gives the paint clip a little bleed so the art's
  // rightward nudge never exposes the left edge; covers narrower than the
  // 2:3 slot may show a thin sliver at the sides rather than being cropped.
  const int height = std::max(1, slotHeight + 8);
  if (thumbHeight != height) {
    thumbHeight = height;
    thumbHeightChanged = true;
    refreshCoverPaths();
  }
}

void CoverGridHomeUi::onAction(const fui::ActionEvent& event, void* user) {
  auto& self = *static_cast<CoverGridHomeUi*>(user);
  self.pending = event.value;
  self.app.clearTapFlash();
}

int CoverGridHomeUi::selectedAction(const MappedInputManager& input) {
  pending = -1;
  const auto touch = routeTouch(input);
  return touch.snap.touchReleased ? pending : -1;
}

void CoverGridHomeUi::screenFn(UiScreen& screen, void* user) { static_cast<CoverGridHomeUi*>(user)->draw(screen); }

void CoverGridHomeUi::draw(UiScreen& screen) {
  coverCache.prepare();
  const auto& theme = screen.theme();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true);
  // Sides clear the rounded corners like the header, so the grid lines up under it.
  const int corner = BoardConfig::ACTIVE.cornerRadius;
  const auto left = static_cast<int16_t>(std::max(safe.x, corner));
  const auto right = static_cast<int16_t>(std::max(renderer.getScreenWidth() - safe.x - safe.width, corner));
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(safe.y), right,
                                                static_cast<int16_t>(renderer.getScreenHeight() - safe.y - safe.height),
                                                left});
  // Horizontal inset sized so the outer cover columns (content x plus the
  // grid's cell inset) sit on the theme's side-padding line: the heading and
  // tabs then align with the clock and battery, which tuck a few px further
  // in (headerStatusInset's optical bias).
  const int16_t hInset = std::max<int16_t>(
      0, static_cast<int16_t>(UITheme::getInstance().getMetrics().headerSidePadding - COVER_CELL_INSET - left));
  // Drop the status band, hero, and grid down: touch boards get a full step
  // (no button-hint band to fit), button boards a modest nudge. The tabs stay
  // put (bottom-anchored below).
  const int16_t topInset =
      BoardConfig::hasTouch() ? static_cast<int16_t>(theme.spaceLg) : static_cast<int16_t>(theme.spaceSm + 4);
  screen.insetContent(fui::Insets{topInset, hInset, theme.spaceSm, hInset});
  const bool landscape = renderer.getScreenWidth() > renderer.getScreenHeight();
  // Reserve the band's slot in the flow (its content draws at a fixed screen
  // position in drawHeaderBand); the slot doubles as padding above the heading.
  screen.takeTop(UITheme::getInstance().getMetrics().batteryBarHeight, theme.spaceSm);
  // Button boards run tighter above the tabs to make room for the top step.
  const int16_t tabGap = BoardConfig::hasTouch() ? theme.spaceSm : static_cast<int16_t>(4);
  const auto& board = BoardConfig::ACTIVE;
  auto tabRect = screen.takeBottom(UITheme::getInstance().getMetrics().coverGridTabBarHeight, tabGap);
  // The board's tab height sits at the bottom of the theme's slot, then its
  // offset lower; the slot itself is unchanged, so the grid keeps its size.
  const auto tabHeight = static_cast<int16_t>(tabRect.height * board.tabBarHeightPct / 100);
  tabRect.y = static_cast<int16_t>(tabRect.y + tabRect.height - tabHeight + board.tabBarOffsetY);
  tabRect.height = tabHeight;
  // The board's share of the row the tabs spread across, centered.
  const auto fitTabWidth = [&board](fui::Rect rect) {
    const auto width = static_cast<int16_t>(rect.width * board.tabBarWidthPct / 100);
    rect.x = static_cast<int16_t>(rect.x + (rect.width - width) / 2);
    rect.width = width;
    return rect;
  };
  // Clean desktop: date, clock and greeting on top, then the continue-reading card.
  {
    const int16_t headerHeight = static_cast<int16_t>(desktopHeaderHeight(renderer));
    const auto header = screen.takeTop(headerHeight, theme.spaceLg);
    drawDesktopHeader(renderer, header.y);
  }
  if (books->empty()) {
    drawTabs(screen, fitTabWidth(tabRect.inset(fui::Insets{0, COVER_CELL_INSET, 0, COVER_CELL_INSET})));
    drawEmpty(screen);
    drawHeaderBand();
    return;
  }
  const fui::Rect body = screen.body();
  grid.gap = grid.rowGap = std::max<int>(4, body.width / 100);
  drawCurrent(screen, screen.takeTop(body.height, 0), body.height);
  tabRect.x = gridBounds.x + grid.cellInset.left;
  tabRect.width = gridBounds.width - grid.cellInset.left - grid.cellInset.right;
  drawTabs(screen, fitTabWidth(tabRect));
  drawHeaderBand();
}

void CoverGridHomeUi::drawHeaderBand() {
  // The stock full-width band at the theme's topPadding, exactly like every
  // pushed screen's header: the battery/clock hold one position across the
  // whole UI, and the grid is widened to meet them (see the hInset above).
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  if (halClock.isAvailable()) {
    // Desktop: the big clock header replaces the stock band; keep only a battery percentage.
    char batt[8];
    snprintf(batt, sizeof(batt), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
    const int w = renderer.getTextWidth(SMALL_FONT_ID, batt);
    const int corner = BoardConfig::ACTIVE.cornerRadius;
    const int x = renderer.getScreenWidth() - w - std::max(metrics.headerSidePadding, corner);
    renderer.drawText(SMALL_FONT_ID, x, metrics.topPadding + 4, batt);
    // Wi-Fi glyph (same icon as the Wi-Fi screens) only while connected.
    if (WiFi.status() == WL_CONNECTED) renderer.drawIcon(WifiIcon, x - 32 - 8, metrics.topPadding - 2, 32);
    return;
  }
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.batteryBarHeight}, nullptr);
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

// Filled disc via polygon (the renderer has no circle primitive).
void disc(GfxRenderer& r, int cx, int cy, int rad, bool state) {
  constexpr int N = 20;
  int xs[N], ys[N];
  for (int i = 0; i < N; i++) {
    const float a = 6.2831853f * i / N;
    xs[i] = cx + static_cast<int>(rad * cosf(a) + (cosf(a) >= 0 ? 0.5f : -0.5f));
    ys[i] = cy + static_cast<int>(rad * sinf(a) + (sinf(a) >= 0 ? 0.5f : -0.5f));
  }
  r.fillPolygon(xs, ys, N, state);
}
}  // namespace

// Height of the Desktop clock block (date/clock/greeting or the chosen style).
int CoverGridHomeUi::desktopHeaderHeight(GfxRenderer& renderer) {
  if (!halClock.isAvailable()) return 0;
  const int c14 = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const int c18 = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_RETRO:
      return 2 * c14 + c18 + 16 + 12;
    case CrossPointSettings::CLOCK_STYLE_CARDS:
      return c18 + 20 + 8 + c14;
    case CrossPointSettings::CLOCK_STYLE_WORDS:
      return c14 + 4 + c18 + 8 + c14;
    case CrossPointSettings::CLOCK_STYLE_MINIMAL:
      return 2 * c18 + 4 + 8 + c14;
    case CrossPointSettings::CLOCK_STYLE_ARC:
      return c14 + 6 + 10 + 90 + 8 + c14;
    case CrossPointSettings::CLOCK_STYLE_TYPO:
      return 2 * c18 + 18 + 8 + c14;
    default:
      return 2 * c14 + c18 + 12;
  }
}

void CoverGridHomeUi::drawDesktopHeader(GfxRenderer& renderer, int y) {
  struct tm t{};
  if (!halClock.isAvailable() || !halClock.localTime(t)) return;
  const auto lang = I18n::getInstance().getLanguage();
  const bool pt = lang == Language::PT || lang == Language::P2;
  static const char* const DAYS_EN[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                        "Thursday", "Friday", "Saturday"};
  static const char* const DAYS_PT[] = {"domingo", "segunda-feira", "terça-feira", "quarta-feira",
                                        "quinta-feira", "sexta-feira", "sábado"};
  static const char* const MONTHS_EN[] = {"January", "February", "March",     "April",   "May",      "June",
                                          "July",    "August",   "September", "October", "November", "December"};
  static const char* const MONTHS_PT[] = {"janeiro", "fevereiro", "março",   "abril",   "maio",     "junho",
                                          "julho",   "agosto",    "setembro", "outubro", "novembro", "dezembro"};
  char date[56];
  if (pt) {
    snprintf(date, sizeof(date), "%s, %d de %s", DAYS_PT[t.tm_wday % 7], t.tm_mday, MONTHS_PT[t.tm_mon % 12]);
  } else {
    snprintf(date, sizeof(date), "%s, %s %d", DAYS_EN[t.tm_wday % 7], MONTHS_EN[t.tm_mon % 12], t.tm_mday);
  }
  char clock[12];
  if (!halClock.formatTime(clock, sizeof(clock), SETTINGS.clockFormat == 1)) clock[0] = '\0';
  const bool morning = t.tm_hour >= 5 && t.tm_hour < 12;
  const bool afternoon = t.tm_hour >= 12 && t.tm_hour < 18;
  const char* greeting = pt ? (morning ? "Bom dia" : (afternoon ? "Boa tarde" : "Boa noite"))
                            : (morning ? "Good morning" : (afternoon ? "Good afternoon" : "Good evening"));
  const int c14 = renderer.getLineHeight(NOTOSANS_14_FONT_ID);
  const int c18 = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int W = renderer.getScreenWidth();
  const auto B = EpdFontFamily::BOLD;
  const int h24 = t.tm_hour;
  const int hShown = SETTINGS.clockFormat == 1 ? (h24 % 12 == 0 ? 12 : h24 % 12) : h24;
  char hh[4], mm[4];
  snprintf(hh, sizeof(hh), "%02d", hShown);
  snprintf(mm, sizeof(mm), "%02d", t.tm_min);

  switch (SETTINGS.clockStyle) {
    case CrossPointSettings::CLOCK_STYLE_RETRO: {
      // LCD-style: clock in a double frame (no seconds: the Desktop does not tick).
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, date);
      y += c14 + 6;
      const int tw = renderer.getTextWidth(NOTOSANS_18_FONT_ID, clock, B);
      const int bw = tw + 48, bh = c18 + 16;
      const int bx = (W - bw) / 2;
      renderer.drawRoundedRect(bx, y, bw, bh, 2, 6, true);
      renderer.drawRoundedRect(bx + 5, y + 5, bw - 10, bh - 10, 1, 3, true);
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y + 8, clock, true, B);
      y += bh + 6;
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, greeting);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_CARDS: {
      const int cw = renderer.getTextWidth(NOTOSANS_18_FONT_ID, "00", B) + 40, ch = c18 + 20, gap = 26;
      const int x0 = (W - (2 * cw + gap)) / 2;
      for (int i = 0; i < 2; i++) {
        const int x = x0 + i * (cw + gap);
        renderer.fillRoundedRect(x, y, cw, ch, 8, Color::LightGray);
        renderer.drawRoundedRect(x, y, cw, ch, 1, 8, true);
        const char* s = i == 0 ? hh : mm;
        renderer.drawText(NOTOSANS_18_FONT_ID, x + (cw - renderer.getTextWidth(NOTOSANS_18_FONT_ID, s, B)) / 2,
                          y + 10, s, true, B);
      }
      renderer.drawText(NOTOSANS_18_FONT_ID, x0 + cw + (gap - renderer.getTextWidth(NOTOSANS_18_FONT_ID, ":", B)) / 2,
                        y + 10, ":", true, B);
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y + ch + 8, date);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_WORDS: {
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
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, light);
      y += c14 + 4;
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, strong, true, B);
      y += c18 + 8;
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, date);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_MINIMAL:
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, hh, true, B);
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y + c18 + 4, mm, true, B);
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y + 2 * c18 + 12, date);
      break;
    case CrossPointSettings::CLOCK_STYLE_ARC: {
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, date);
      y += c14 + 6;
      constexpr int R = 90;
      const int cx = W / 2, cy = y + 10 + R;
      // Fixed example sunrise/sunset (no geolocation on the device), as in the prototype.
      constexpr int RISE = 5 * 60 + 48, SET = 18 * 60 + 12;
      const int cur = t.tm_hour * 60 + t.tm_min;
      float p = static_cast<float>(cur - RISE) / (SET - RISE);
      p = p < 0 ? 0 : (p > 1 ? 1 : p);
      constexpr int SEG = 36;
      const int segsDone = static_cast<int>(p * SEG + 0.5f);
      for (int i = 0; i < SEG; i++) {
        const float a0 = 3.14159265f * (1.0f - static_cast<float>(i) / SEG);
        const float a1 = 3.14159265f * (1.0f - static_cast<float>(i + 1) / SEG);
        renderer.drawLine(cx + static_cast<int>(R * cosf(a0)), cy - static_cast<int>(R * sinf(a0)),
                          cx + static_cast<int>(R * cosf(a1)), cy - static_cast<int>(R * sinf(a1)),
                          i < segsDone ? 5 : 1, true);
      }
      disc(renderer, cx - R, cy, 4, true);
      disc(renderer, cx + R, cy, 4, true);
      const float a = 3.14159265f * (1.0f - p);
      const int sx = cx + static_cast<int>(R * cosf(a)), sy = cy - static_cast<int>(R * sinf(a));
      disc(renderer, sx, sy, 11, false);
      disc(renderer, sx, sy, 8, true);
      disc(renderer, sx, sy, 3, false);
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, cy - c18 - 6, clock, true, B);
      const char* rise = "05:48";
      const char* sset = "18:12";
      renderer.drawText(NOTOSANS_14_FONT_ID, cx - R - renderer.getTextWidth(NOTOSANS_14_FONT_ID, rise) / 2, cy + 8,
                        rise);
      renderer.drawText(NOTOSANS_14_FONT_ID, cx + R - renderer.getTextWidth(NOTOSANS_14_FONT_ID, sset) / 2, cy + 8,
                        sset);
      break;
    }
    case CrossPointSettings::CLOCK_STYLE_TYPO: {
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, hh, true, B);
      y += c18 + 4;
      renderer.fillRect((W - 64) / 2, y, 64, 3, true);
      y += 14;
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, mm, true, B);
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y + c18 + 8, date);
      break;
    }
    default:
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, date);
      y += c14 + 6;
      renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, clock, true, B);
      y += c18 + 6;
      renderer.drawCenteredText(NOTOSANS_14_FONT_ID, y, greeting);
      break;
  }
}

void CoverGridHomeUi::drawEmpty(UiScreen& screen) {
  const auto& theme = screen.theme();
  const auto body = screen.body();
  auto title = theme.titleText;
  title.bold = true;
  title.align = fui::TextAlign::Center;
  auto message = theme.bodyText;
  message.align = fui::TextAlign::Center;
  constexpr int16_t ICON_SIZE = 32;
  const int16_t titleHeight = screen.target().lineHeight(title.font);
  const int16_t messageHeight = screen.target().lineHeight(message.font);
  const int16_t contentHeight = ICON_SIZE + theme.spaceLg + titleHeight + theme.spaceSm + messageHeight;
  int16_t y = body.y + std::max(0, (body.height - contentHeight) / 2);
  renderer.drawIcon(BookIcon, body.x + (body.width - ICON_SIZE) / 2, y, ICON_SIZE);
  y += ICON_SIZE + theme.spaceLg;
  screen.target().text(fui::Rect{body.x, y, body.width, titleHeight}, tr(STR_NO_OPEN_BOOK), title);
  y += titleHeight + theme.spaceSm;
  screen.target().text(fui::Rect{body.x, y, body.width, messageHeight}, tr(STR_START_READING), message);
}

void CoverGridHomeUi::drawCurrent(UiScreen& screen, fui::Rect rect, const int coverRowHeight) {
  const auto& theme = screen.theme();
  const auto& book = books->front();
  card.title = book.title.c_str();
  card.author = book.author.empty() ? nullptr : book.author.c_str();
  card.meta = nullptr;
  card.progressLabel = progress >= 0 ? progressText : nullptr;
  card.centerTextOnCover = true;
  card.progress = std::max(0, progress);
  card.progressMax = progress >= 0 ? 100 : 0;
  card.action = SELECT;
  // The featured card's selected state is a slim accent bar drawn after the
  // card (see below), not a bookCard indicator: every ring/outline treatment
  // tried here either overwhelmed the large cover or made the heading above
  // read as misaligned.
  card.state = fui::StateNormal;
  card.styles = theme.listRow;
  card.styles.selected.background = fui::Paint::dither(fui::Color::LightGray);
  // The grid thumbs' selection ring draws with this border: gray like Lyra's
  // selection box, not solid black.
  card.styles.selected.border = fui::Paint::dither(fui::Color::LightGray);
  card.styles.selected.foreground = fui::Paint::solid(fui::Color::Black);
  card.styles.selected.radius = theme.listRowRadius;
  card.styles.active = card.styles.selected;
  card.titleText = theme.bodyText;
  card.titleText.maxLines = renderer.getScreenWidth() > renderer.getScreenHeight() ? 1 : 2;
  card.authorText = theme.smallText;
  card.progressText = theme.smallText;
  card.progressHeight = 6;
  card.padding = fui::Insets{6, 6, 6, 6};
  card.gap = theme.spaceLg + theme.spaceSm;
  // Fit the shared 2:3 cover box within both the row and a grid column. No
  // gap reserve: the cell insets already keep adjacent covers apart, and the
  // SpaceBetween layout absorbs whatever slack remains.
  const int maxCoverWidth = rect.width / GRID_COLUMNS - 2 * COVER_CELL_INSET;
  card.coverSize.height = std::max(1, std::min(std::min<int>(rect.height, coverRowHeight) - 12, maxCoverWidth * 3 / 2));
  card.coverSize.width = std::max(1, card.coverSize.height * 2 / 3);
  noteThumbHeight(card.coverSize.height);
  gridBounds = layoutGrid(screen.body());
  rect.x = gridBounds.x;
  rect.width = gridBounds.width;
  card.coverPainterUserData = this;
  card.coverPainter = [](fui::DrawTarget& target, fui::Rect cover, const fui::BookCardProps&, void* user) {
    return static_cast<CoverGridHomeUi*>(user)->paintFramedCover(target, cover, 0);
  };
  fui::bookCard(screen.frame(), rect, card);

  if (selected == 0 && !BoardConfig::hasTouch()) {
    // Button boards only: a vertical accent bar left of the card, cover-height
    // and vertically centered on it, marks the featured card as the button
    // cursor without framing the cover. Touch boards tap directly and need no
    // cursor on the hero card.
    const int16_t barH = card.coverSize.height;
    screen.target().fill(
        fui::Rect{static_cast<int16_t>(rect.x - 5), static_cast<int16_t>(rect.y + (rect.height - barH) / 2), 3, barH},
        fui::Paint::dither(fui::Color::LightGray));
  }
}

fui::Rect CoverGridHomeUi::layoutGrid(fui::Rect rect) {
  // Exactly the hero's box: the three-equal-rows split in draw() already
  // guarantees it fits, and sharing the size keeps one cached thumb per book.
  grid.cellInset = fui::Insets{COVER_CELL_INSET, COVER_CELL_INSET, COVER_CELL_INSET, COVER_CELL_INSET};
  grid.coverSize = card.coverSize;
  grid.rowHeight = grid.coverSize.height + 12;
  // Full content width: the SpaceBetween column layout pins the outer covers
  // to the rect edges, so the grid reaches the chrome's inset line instead of
  // centering at its natural width.
  rect.height = GRID_ROWS * grid.rowHeight + (GRID_ROWS - 1) * grid.rowGap;
  return rect;
}

void CoverGridHomeUi::drawTabs(UiScreen& screen, fui::Rect rect) {
  static constexpr const uint8_t* ICONS[] = {FolderIcon, LibraryIcon, BlocksIcon, TransferIcon, Settings2Icon};
  int count = 0;
  for (int i = 0; i < 5; ++i) {
    if (i == 2 && !hasOpds) continue;
    auto& tab = tabItems[count];
    tab.value = books->size() + count;
    tab.selected = selected == tab.value;
    tab.label = nullptr;
    ++count;
  }
  tabs.tabs = tabItems.data();
  tabs.count = count;
  tabs.layout = fui::TabBarLayout::SpaceBetween;
  tabs.action = SELECT;
  tabs.inputMask = fui::InputTouch;
  tabs.iconSize = 32;
  tabs.iconPainterUserData = this;
  tabs.iconPainter = [](fui::DrawTarget&, fui::Rect iconRect, const fui::TabItem& tab, uint8_t, void* user) {
    const auto& self = *static_cast<CoverGridHomeUi*>(user);
    const int index = tab.value - static_cast<int>(self.books->size());
    const int icon = !self.hasOpds && index >= 2 ? index + 1 : index;
    self.renderer.drawIcon(ICONS[icon], iconRect.x, iconRect.y, iconRect.width);
    return true;
  };
  // No pill fill; the underline marks the selected tab.
  tabs.tabStyles.explicitlySet = true;
  tabs.selectedUnderline = 2;
  tabs.distributedSlotWidth = 0;
  fui::tabBar(screen.frame(), rect, tabs);
}

bool CoverGridHomeUi::paintFramedCover(fui::DrawTarget& target, fui::Rect rect, size_t index) {
  constexpr int16_t SHADOW_OFFSET = 2;
  const auto ink = fui::Paint::solid(fui::Color::Black);
  target.fill(fui::Rect{rect.right(), static_cast<int16_t>(rect.y + SHADOW_OFFSET), SHADOW_OFFSET, rect.height}, ink);
  target.fill(fui::Rect{static_cast<int16_t>(rect.x + SHADOW_OFFSET), rect.bottom(), rect.width, SHADOW_OFFSET}, ink);
  // The false spine draws inside the cover paint (HomeCoverCache), glued to
  // the art's left edge, so it stays aligned whatever each cover's margin is.
  const bool drawn = index < coverPaths.size() && coverCache.paint(rect, index, coverPaths[index]);
  return drawn;
}
