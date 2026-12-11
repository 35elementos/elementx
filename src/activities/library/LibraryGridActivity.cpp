#include "LibraryGridActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <JpegToBmpConverter.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <PngToBmpConverter.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/ActivityResult.h"
#include "activities/home/FileBrowserActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/elementx/ExUi.h"
#include "fontIds.h"
#include "util/BookProgress.h"

using ex::Box;

namespace {
constexpr int CARD_W = 210, CARD_X[2] = {22, 248}, ROW_GAP = 14, PAD = 12;
// Compact 2x2 page: cover 2:3 on the left, progress column on the right (bottom-aligned with the cover),
// title + author anchored to the card's bottom edge.
constexpr int COVER_W = 104, COVER_H = 156, COVER_Y = 12;
constexpr int INNER_W = CARD_W - 2 * PAD;  // text width inside a card
constexpr int CARD_H = 234;                // fixed card height: two rows + gap always fit above the pager
constexpr int ROWS_PER_PAGE = 2;           // 2 columns x 2 rows = 4 books per page
constexpr int HEADER_H = 27;               // collection header row
constexpr int THUMB_W = 186;  // thumbnail request width (cache stays compatible with earlier builds)
constexpr int THUMB_H = 310;  // thumbnail request height; 186 wide, cropped to the 3:4 slot (object-fit: cover)
constexpr int CACHE_MAX = 12;
constexpr int SCROLL_TOP = 60;  // content top on pages after the first (no header)
// Content never passes this line; the 56 px pager row (644..700) sits between it and the 80 px dock (top 701).
constexpr int kPageBottom = 640;
constexpr int kPagerTop = 644, kPagerH = 56;
// Filter / sort chips: 56 px pitch (touch target >= 52), 3 + 3 around the centre hairline.
int ctrlCx(int i) { return i < 3 ? 92 + i * 56 : 276 + (i - 3) * 56; }

bool isPt() {
  const auto l = I18n::getInstance().getLanguage();
  return l == Language::PT || l == Language::P2;
}

// Latin-1 aware uppercase for UTF-8 labels.
std::string upperUtf8(const std::string& s) {
  std::string o;
  for (size_t i = 0; i < s.size(); ++i) {
    const unsigned char c = s[i];
    if (c >= 'a' && c <= 'z') {
      o += static_cast<char>(c - 32);
    } else if (c == 0xC3 && i + 1 < s.size()) {
      const unsigned char d = s[i + 1];
      o += static_cast<char>(c);
      o += static_cast<char>((d >= 0xA0 && d <= 0xBE && d != 0xB7) ? d - 0x20 : d);
      ++i;
    } else {
      o += static_cast<char>(c);
    }
  }
  return o;
}

std::string lowerAscii(const std::string& s) {
  std::string o = s;
  for (auto& c : o)
    if (c >= 'A' && c <= 'Z') c += 32;
  return o;
}

// Case-insensitive (ASCII; UTF-8 bytes compare as-is) substring test; `q` already lowercase.
bool contains(const std::string& hay, const std::string& q) {
  return q.empty() || lowerAscii(hay).find(q) != std::string::npos;
}

// Greedy word wrap into at most two lines (second ellipsised). Returns the line count.
int wrapTitle(const GfxRenderer& r, const std::string& t, int w1, int w2, std::string out[2]) {
  if (r.getTextWidth(ex::F_14_SB, t.c_str()) <= w1) {
    out[0] = t;
    return 1;
  }
  size_t cut = 0, pos = 0;
  while ((pos = t.find(' ', pos)) != std::string::npos) {
    if (r.getTextWidth(ex::F_14_SB, t.substr(0, pos).c_str()) > w1) break;
    cut = pos;
    ++pos;
  }
  if (cut == 0) {  // one long word: hard split by width
    out[0] = r.truncatedText(ex::F_14_SB, t.c_str(), w1, EpdFontFamily::REGULAR);
    return 1;
  }
  out[0] = t.substr(0, cut);
  out[1] = ex::fit(r, ex::F_14_SB, t.substr(cut + 1).c_str(), w2);
  return 2;
}

// Offsets relative to the card top. The title slot is always two lines tall so every card is CARD_H high.
struct Lay {
  int title0, authorCy, btnCy, h;
};
constexpr int LINE_H = 18;
Lay layoutFor(int lines, bool) {
  Lay l{};
  l.authorCy = CARD_H - 15;  // last line sits just above the card's bottom edge
  l.title0 = l.authorCy - LINE_H * lines;
  l.btnCy = COVER_Y + 14;  // "+ Capa" sits at the top of the right-hand column
  l.h = CARD_H;
  return l;
}

// Scale the thumbnail to fill the slot (object-fit: cover): the whole cover shows, cropped only on the axis whose
// aspect differs. drawBitmap1Bit scales down to the smaller of the two bounds, so pass the scaled size as both.
bool drawThumbFill(const GfxRenderer& r, const Bitmap& bmp, const Box& slot) {
  const int bw = bmp.getWidth(), bh = bmp.getHeight();
  if (bw <= 0 || bh <= 0) return false;
  const float s = std::min(1.0f, std::max(static_cast<float>(slot.w) / bw, static_cast<float>(slot.h) / bh));
  const int w = std::max(1, static_cast<int>(bw * s + 0.5f)), h = std::max(1, static_cast<int>(bh * s + 0.5f));
  const auto clip = r.getClipRect();
  const int left = std::max(slot.x, clip[0]), top = std::max(slot.y, clip[1]);
  r.setClipRect(left, top, std::max(0, std::min(slot.x + slot.w, clip[0] + clip[2]) - left),
                std::max(0, std::min(slot.y + slot.h, clip[1] + clip[3]) - top));
  const bool drawn = r.drawBitmap(bmp, slot.x + (slot.w - w) / 2, slot.y + (slot.h - h) / 2, w, h);
  r.setClipRect(clip[0], clip[1], clip[2], clip[3]);
  return drawn;
}
}  // namespace

void LibraryGridActivity::onEnter() {
  RenderLock lock(*this);
  Activity::onEnter();
  if (RECENT_BOOKS.pruneMissing()) RECENT_BOOKS.saveToFile();
  const bool readMetadata = SETTINGS.libraryUseMetadata != 0;
  if (library::isLibraryIndexDirty() || !index.open(library::libraryIndexPath()) ||
      index.header().metadataEnabled != readMetadata) {
    index.close();
    GUI.drawPopup(renderer, tr(STR_LIBRARY_REBUILDING));
    library::BuildStats stats;
    library::buildLibraryIndex("/", stats, readMetadata);
    if (!index.open(library::libraryIndexPath())) LOG_ERR("LIB", "cannot open library index");
  }
  total = index.isOpen() ? index.bookCount() : 0;
  lockConfirm = mappedInput.isPressed(MappedInputManager::Button::Confirm);
  dirty = true;
  requestUpdate(true);
}

void LibraryGridActivity::onExit() {
  index.close();
  Activity::onExit();
}

std::string LibraryGridActivity::groupName(const std::string& path, bool pt) const {
  const size_t last = path.rfind('/');
  if (last == std::string::npos || last == 0) return pt ? "Sem coleção" : "No collection";
  const size_t prev = path.rfind('/', last - 1);
  const std::string n = path.substr(prev == std::string::npos ? 0 : prev + 1,
                                    last - (prev == std::string::npos ? 0 : prev + 1));
  return n.empty() ? (pt ? "Sem coleção" : "No collection") : n;
}

// Pages: at most ROWS_PER_PAGE card rows; a group header never ends a page alone. Page 0 loses the
// header/filter strip (and the search field when open), so it uses the worst-case capacity.
void LibraryGridActivity::buildAnchors() {
  anchors.clear();
  const int cap0 = kPageBottom - 157 - searchShift(), capN = kPageBottom - SCROLL_TOP;
  int used = 0, nrows = 0, cap = cap0;
  for (size_t r = 0; r < rows.size(); ++r) {
    const int need = rows[r].header ? HEADER_H + CARD_H : CARD_H + (nrows > 0 ? ROW_GAP : 0);
    const bool full = !rows[r].header && nrows >= ROWS_PER_PAGE;
    if (r > 0 && (full || used + need > cap)) {
      anchors.push_back(static_cast<uint16_t>(r));
      used = 0;
      nrows = 0;
      cap = capN;
    } else if (r == 0) {
      anchors.push_back(0);
    }
    if (rows[r].header) {
      used += HEADER_H;
    } else {
      used += CARD_H + (nrows > 0 ? ROW_GAP : 0);
      ++nrows;
    }
  }
}

void LibraryGridActivity::rebuild() {
  entries.clear();
  rows.clear();
  anchors.clear();
  groups.clear();
  cache.clear();
  anchor = 0;
  sel = 0;
  if (!index.isOpen()) return;
  const bool pt = isPt();
  const auto order = sort == S_RECENT ? library::SortOrder::RecentDesc
                                      : (sort == S_TITLE ? library::SortOrder::TitleAsc : library::SortOrder::AuthorAsc);
  const std::string q = lowerAscii(query);
  const bool need = filter != F_ALL || !q.empty();
  if (need && total > 40) GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  library::ClixRecord rec{};
  std::string path, title, author;
  for (int row = 0; row < total; ++row) {
    const uint16_t ord = index.ordinalForRow(order, static_cast<uint16_t>(row));
    if (ord == 0xFFFF) continue;
    uint16_t group = 0;
    if (need || filter == F_COLLECTIONS) {
      if (!index.readRecord(ord, rec) || !index.readPath(rec, path)) continue;
      if (!q.empty()) {
        if (!index.readTitle(rec, title) || title.empty()) index.readName(rec, title);
        index.readAuthor(rec, author);
        if (!contains(title, q) && !contains(author, q)) continue;
      }
      if (filter == F_READING) {
        const int pct = loadBookProgress(path);
        if (pct <= 0 || pct >= 100) continue;
      }
      if (filter == F_COLLECTIONS) {
        const std::string g = groupName(path, pt);
        size_t gi = 0;
        while (gi < groups.size() && groups[gi] != g) ++gi;
        if (gi == groups.size()) groups.push_back(g);
        group = static_cast<uint16_t>(gi);
      }
    }
    entries.push_back({ord, group});
  }
  if (filter == F_COLLECTIONS) {
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.group < b.group; });
  }
  // Rows: collections get a header row per group; cards are 2 per row.
  size_t i = 0;
  while (i < entries.size()) {
    if (filter == F_COLLECTIONS && (i == 0 || entries[i].group != entries[i - 1].group)) {
      rows.push_back({entries[i].group, 0, true});
    }
    uint8_t n = 1;
    if (i + 1 < entries.size() && entries[i + 1].group == entries[i].group) n = 2;
    rows.push_back({static_cast<uint16_t>(i), n, false});
    i += n;
  }
  buildAnchors();
}

void LibraryGridActivity::loadThumb(Cell& cell) {
  cell.thumbPath.clear();
  cell.hasCover = false;
  std::string tmpl;
  bool generated = false;
  if (FsHelpers::hasReflowableBookExtension(cell.path)) {
    auto epub = makeUniqueNoThrow<Epub>(cell.path, "/.crosspoint");
    if (!epub) return;
    tmpl = epub->getThumbBmpPath();
    cell.thumbPath = UITheme::getCoverThumbPath(tmpl, THUMB_H);
    if (!Storage.exists(cell.thumbPath.c_str())) generated = epub->generateThumbBmpFromSource(THUMB_H);
    else generated = true;
  } else if (FsHelpers::hasXtcExtension(cell.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(cell.path, "/.crosspoint");
    if (!xtc) return;
    tmpl = xtc->getThumbBmpPath();
    cell.thumbPath = UITheme::getCoverThumbPath(tmpl, THUMB_H);
    if (!Storage.exists(cell.thumbPath.c_str())) generated = xtc->load() && xtc->generateThumbBmp(THUMB_H);
    else generated = true;
  } else {
    return;
  }
  if (!generated) return;
  HalFile f;
  if (Storage.openFileForRead("LIB", cell.thumbPath, f)) {
    Bitmap bmp(f);
    cell.hasCover = bmp.parseHeaders() == BmpReaderError::Ok && bmp.getWidth() > 0 && bmp.getHeight() > 0;
    f.close();
  }
}

bool LibraryGridActivity::loadCell(int entry, Cell& out) {
  out = Cell{};
  if (entry < 0 || entry >= static_cast<int>(entries.size())) return false;
  library::ClixRecord rec{};
  if (!index.readRecord(entries[entry].ordinal, rec) || !index.readPath(rec, out.path)) return false;
  if (!index.readTitle(rec, out.title) || out.title.empty()) {
    if (!index.readName(rec, out.title)) out.title = out.path;
  }
  index.readAuthor(rec, out.author);
  out.entry = entry;
  out.pct = loadBookProgress(out.path);
  loadThumb(out);
  return true;
}

const LibraryGridActivity::Cell* LibraryGridActivity::cellFor(int entry) {
  for (const auto& c : cache)
    if (c.entry == entry) return &c;
  if (static_cast<int>(cache.size()) >= CACHE_MAX) cache.erase(cache.begin());
  Cell c;
  if (!loadCell(entry, c)) return nullptr;
  cache.push_back(std::move(c));
  return &cache.back();
}

void LibraryGridActivity::drawCard(const Cell& c, Box b, bool pt, bool focus, int lines) {
  ex::card(renderer, b, 22, focus);
  const Lay l = layoutFor(lines, c.hasCover);
  const Box cover{b.x + PAD, b.y + COVER_Y, COVER_W, COVER_H};
  const bool current = !RECENT_BOOKS.getBooks().empty() && RECENT_BOOKS.getBooks().front().path == c.path;
  // The current book is marked by the dot before its title. No fill behind the cover: the thumbnail only inks its
  // dark pixels, so a black backing showed through every light pixel and the whole cover read as a black block.
  bool drawn = false;
  if (c.hasCover) {
    HalFile f;
    if (Storage.openFileForRead("LIB", c.thumbPath, f)) {
      Bitmap bmp(f);
      if (bmp.parseHeaders() == BmpReaderError::Ok) {
        drawn = drawThumbFill(renderer, bmp, cover);
      }
      f.close();
    }
    if (drawn) renderer.drawRect(cover.x, cover.y, cover.w, cover.h);
  }
  if (!drawn) {
    ex::roundBox(renderer, cover, 14, true, 1, 1);
    const int cx = cover.x + cover.w / 2, cy = cover.y + cover.h / 2;
    ex::iconCenter(renderer, ex::Ic::BookOpen, 24, cx, cy - 8);
    ex::textCY(renderer, ex::F_14_SB, cx, cy + 19, pt ? "SEM CAPA" : "NO COVER", ex::Align::Center);
  }
  // Title (current book: dot before the first line), author.
  const int tx = b.x + PAD;
  std::string t[2];
  const int dotIndent = current ? 14 : 0;
  const int n = wrapTitle(renderer, c.title, INNER_W - dotIndent, INNER_W, t);
  ex::textCY(renderer, ex::F_14_SB, tx + dotIndent, b.y + l.title0, t[0].c_str());
  if (current) ex::disc(renderer, tx + 4, b.y + l.title0, 8, true);
  if (n > 1) ex::textCY(renderer, ex::F_14_SB, tx, b.y + l.title0 + LINE_H, t[1].c_str());
  ex::textCY(renderer, ex::F_14_SB, tx, b.y + l.authorCy, ex::fit(renderer, ex::F_14_SB, c.author.c_str(), INNER_W).c_str());
  // Right-hand column next to the cover: "+ Capa" on top when there is no cover; big percentage, bar and status
  // caption at the bottom, level with the cover's lower edge.
  const int colX = cover.x + cover.w + 12, colW = b.x + b.w - PAD - colX, colB = cover.y + cover.h;
  const int pct = c.pct < 0 ? 0 : c.pct;
  char big[8];
  snprintf(big, sizeof(big), "%d%%", pct);
  ex::textCY(renderer, ex::F_20_SB, colX, colB - 52, big);
  ex::progress(renderer, Box{colX, colB - 32, colW, 5}, pct);
  char cap[24];
  if (pct >= 100) snprintf(cap, sizeof(cap), "%s", pt ? "Conclu\xC3\xAD" "do" : "Completed");
  else if (pct == 0) snprintf(cap, sizeof(cap), "%s", pt ? "Novo" : "New");
  else snprintf(cap, sizeof(cap), "%s", pt ? "lido" : "read");
  ex::textCY(renderer, ex::F_14_SB, colX, colB - 10, cap);
  if (!c.hasCover) ex::textCY(renderer, ex::F_14_SB, colX, b.y + l.btnCy, pt ? "+ Capa" : "+ Cover");
}

void LibraryGridActivity::render(RenderLock&&) {
  const bool pt = isPt();
  const bool page0 = anchor == 0 || anchors.empty();
  const int startRow = anchors.empty() ? 0 : anchors[std::min<int>(anchor, anchors.size() - 1)];

  // Prefetch visible cards before painting so a cover-generation popup does not land mid-frame.
  if (!rows.empty()) {
    int e0 = rows[startRow].header ? rows[std::min<size_t>(startRow + 1, rows.size() - 1)].first : rows[startRow].first;
    for (int i = e0; i < e0 + 4 && i < static_cast<int>(entries.size()); ++i) cellFor(i);
  }

  renderer.clearScreen();
  hits.clear();
  ex::statusBar(renderer);
  int y;
  if (page0) {
    ex::textCY(renderer, ex::F_28_SB, ex::X(20), 81, pt ? "Biblioteca" : tr(STR_LIBRARY));
    ex::iconCircle(renderer, 437, 81, ex::S(40), ex::Ic::Search, 20, searchOpen, ctrlFocus == 0 && focusShown);
    if (searchOpen) {
      const Box in{22, 114, 436, 38};
      ex::roundBox(renderer, in, 19, true, 1, 2);
      const std::string shown = query.empty() ? std::string(pt ? "Buscar por t\xC3\xADtulo ou autor" : "Search by title or author") : query;
      ex::textCY(renderer, ex::F_14_SB, in.x + 16, in.y + in.h / 2, ex::fit(renderer, ex::F_14_SB, shown.c_str(), in.w - 32).c_str());
    }
    const int cy = controlsCY();
    static constexpr ex::Ic kIc[6] = {ex::Ic::Grid, ex::Ic::BookOpen, ex::Ic::Folder, ex::Ic::Clock, ex::Ic::SortAZ, ex::Ic::User};
    for (int i = 0; i < 6; ++i) {
      const bool filt = i < 3;
      const int cx = ctrlCx(i);
      const bool active = filt ? i == filter : i - 3 == sort;
      if (ctrlFocus == i + 1 && focusShown) {
        renderer.fillRoundedRect(cx - 22, cy - 22, 44, 44, 22, Color::Black);
        renderer.fillRoundedRect(cx - 20, cy - 20, 40, 40, 20, Color::White);
      }
      if (i == 4) ex::textCY(renderer, ex::F_14_SB, cx, cy, "AZ", ex::Align::Center);  // prototype: letters only
      else ex::iconCenter(renderer, kIc[i], ex::kIconS, cx, cy);
      if (active) ex::disc(renderer, cx, cy + 20, 4, true);
    }
    renderer.fillRect(240, cy - 13, 1, 26, true);
    y = 157 + searchShift();
  } else {
    y = SCROLL_TOP;
  }

  if (rows.empty()) {
    const char* msg = (filter == F_READING && query.empty())
                          ? (pt ? "Nenhum livro em andamento. Toque em um livro em \xE2\x80\x9C" "Todos\xE2\x80\x9D para come\xC3\xA7" "ar."
                                : "No books in progress. Tap a book in \xE2\x80\x9C" "All\xE2\x80\x9D to start.")
                          : (pt ? "Nenhum livro encontrado." : "No books found.");
    // wrap to the content width
    std::string rest = msg;
    int cy = y + 32;
    while (!rest.empty()) {
      std::string line = rest;
      while (renderer.getTextWidth(ex::F_14_SB, line.c_str()) > 436 && line.find(' ') != std::string::npos) {
        line = line.substr(0, line.rfind(' '));
      }
      ex::textCY(renderer, ex::F_14_SB, 23, cy, line.c_str());
      cy += 15;
      rest = rest.size() > line.size() ? rest.substr(line.size() + 1) : "";
    }
    y = cy + 40;
  } else {
    bool firstRow = true;
    size_t r = startRow;
    const size_t endRow = anchor + 1 < static_cast<int>(anchors.size()) ? anchors[anchor + 1] : rows.size();
    for (; r < endRow; ++r) {
      const Row& row = rows[r];
      if (row.header) {
        if (firstRow && page0) y -= 7;
        const std::string g = upperUtf8(groups[row.first]);
        ex::textCY(renderer, ex::F_14_SB, 23, y + 13, ex::fit(renderer, ex::F_14_SB, g.c_str(), 430).c_str());
        y += 27;
        firstRow = false;
        continue;
      }
      firstRow = false;
      const Cell* cs[2] = {nullptr, nullptr};
      std::string tt[2][2];
      int lines[2] = {1, 1};
      int h = 0;
      for (int k = 0; k < row.count; ++k) {
        cs[k] = cellFor(row.first + k);
        if (!cs[k]) continue;
        const bool cur = !RECENT_BOOKS.getBooks().empty() && RECENT_BOOKS.getBooks().front().path == cs[k]->path;
        lines[k] = wrapTitle(renderer, cs[k]->title, INNER_W - (cur ? 14 : 0), INNER_W, tt[k]);
        h = std::max(h, layoutFor(lines[k], cs[k]->hasCover).h);
      }
      for (int k = 0; k < row.count; ++k) {
        if (!cs[k]) continue;
        const Box b{CARD_X[k], y, CARD_W, h};
        drawCard(*cs[k], b, pt, focusShown && ctrlFocus < 0 && sel == row.first + k, lines[k]);
        const Lay l = layoutFor(lines[k], cs[k]->hasCover);
        hits.push_back({b, Box{b.x + PAD, b.y + COVER_Y, COVER_W, COVER_H},
                        cs[k]->hasCover ? Box{0, 0, 0, 0}
                                        : Box{b.x + PAD + COVER_W + 4, b.y + l.btnCy - 16, CARD_W - 2 * PAD - COVER_W - 4, 32},
                        row.first + k});
      }
      y += h + ROW_GAP;
    }
    if (r >= rows.size()) y += 0;  // y already includes the trailing gap
  }
  // Footer note (shown once the last row is on screen, and on empty states).
  if (rows.empty() || (y + 8 + 30 <= kPageBottom && !hits.empty() &&
                       hits.back().entry + 1 >= static_cast<int>(entries.size()))) {
    char note[160];
    if (pt) {
      snprintf(note, sizeof(note), "%d %s \xC2\xB7 toque na capa para abrir \xC2\xB7 segure a capa para adicionar ou trocar a capa", total,
               total == 1 ? "livro" : "livros");
    } else {
      snprintf(note, sizeof(note), "%d %s \xC2\xB7 tap a cover to open \xC2\xB7 hold a cover to add or change it", total,
               total == 1 ? "book" : "books");
    }
    std::string rest = note;
    int cy = rows.empty() ? y - 40 + 55 : y + 8;
    while (!rest.empty()) {
      std::string line = rest;
      while (renderer.getTextWidth(ex::F_14_SB, line.c_str()) > 420 && line.find(' ') != std::string::npos) {
        line = line.substr(0, line.rfind(' '));
      }
      ex::textCY(renderer, ex::F_14_SB, 240, cy, line.c_str(), ex::Align::Center);
      cy += 15;
      rest = rest.size() > line.size() ? rest.substr(line.size() + 1) : "";
    }
  }
  drawPager();
  ex::dock(renderer, ex::DOCK_LIBRARY, -1);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// "<  x/y  >" between the last card and the dock: whole-page paging, no scrolling.
void LibraryGridActivity::drawPager() {
  const int pages = static_cast<int>(anchors.size());
  prevBox = nextBox = Box{0, 0, 0, 0};
  if (pages <= 1) return;
  const int cy = kPagerTop + kPagerH / 2;
  char t[16];
  snprintf(t, sizeof(t), "%d/%d", std::min(anchor, pages - 1) + 1, pages);
  ex::textCY(renderer, ex::F_17_SB, 240, cy, t, ex::Align::Center);
  if (anchor > 0) {
    ex::iconCenter(renderer, ex::Ic::ChevronLeft, ex::kIconM, 240 - 64, cy);
    prevBox = Box{240 - 104, kPagerTop, 80, kPagerH};
  }
  if (anchor < pages - 1) {
    ex::iconCenter(renderer, ex::Ic::ChevronRight, ex::kIconM, 240 + 64, cy);
    nextBox = Box{240 + 24, kPagerTop, 80, kPagerH};
  }
}

void LibraryGridActivity::scrollTo(int a) {
  anchor = std::clamp(a, 0, std::max(0, static_cast<int>(anchors.size()) - 1));
  // Selection follows the page: first card of the new page.
  if (!anchors.empty() && anchors[anchor] < rows.size()) {
    size_t r = anchors[anchor];
    if (rows[r].header && r + 1 < rows.size()) ++r;
    if (!rows[r].header) sel = rows[r].first;
  }
  requestUpdate();
}

int LibraryGridActivity::anchorOfRow(int row) const {
  int a = 0;
  for (size_t i = 0; i < anchors.size(); ++i)
    if (anchors[i] <= row) a = static_cast<int>(i);
  return a;
}

void LibraryGridActivity::setFilter(int f) {
  filter = f;
  dirty = true;
  requestUpdate();
}
void LibraryGridActivity::setSort(int s) {
  sort = s;
  dirty = true;
  requestUpdate();
}

void LibraryGridActivity::openSearch() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_LIBRARY_SEARCH), query, 48,
                                                           InputType::Text);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) return;
    query = std::get<KeyboardResult>(result.data).text;
    dirty = true;
    requestUpdate();
  });
}

void LibraryGridActivity::openManage() {
  index.close();
  activityManager.goToLibraryList();
}

void LibraryGridActivity::openCoverPicker(const Cell& c) {
  const std::string path = c.path, thumb = c.thumbPath, title = c.title;
  if (thumb.empty()) return;  // formats without a cover cache (e.g. txt)
  startActivityForResult(
      std::make_unique<FileBrowserActivity>(renderer, mappedInput, "/", FileBrowserActivity::Mode::PickImage),
      [this, thumb, title](const ActivityResult& result) {
        if (result.isCancelled) return;
        const auto* p = std::get_if<FilePathResult>(&result.data);
        if (!p) return;
        const size_t slash = thumb.rfind('/');
        if (slash != std::string::npos) Storage.ensureDirectoryExists(thumb.substr(0, slash).c_str());
        HalFile in, out;
        bool ok = false;
        if (Storage.openFileForRead("LIB", p->path, in) && Storage.openFileForWrite("LIB", thumb, out)) {
          ok = FsHelpers::hasPngExtension(p->path)
                   ? PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(in, out, THUMB_W, THUMB_H)
                   : JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(in, out, THUMB_W, THUMB_H);
        }
        in.close();
        out.close();
        if (!ok) Storage.remove(thumb.c_str());
        cache.clear();
        const std::string msg = ok ? (isPt() ? "Capa adicionada a \xE2\x80\x9C" : "Cover added to \xE2\x80\x9C") + title + "\xE2\x80\x9D"
                                   : std::string(isPt() ? "N\xC3\xA3o foi poss\xC3\xADvel usar a imagem" : "Could not use that image");
        GUI.drawPopup(renderer, msg.c_str());
        requestUpdate();
      });
}

void LibraryGridActivity::activateCtrl(int id) {
  if (id == 0) {
    searchOpen = !searchOpen;
    buildAnchors();
    anchor = std::min(anchor, std::max(0, static_cast<int>(anchors.size()) - 1));
    if (searchOpen) openSearch();
    requestUpdate();
  } else if (id <= 3) {
    setFilter(id - 1);
  } else {
    setSort(id - 4);
  }
}

int LibraryGridActivity::ctrlAt(int x, int y) const {
  if (x >= 409 && y >= 53 && y < 109) return 0;  // search button: 56 px square target
  const int cy = controlsCY();
  if (std::abs(y - cy) > 28) return -1;
  for (int i = 0; i < 6; ++i) {
    if (std::abs(x - ctrlCx(i)) <= 28) return i + 1;
  }
  return -1;
}

// True when the button navigated away (its new screen replaces the pressed frame).
bool LibraryGridActivity::dockAction(int index_) {
  switch (index_) {
    case ex::DOCK_HOME: this->index.close(); onGoHome(); return true;
    case ex::DOCK_READING:
      if (!RECENT_BOOKS.getBooks().empty()) {
        const std::string path = RECENT_BOOKS.getBooks().front().path;
        this->index.close();
        onSelectBook(path);
        return true;
      }
      return false;
    case ex::DOCK_TOOLS: this->index.close(); activityManager.goToTools(); return true;
    case ex::DOCK_SETTINGS: this->index.close(); activityManager.goToSettings(); return true;
    default: return false;
  }
}

bool LibraryGridActivity::pressResolve(int x, int y, Box& b, int& rad) const {
  if (ex::dockPress(x, y, b, rad)) return true;
  if (prevBox.w > 0 && prevBox.contains(x, y)) { b = prevBox; rad = prevBox.h / 2; return true; }
  if (nextBox.w > 0 && nextBox.contains(x, y)) { b = nextBox; rad = nextBox.h / 2; return true; }
  if (anchor == 0 || anchors.empty()) {
    const int c = ctrlAt(x, y);
    if (c == 0) { b = Box{409, 53, 56, 56}; rad = 28; return true; }
    if (c > 0) { b = Box{ctrlCx(c - 1) - 28, controlsCY() - 26, 56, 52}; rad = 26; return true; }
    if (searchOpen && Box{22, 114, 436, 38}.contains(x, y)) { b = Box{22, 114, 436, 38}; rad = 19; return true; }
  }
  for (const auto& h : hits)
    if (h.btn.w > 0 && h.btn.contains(x, y)) { b = h.btn; rad = 14; return true; }
  return false;
}

void LibraryGridActivity::handleTap(int x, int y) {
  const bool flashed = press_.release();  // the action's repaint replaces the pressed frame
  const Box d = ex::dockBox();
  if (y >= d.y - 4 && y < d.y + d.h + 4) {
    // Same hit zones as the pressed frame (ex::dockPress); a button that does not navigate repaints it away.
    const int i = ex::dockIndexAt(x, y);
    if (!(i >= 0 && dockAction(i)) && flashed) requestUpdate();
    return;
  }
  if (prevBox.w > 0 && prevBox.contains(x, y)) return scrollTo(anchor - 1);
  if (nextBox.w > 0 && nextBox.contains(x, y)) return scrollTo(anchor + 1);
  const bool page0 = anchor == 0 || anchors.empty();
  if (page0) {
    const int c = ctrlAt(x, y);
    if (c >= 0) {
      activateCtrl(c);
      return;
    }
    if (searchOpen && Box{22, 114, 436, 38}.contains(x, y)) {
      openSearch();
      return;
    }
  }
  for (const auto& h : hits) {
    if (!h.card.contains(x, y)) continue;
    if (h.btn.w > 0 && h.btn.contains(x, y)) {
      if (const Cell* c = cellFor(h.entry)) openCoverPicker(*c);
      return;
    }
    if (const Cell* c = cellFor(h.entry)) {
      const std::string path = c->path;
      index.close();
      onSelectBook(path);
    }
    return;
  }
}

void LibraryGridActivity::handleLong(int x, int y) {
  for (const auto& h : hits) {
    if (!h.card.contains(x, y)) continue;
    if (h.cover.contains(x, y)) {
      if (const Cell* c = cellFor(h.entry)) openCoverPicker(*c);
    } else {
      openManage();  // hold on card text -> Gerenciar
    }
    return;
  }
  if (y < 110 && x < 380 && (anchor == 0 || anchors.empty())) openManage();  // hold the title -> Gerenciar
}

void LibraryGridActivity::loop() {
  if (dirty) {
    RenderLock lock(*this);
    rebuild();
    dirty = false;
    requestUpdate();
    return;
  }
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back)) {
    index.close();
    onGoHome();
    return;
  }
  if (mappedInput.wasLongPressed(B::Confirm, 700)) {
    lockConfirm = true;
    openManage();
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    if (lockConfirm) {
      lockConfirm = false;
    } else if (ctrlFocus >= 0) {
      Box pb{0, 0, 0, 0};
      int prad = 26;
      if (ctrlFocus == 0) pb = Box{409, 53, 56, 56}, prad = 28;
      else pb = Box{ctrlCx(ctrlFocus - 1) - 28, controlsCY() - 26, 56, 52};
      ex::pressFlash(renderer, pb, prad);
      activateCtrl(ctrlFocus);
    } else if (const Cell* c = cellFor(sel)) {
      const std::string path = c->path;
      index.close();
      onSelectBook(path);
    }
    return;
  }
  int tx = 0, ty = 0;
  int hx = 0, hy = 0;
  const bool held = mappedInput.isScreenTouchHeld(hx, hy);
  press_.update(renderer, held, hx, hy, [&](int x, int y, Box& b, int& rad) { return pressResolve(x, y, b, rad); });
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    press_.release();
    handleLong(tx, ty);
    return;
  }
  if (mappedInput.wasScreenTapped(tx, ty)) {
    handleTap(tx, ty);
    return;
  }
  if (!held && press_.release()) requestUpdate();
  if (mappedInput.wasReleased(B::PageForward)) {
    scrollTo(anchor + 1);
    return;
  }
  if (mappedInput.wasReleased(B::PageBack)) {
    scrollTo(anchor - 1);
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) {
    scrollTo(anchor + 1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) {
    scrollTo(anchor - 1);
    return;
  }
  // Keys. Controls strip (focus 0..6) above the cards; Left/Right/Up/Down move a card selection.
  const int n = static_cast<int>(entries.size());
  auto moveSel = [&](int to) {
    focusShown = true;
    sel = std::clamp(to, 0, std::max(0, n - 1));
    for (size_t r = 0; r < rows.size(); ++r) {
      if (!rows[r].header && sel >= rows[r].first && sel < rows[r].first + rows[r].count) {
        anchor = anchorOfRow(static_cast<int>(r));
        break;
      }
    }
    requestUpdate();
  };
  const bool right = mappedInput.wasReleased(B::Right), left = mappedInput.wasReleased(B::Left);
  const bool down = mappedInput.wasReleased(B::Down), up = mappedInput.wasReleased(B::Up);
  if (!(right || left || down || up)) return;
  if (ctrlFocus >= 0) {
    focusShown = true;
    if (right) ctrlFocus = (ctrlFocus + 1) % 7;
    if (left) ctrlFocus = (ctrlFocus + 6) % 7;
    if (down) {
      ctrlFocus = -1;
      if (n > 0) moveSel(0);
    }
    requestUpdate();
    return;
  }
  if (n == 0) {
    ctrlFocus = 1 + filter;
    focusShown = true;
    requestUpdate();
    return;
  }
  if (right) moveSel(sel + 1);
  else if (left) moveSel(sel - 1);
  else if (down) moveSel(sel + 2);
  else if (up) {
    if (sel < 2 || (filter == F_COLLECTIONS && anchor == 0 && sel < 2)) {
      anchor = 0;
      ctrlFocus = 1 + filter;
      focusShown = true;
      requestUpdate();
    } else {
      moveSel(sel - 2);
    }
  }
}
