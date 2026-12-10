#include "LibraryGridActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int HEADER_H = 44;
constexpr int PAD = 14;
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
  pageDirty = true;
  requestUpdate(true);
}

void LibraryGridActivity::onExit() {
  index.close();
  Activity::onExit();
}

void LibraryGridActivity::metricsFor(int& coverH, int& coverW) const {
  const Rect area = UITheme::getInstance().getScreenSafeArea(const_cast<GfxRenderer&>(renderer), true);
  const int cellW = area.width / 2;
  const int cellH = (area.height - HEADER_H) / 2;
  const int textH = renderer.getLineHeight(NOTOSANS_14_FONT_ID) + renderer.getLineHeight(NOTOSANS_12_FONT_ID) + 8;
  coverH = std::max(40, cellH - textH - 2 * PAD);
  coverW = std::min(coverH * 2 / 3, cellW - 2 * PAD);
  coverH = std::min(coverH, coverW * 3 / 2);
}

void LibraryGridActivity::loadCover(Cell& cell, const int height) {
  if (FsHelpers::hasReflowableBookExtension(cell.path)) {
    auto epub = makeUniqueNoThrow<Epub>(cell.path, "/.crosspoint");
    if (!epub) return;
    cell.coverBmpPath = epub->getThumbBmpPath();
    if (Storage.exists(UITheme::getCoverThumbPath(cell.coverBmpPath, height).c_str())) return;
    if (epub->generateThumbBmpFromSource(height)) return;
  } else if (FsHelpers::hasXtcExtension(cell.path)) {
    auto xtc = makeUniqueNoThrow<Xtc>(cell.path, "/.crosspoint");
    if (!xtc) return;
    cell.coverBmpPath = xtc->getThumbBmpPath();
    if (Storage.exists(UITheme::getCoverThumbPath(cell.coverBmpPath, height).c_str())) return;
    if (xtc->load() && xtc->generateThumbBmp(height)) return;
  }
  cell.coverBmpPath.clear();
}

void LibraryGridActivity::loadPage() {
  int coverH, coverW;
  metricsFor(coverH, coverW);
  library::ClixRecord record{};
  bool popup = false;
  for (int i = 0; i < PER_PAGE; ++i) {
    Cell& c = cells[i];
    c = Cell{};
    const int row = page * PER_PAGE + i;
    if (row >= total || !index.isOpen()) continue;
    const uint16_t ord = index.ordinalForRow(library::SortOrder::RecentDesc, static_cast<uint16_t>(row));
    if (ord == 0xFFFF || !index.readRecord(ord, record) || !index.readPath(record, c.path)) continue;
    if (!index.readTitle(record, c.title) && !index.readName(record, c.title)) c.title = c.path;
    index.readAuthor(record, c.author);
    c.valid = true;
    if (!popup) {
      popup = true;
      GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    }
    loadCover(c, coverH);
  }
  pageDirty = false;
}

void LibraryGridActivity::loop() {
  if (pageDirty) {
    RenderLock lock(*this);
    loadPage();
    requestUpdate();
    return;
  }
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back)) {
    onGoHome();
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    if (lockConfirm) {
      lockConfirm = false;
    } else if (cells[sel].valid) {
      const std::string path = cells[sel].path;
      index.close();
      onSelectBook(path);
    }
    return;
  }
  const int pages = pageCount();
  auto gotoPage = [&](int p, int s) {
    page = (p + pages) % pages;
    sel = s;
    pageDirty = true;
  };
  if (mappedInput.wasReleased(B::Right)) {
    gotoPage(page + 1, 0);
  } else if (mappedInput.wasReleased(B::Left)) {
    gotoPage(page - 1, 0);
  } else if (mappedInput.wasReleased(B::Down)) {
    if (sel + 1 < PER_PAGE && cells[sel + 1].valid) {
      ++sel;
      requestUpdate();
    } else {
      gotoPage(page + 1, 0);
    }
  } else if (mappedInput.wasReleased(B::Up)) {
    if (sel > 0) {
      --sel;
      requestUpdate();
    } else {
      gotoPage(page - 1, PER_PAGE - 1);
    }
  }
}

void LibraryGridActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect area = UITheme::getInstance().getScreenSafeArea(renderer, true);
  const int cellW = area.width / 2;
  const int cellH = (area.height - HEADER_H) / 2;
  int coverH, coverW;
  metricsFor(coverH, coverW);

  // Header: title left, page counter right.
  renderer.drawText(NOTOSANS_14_FONT_ID, area.x + PAD, area.y + 8, tr(STR_LIBRARY), true, EpdFontFamily::BOLD);
  char pg[20];
  snprintf(pg, sizeof(pg), "%d / %d", page + 1, pageCount());
  renderer.drawText(NOTOSANS_12_FONT_ID, area.x + area.width - PAD - renderer.getTextWidth(NOTOSANS_12_FONT_ID, pg),
                    area.y + 10, pg);
  renderer.fillRect(area.x + PAD, area.y + HEADER_H - 6, area.width - 2 * PAD, 1);

  for (int i = 0; i < PER_PAGE; ++i) {
    const Cell& c = cells[i];
    if (!c.valid) continue;
    const int cx = area.x + (i % 2) * cellW;
    const int cy = area.y + HEADER_H + (i / 2) * cellH;
    const int cvx = cx + (cellW - coverW) / 2;
    const int cvy = cy + PAD;
    const Rect slot{cvx, cvy, coverW, coverH};
    bool drawn = false;
    if (!c.coverBmpPath.empty()) {
      HalFile f;
      if (Storage.openFileForRead("LIB", UITheme::getCoverThumbPath(c.coverBmpPath, coverH), f)) {
        Bitmap bmp(f);
        if (bmp.parseHeaders() == BmpReaderError::Ok && bmp.getWidth() > 0 && bmp.getHeight() > 0) {
          drawn = GUI.drawCoverThumbFill(renderer, bmp, slot, 0);
        }
        f.close();
      }
    }
    if (!drawn) {
      // Framed title block fallback.
      GUI.drawCoverPlaceholder(renderer, slot);
      const std::string t = renderer.truncatedText(NOTOSANS_12_FONT_ID, c.title.c_str(), coverW - 12);
      renderer.drawText(NOTOSANS_12_FONT_ID, cvx + 6, cvy + coverH / 2 - 8, t.c_str());
    }
    renderer.drawRect(cvx, cvy, coverW, coverH);
    if (i == sel) renderer.drawRect(cvx - 5, cvy - 5, coverW + 10, coverH + 10, 3, true);

    int ty = cvy + coverH + 10;
    const int maxW = cellW - 2 * PAD;
    const std::string title = renderer.truncatedText(NOTOSANS_14_FONT_ID, c.title.c_str(), maxW);
    renderer.drawText(NOTOSANS_14_FONT_ID, cx + (cellW - renderer.getTextWidth(NOTOSANS_14_FONT_ID, title.c_str())) / 2,
                      ty, title.c_str());
    ty += renderer.getLineHeight(NOTOSANS_14_FONT_ID);
    if (!c.author.empty()) {
      const std::string au = renderer.truncatedText(NOTOSANS_12_FONT_ID, c.author.c_str(), maxW);
      renderer.drawText(NOTOSANS_12_FONT_ID, cx + (cellW - renderer.getTextWidth(NOTOSANS_12_FONT_ID, au.c_str())) / 2,
                        ty, au.c_str());
    }
  }
  if (total == 0) {
    renderer.drawCenteredText(NOTOSANS_14_FONT_ID, area.y + area.height / 2, tr(STR_LIBRARY));
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_PREV_PAGE), tr(STR_NEXT_PAGE));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
