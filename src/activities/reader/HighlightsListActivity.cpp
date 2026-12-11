#include "HighlightsListActivity.h"

#include <GfxRenderer.h>
#include <HalMemory.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>

#include "ClippingStore.h"
#include "DictionaryDefinitionActivity.h"
#include "MappedInputManager.h"
#include "clippings/ClippingPreview.h"
#include "components/UITheme.h"
#include "components/elementx/ExFonts.h"
#include "components/elementx/ExUi.h"
#include "activities/ActivityManager.h"
#include "ProgressFile.h"
#include <Epub.h>
#include <HalStorage.h>

namespace {

constexpr int ENTER_ACTIONS_MODE_MS = 700;
// The scan loads one book store at a time (index blocks only); refuse it
// rather than aborting on a fragmented heap.
constexpr uint32_t kMinFreeHeapBytes = 64 * 1024;

std::string capForDisplay(const std::string& text, const size_t maxBytes) {
  if (text.size() <= maxBytes) return text;
  std::string capped(text.data(), utf8SafeTruncateBuffer(text.data(), maxBytes));
  return capped;
}

}  // namespace

HighlightsListActivity::HighlightsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("HighlightsList", renderer, mappedInput) {}

void HighlightsListActivity::onEnter() {
  Activity::onEnter();
  mode = Mode::Books;
  currentBook = -1;
  pg = sel = 0;
  loadFailed = !loadBooks();
  requestUpdate();
}

void HighlightsListActivity::onExit() {
  // Leave the singleton unloaded: the reader reloads its own store when it
  // opens a book, and must never find another book's highlights loaded.
  CLIPPINGS.unload();
  Activity::onExit();
}

bool HighlightsListActivity::loadBooks() {
  books.clear();
  const auto heap = HalMemory::getInternalHeap();
  if (heap.freeBytes < kMinFreeHeapBytes) {
    LOG_ERR("CLIP", "Not enough memory to list highlight books");
    return false;
  }
  std::vector<std::string> stores;
  if (!CLIPPINGS.listStorePaths(stores)) {
    LOG_ERR("CLIP", "Failed to list clipping stores");
    return false;
  }
  for (const auto& storePath : stores) {
    if (books.size() >= kMaxBooks) break;
    // A corrupt store must not block the whole list: skip it and continue.
    if (!CLIPPINGS.loadForStorePath(storePath)) {
      LOG_ERR("CLIP", "Skipping unreadable clipping store: %s", storePath.c_str());
      continue;
    }
    if (CLIPPINGS.clippingCount() > 0) {
      BookRow row;
      row.storePath = storePath;
      row.bookPath = CLIPPINGS.loadedBookPath();
      row.title = capForDisplay(CLIPPINGS.loadedBookTitle(), 160);
      row.author = capForDisplay(CLIPPINGS.loadedBookAuthor(), 160);
      row.count = static_cast<uint16_t>(CLIPPINGS.clippingCount());
      books.push_back(std::move(row));
    }
    CLIPPINGS.unload();
  }
  CLIPPINGS.unload();
  std::sort(books.begin(), books.end(),
            [](const BookRow& a, const BookRow& b) { return a.title < b.title; });
  LOG_DBG("CLIP", "Found %u books with highlights", static_cast<unsigned>(books.size()));
  return true;
}


int HighlightsListActivity::count() const {
  if (mode == Mode::Books) return static_cast<int>(books.size());
  return CLIPPINGS.isLoaded() ? static_cast<int>(CLIPPINGS.clippingCount()) : 0;
}

bool HighlightsListActivity::loadCurrentBookStore() {
  if (currentBook < 0 || currentBook >= static_cast<int>(books.size())) return false;
  return CLIPPINGS.loadForStorePath(books[static_cast<size_t>(currentBook)].storePath);
}

void HighlightsListActivity::openBook(const int index) {
  if (index < 0 || index >= static_cast<int>(books.size())) return;
  currentBook = index;
  mode = Mode::Highlights;
  pg = sel = 0;
  focusShown = false;
  loadFailed = !loadCurrentBookStore();
  requestUpdate();
}

void HighlightsListActivity::backToBooks() {
  CLIPPINGS.unload();
  const int keep = currentBook;
  mode = Mode::Books;
  currentBook = -1;
  // Counts may have changed after a delete; re-scan rather than showing a stale row.
  loadFailed = !loadBooks();
  sel = std::clamp(keep, 0, std::max(0, count() - 1));
  pg = sel / kBookRows;
  requestUpdate();
}

// --- actions -------------------------------------------------------------------------------------

// Reopen the book at the passage: the reader resumes from <cache>/progress.bin (spine, page, chapter page
// count, visible-text offset), so the saved position is rewritten to the highlight and the reader opened.
void HighlightsListActivity::goToPassage(const int index) {
  if (mode != Mode::Highlights || currentBook < 0 || index < 0 || index >= count()) return;
  const BookRow& book = books[static_cast<size_t>(currentBook)];
  const Clipping* clipping = CLIPPINGS.clippingAt(static_cast<size_t>(index));
  if (!clipping || book.bookPath.empty() || !Storage.exists(book.bookPath.c_str())) {
    showNotice(ex::T("Livro n\xC3\xA3o encontrado", "Book not found"), book.bookPath);
    return;
  }
  auto epub = makeUniqueNoThrow<Epub>(book.bookPath, "/.crosspoint");
  if (!epub) {
    LOG_ERR("CLIP", "OOM: Epub for highlight jump");
    return;
  }
  uint8_t data[10];
  data[0] = clipping->spineIndex & 0xFF;
  data[1] = clipping->spineIndex >> 8;
  data[2] = clipping->startPage & 0xFF;
  data[3] = clipping->startPage >> 8;
  data[4] = clipping->pageCount & 0xFF;
  data[5] = clipping->pageCount >> 8;
  size_t len = 6;
  if (clipping->startOffset != UINT32_MAX) {
    for (int i = 0; i < 4; ++i) data[6 + i] = static_cast<uint8_t>(clipping->startOffset >> (8 * i));
    len = 10;
  }
  const std::string path = book.bookPath;
  if (!ProgressFile::writeAtomic(epub->getCachePath(), data, len)) {
    LOG_ERR("CLIP", "Could not store the jump position");
    return;
  }
  CLIPPINGS.unload();
  activityManager.goToReader(path);
}

void HighlightsListActivity::activate(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= count()) return;
  select(index);
  if (mode == Mode::Books) {
    openBook(index);
  } else {
    goToPassage(index);
  }
}

void HighlightsListActivity::showRowActions(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= count()) return;
  select(index);
  if (mode == Mode::Books) {
    const char* options[] = {tr(STR_OPEN), ex::T("Exportar este livro", "Export this book"), ex::T("Exportar todos", "Export all")};
    confirmPopup.show(tr(STR_HIGHLIGHTS), options, 3, 0, [this](const int idx) {
      if (idx == 0) {
        openBook(sel);
      } else if (idx == 1) {
        const BookRow book = books[static_cast<size_t>(sel)];
        const std::string outPath = markdownPathForBook(book.title);
        const bool ok = ClippingStore::exportHighlightsMarkdown(outPath.c_str(), &book.storePath);
        showExportResult(ok, outPath);
      } else if (idx == 2) {
        exportAll();
      }
      requestUpdate();
    });
  } else {
    const char* options[] = {ex::T("Ir ao trecho", "Go to passage"), tr(STR_DELETE), ex::T("Exportar este livro", "Export this book"), ex::T("Exportar todos", "Export all")};
    confirmPopup.show(tr(STR_HIGHLIGHTS), options, 4, 0, [this](const int idx) {
      if (idx == 0) {
        goToPassage(sel);
      } else if (idx == 1) {
        showDeleteConfirmation();
      } else if (idx == 2) {
        exportCurrentBook();
      } else if (idx == 3) {
        exportAll();
      }
      requestUpdate();
    });
  }
  requestUpdate();
}

void HighlightsListActivity::showDeleteConfirmation() {
  if (mode != Mode::Highlights || count() == 0 || confirmPopup.isActive()) return;
  const char* options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  confirmPopup.show(tr(STR_DELETE_CLIPPING_CONFIRM), options, 2, 0, [this](const int index) {
    if (index == 1) deleteSelected();
    requestUpdate();
  });
  requestUpdate();
}

void HighlightsListActivity::deleteSelected() {
  if (mode != Mode::Highlights || sel < 0 || sel >= count()) return;
  if (!CLIPPINGS.removeClippingAt(static_cast<size_t>(sel))) {
    LOG_ERR("CLIP", "Failed to delete highlight %d", sel);
    return;
  }
  if (count() == 0) {
    backToBooks();
    return;
  }
  select(std::min(sel, count() - 1));
}

std::string HighlightsListActivity::markdownPathForBook(const std::string& title) {
  std::string safe;
  for (const char c : title) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.') {
      safe += c;
    } else {
      safe += '_';
    }
    if (safe.size() >= 48) break;
  }
  if (safe.empty()) safe = "book";
  return "/Highlights-" + safe + ".md";
}

void HighlightsListActivity::exportAll() {
  const bool ok = ClippingStore::exportHighlightsMarkdown(kHighlightsMarkdownPath);
  // The export unloads the singleton; reload the open book so its rows keep working.
  if (mode == Mode::Highlights) loadFailed = !loadCurrentBookStore();
  showExportResult(ok, kHighlightsMarkdownPath);
}

void HighlightsListActivity::exportCurrentBook() {
  if (mode != Mode::Highlights || currentBook < 0 || currentBook >= static_cast<int>(books.size())) return;
  const BookRow book = books[static_cast<size_t>(currentBook)];
  const std::string outPath = markdownPathForBook(book.title);
  const bool ok = ClippingStore::exportHighlightsMarkdown(outPath.c_str(), &book.storePath);
  loadFailed = !loadCurrentBookStore();
  showExportResult(ok, outPath);
}

// Confirmation dialog: names the file written on the SD card (empty path: plain failure notice).
void HighlightsListActivity::showExportResult(const bool ok, const std::string& path) {
  showNotice(I18N.get(ok ? StrId::STR_HIGHLIGHTS_EXPORTED : StrId::STR_HIGHLIGHTS_EXPORT_FAILED),
             ok ? path : std::string());
}

void HighlightsListActivity::showNotice(const char* title, const std::string& message) {
  const char* options[] = {tr(STR_OK_BUTTON)};
  resultTitle = title;
  resultPath = message;
  confirmPopup.showMessage(resultTitle.c_str(), resultPath.c_str(), options, 1, 0, [this](int) { requestUpdate(); });
  requestUpdate();
}

// --- paging / selection ----------------------------------------------------------------------------

void HighlightsListActivity::select(const int index) {
  sel = std::clamp(index, 0, std::max(0, count() - 1));
  pg = sel / rowsPerPage();
}

void HighlightsListActivity::turnPage(const int dir) {
  const int target = std::clamp(pg + dir, 0, pageCount() - 1);
  if (target == pg) return;
  pg = target;
  sel = pg * rowsPerPage();
  requestUpdate();
}

ex::Box HighlightsListActivity::rowBox(const int slot) const {
  if (mode == Mode::Books) return ex::Box{22, 118 + slot * 114, 436, 106};
  return ex::Box{22, 118 + slot * 138, 436, 130};
}

void HighlightsListActivity::handleTap(const int x, const int y) {
  if (x < 84 && y < 112) {  // back circle
    if (mode == Mode::Highlights) {
      backToBooks();
    } else {
      finish();
    }
    return;
  }
  if (prevBox.w > 0 && prevBox.contains(x, y)) return turnPage(-1);
  if (nextBox.w > 0 && nextBox.contains(x, y)) return turnPage(1);
  for (int slot = 0; slot < rowsPerPage(); ++slot) {
    const int index = pg * rowsPerPage() + slot;
    if (index < count() && rowBox(slot).contains(x, y)) {
      activate(index);
      return;
    }
  }
}

void HighlightsListActivity::loop() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  using B = MappedInputManager::Button;
  if (mappedInput.wasLongPressed(B::Confirm, ENTER_ACTIONS_MODE_MS)) {
    lockConfirm = true;
    showRowActions(sel);
    return;
  }
  if (mappedInput.wasReleased(B::Back)) {
    if (mode == Mode::Highlights) {
      backToBooks();
    } else {
      finish();
    }
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    if (lockConfirm) {
      lockConfirm = false;
    } else {
      activate(sel);
    }
    return;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    for (int slot = 0; slot < rowsPerPage(); ++slot) {
      const int index = pg * rowsPerPage() + slot;
      if (index < count() && rowBox(slot).contains(tx, ty)) {
        showRowActions(index);
        return;
      }
    }
    return;
  }
  if (mappedInput.wasScreenTapped(tx, ty)) {
    handleTap(tx, ty);
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) return turnPage(1);
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) return turnPage(-1);
  if (mappedInput.wasReleased(B::PageForward) || mappedInput.wasReleased(B::Right)) return turnPage(1);
  if (mappedInput.wasReleased(B::PageBack) || mappedInput.wasReleased(B::Left)) return turnPage(-1);
  const bool down = mappedInput.wasReleased(B::Down), up = mappedInput.wasReleased(B::Up);
  if ((down || up) && count() > 0) {
    focusShown = true;
    select(sel + (down ? 1 : -1));
    requestUpdate();
  }
}

// --- drawing ---------------------------------------------------------------------------------------

void HighlightsListActivity::drawBookRow(const BookRow& book, const ex::Box box, const bool focus) const {
  ex::card(renderer, box, 18, focus);
  const int x = box.x + 16, w = box.w - 32;
  char countText[24];
  snprintf(countText, sizeof(countText), "%u", static_cast<unsigned>(book.count));
  const int countW = renderer.getTextWidth(ex::F_14_SB, countText);
  ex::iconCenter(renderer, ex::Ic::Highlighter, 20, box.x + box.w - 16 - countW - 18, box.y + 25);
  ex::textCY(renderer, ex::F_14_SB, box.x + box.w - 16, box.y + 25, countText, ex::Align::Right);
  const std::string title =
      ex::fit(renderer, ex::F_20_SB, book.title.empty() ? book.bookPath.c_str() : book.title.c_str(), w - countW - 44);
  ex::textCY(renderer, ex::F_20_SB, x, box.y + 25, title.c_str());
  const std::string author = book.author.empty() ? std::string("") : ex::fit(renderer, ex::F_14_SB, book.author.c_str(), w);
  if (!author.empty()) ex::textCY(renderer, ex::F_14_SB, x, box.y + 57, author.c_str());
  std::string sub = std::to_string(static_cast<unsigned>(book.count)) + (book.count == 1 ? ex::T(" destaque", " highlight") : ex::T(" destaques", " highlights"));
  ex::textCY(renderer, ex::F_14_SB, x, box.y + 86, sub.c_str());
}

void HighlightsListActivity::drawHighlightRow(const int index, const ex::Box box, const bool focus) const {
  ex::card(renderer, box, 18, focus);
  const int x = box.x + 16, w = box.w - 32;
  const Clipping* clipping = CLIPPINGS.clippingAt(static_cast<size_t>(index));
  char preview[clippingPreview::BUFFER_BYTES];
  size_t length = 0;
  preview[0] = '\0';
  if (!clipping || !CLIPPINGS.readClippingPreview(static_cast<size_t>(index), preview, sizeof(preview), length)) {
    LOG_ERR("CLIP", "Failed to read clipping %d", index);
  }
  for (char* c = preview; *c; ++c) {
    if (*c == '\n' || *c == '\r') *c = ' ';
  }
  // Excerpt: up to three lines, the last one ellipsised (UTF-8 safe through GfxRenderer::wrappedText).
  const auto lines = renderer.wrappedText(ex::F_14_SB, preview, w, 3);
  for (size_t i = 0; i < lines.size(); ++i) {
    ex::textCY(renderer, ex::F_14_SB, x, box.y + 24 + static_cast<int>(i) * 21, lines[i].c_str());
  }
  // Meta: chapter and the page the highlight was saved on.
  std::string meta = clipping && clipping->chapterTitle[0] ? clipping->chapterTitle : "";
  char pageText[24] = {};
  if (clipping) snprintf(pageText, sizeof(pageText), "%s %u", ex::T("p\xC3\xA1g.", "p."), static_cast<unsigned>(clipping->startPage + 1));
  const int pageW = renderer.getTextWidth(ex::F_14_SB, pageText);
  ex::textCY(renderer, ex::F_14_SB, x, box.y + 108, ex::fit(renderer, ex::F_14_SB, meta.c_str(), w - pageW - 12).c_str());
  ex::textCY(renderer, ex::F_14_SB, box.x + box.w - 16, box.y + 108, pageText, ex::Align::Right);
}

void HighlightsListActivity::drawPager() {
  prevBox = nextBox = ex::Box{0, 0, 0, 0};
  const int pages = pageCount();
  if (pages <= 1) return;
  const int cy = 712;
  char t[16];
  snprintf(t, sizeof(t), "%d/%d", pg + 1, pages);
  ex::textCY(renderer, ex::F_14_SB, 240, cy, t, ex::Align::Center);
  if (pg > 0) {
    ex::iconCenter(renderer, ex::Ic::ChevronLeft, 20, 240 - 56, cy);
    prevBox = ex::Box{240 - 100, cy - 24, 80, 48};
  }
  if (pg < pages - 1) {
    ex::iconCenter(renderer, ex::Ic::ChevronRight, 20, 240 + 56, cy);
    nextBox = ex::Box{240 + 20, cy - 24, 80, 48};
  }
}

void HighlightsListActivity::render(RenderLock&&) {
  renderer.clearScreen();
  ex::statusBar(renderer);
  // Header: back circle + title (the book while inside one).
  ex::iconCircle(renderer, 41, 77, ex::S(40), ex::Ic::ChevronLeft, 20, false, false);
  const char* title = tr(STR_HIGHLIGHTS);
  if (mode == Mode::Highlights && currentBook >= 0 && currentBook < static_cast<int>(books.size()) &&
      !books[static_cast<size_t>(currentBook)].title.empty())
    title = books[static_cast<size_t>(currentBook)].title.c_str();
  ex::textCY(renderer, ex::F_28_SB, 72, 77, ex::fit(renderer, ex::F_28_SB, title, 380).c_str());

  if (count() == 0 || loadFailed) {
    const ex::Box box{22, 140, 436, 190};
    ex::card(renderer, box, 22);
    ex::iconCircle(renderer, 240, 190, ex::S(52), ex::Ic::Highlighter, 24, false);
    ex::textCY(renderer, ex::F_14_SB, 240, 236,
               I18N.get(loadFailed ? StrId::STR_HIGHLIGHTS_LOAD_FAILED : StrId::STR_NO_HIGHLIGHTS), ex::Align::Center);
    if (!loadFailed) {
      ex::textCY(renderer, ex::F_14_SB, 240, 266, ex::T("Segure uma palavra no texto e", "Long-press a word in the text and"), ex::Align::Center);
      ex::textCY(renderer, ex::F_14_SB, 240, 286, ex::T("toque em Destacar.", "tap Highlight."), ex::Align::Center);
    }
  } else {
    for (int slot = 0; slot < rowsPerPage(); ++slot) {
      const int index = pg * rowsPerPage() + slot;
      if (index >= count()) break;
      const bool focus = focusShown && index == sel;
      if (mode == Mode::Books) {
        drawBookRow(books[static_cast<size_t>(index)], rowBox(slot), focus);
      } else {
        drawHighlightRow(index, rowBox(slot), focus);
      }
    }
  }
  drawPager();
  if (confirmPopup.processRender(renderer, mappedInput)) return;
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
