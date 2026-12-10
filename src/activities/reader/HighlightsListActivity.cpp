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
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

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
    : UiListActivity("HighlightsList", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void HighlightsListActivity::onEnter() {
  UiListActivity::onEnter();
  mode = Mode::Books;
  currentBook = -1;
  windowStart = -1;
  windowCount = 0;
  initialListRender = true;
  loadFailed = !loadBooks();
  rebuildBookRows();
}

void HighlightsListActivity::onExit() {
  // Leave the singleton unloaded: the reader reloads its own store when it
  // opens a book, and must never find another book's highlights loaded.
  CLIPPINGS.unload();
  UiListActivity::onExit();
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

void HighlightsListActivity::rebuildBookRows() {
  bookSubtitles.clear();
  bookRowItems.clear();
  bookSubtitles.reserve(books.size());
  bookRowItems.reserve(books.size());
  for (const auto& book : books) {
    std::string subtitle;
    if (!book.author.empty()) subtitle += book.author + " · ";
    subtitle += std::to_string(static_cast<unsigned>(book.count)) + " " + tr(STR_HIGHLIGHTS);
    bookSubtitles.push_back(std::move(subtitle));

    fui::ListItem item;
    item.label = book.title.empty() ? book.storePath.c_str() : book.title.c_str();
    item.subtitle = bookSubtitles.back().c_str();
    item.icon = listIconFor(UIIcon::Bookmark, 32);
    item.actionValue = static_cast<int16_t>(bookRowItems.size());
    bookRowItems.push_back(item);
  }
}

int HighlightsListActivity::listCount() const {
  if (mode == Mode::Books) return static_cast<int>(books.size());
  return CLIPPINGS.isLoaded() ? static_cast<int>(CLIPPINGS.clippingCount()) : 0;
}

const char* HighlightsListActivity::headerTitle() const {
  if (mode == Mode::Highlights && currentBook >= 0 && currentBook < static_cast<int>(books.size()) &&
      !books[static_cast<size_t>(currentBook)].title.empty())
    return books[static_cast<size_t>(currentBook)].title.c_str();
  return tr(STR_HIGHLIGHTS);
}

bool HighlightsListActivity::loadCurrentBookStore() {
  if (currentBook < 0 || currentBook >= static_cast<int>(books.size())) return false;
  return CLIPPINGS.loadForStorePath(books[static_cast<size_t>(currentBook)].storePath);
}

void HighlightsListActivity::openBook(const int index) {
  if (index < 0 || index >= static_cast<int>(books.size())) return;
  currentBook = index;
  mode = Mode::Highlights;
  windowStart = -1;
  windowCount = 0;
  nav.selected = 0;
  nav.top = 0;
  loadFailed = !loadCurrentBookStore();
  requestUpdate();
}

void HighlightsListActivity::backToBooks() {
  CLIPPINGS.unload();
  mode = Mode::Books;
  currentBook = -1;
  windowStart = -1;
  windowCount = 0;
  nav.selected = 0;
  nav.top = 0;
  // Counts may have changed after a delete; re-scan rather than showing a stale row.
  loadFailed = !loadBooks();
  rebuildBookRows();
  requestUpdate();
}

void HighlightsListActivity::rebuildRows() {
  windowStart = -1;
  windowCount = 0;
}

void HighlightsListActivity::refreshRowWindow(const int start) {
  const int total = listCount();
  int clamped = std::max(0, start);
  if (clamped > total - ROW_WINDOW) clamped = std::max(0, total - ROW_WINDOW);
  if (clamped == windowStart) return;

  windowCount = std::min(ROW_WINDOW, total - clamped);
  for (int slot = 0; slot < windowCount; ++slot) {
    const size_t clippingIndex = static_cast<size_t>(clamped + slot);
    const Clipping* clipping = CLIPPINGS.clippingAt(clippingIndex);
    previewLengths[slot] = 0;
    previews[slot][0] = '\0';
    if (!clipping || !CLIPPINGS.readClippingPreview(clippingIndex, previews[slot].data(), previews[slot].size(),
                                                    previewLengths[slot])) {
      LOG_ERR("CLIP", "Failed to read clipping %u", static_cast<unsigned>(clippingIndex));
    }

    fui::ListItem item;
    item.label = clipping && clipping->chapterTitle[0] != '\0' ? clipping->chapterTitle : tr(STR_HIGHLIGHTS);
    item.subtitle = previews[slot].data();
    item.icon = listIconFor(UIIcon::Bookmark, 32);
    item.actionValue = static_cast<int16_t>(clippingIndex);
    rowItems[slot] = item;
  }
  windowStart = clamped;
}

void HighlightsListActivity::openSelected() {
  if (confirmPopup.isActive() || nav.selected < 0 || nav.selected >= listCount()) return;
  readSelected();
}

void HighlightsListActivity::readSelected() {
  if (nav.selected < 0 || nav.selected >= listCount()) return;
  const Clipping* clipping = CLIPPINGS.clippingAt(static_cast<size_t>(nav.selected));
  std::string text;
  if (!clipping || !CLIPPINGS.readClippingText(static_cast<size_t>(nav.selected), text)) return;
  const std::string title = clipping->chapterTitle[0] != '\0' ? clipping->chapterTitle : tr(STR_HIGHLIGHTS);
  auto detail = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, title, std::move(text),
                                                                /*htmlDefinition=*/false);
  if (!detail) {
    LOG_ERR("CLIP", "Failed to allocate highlight detail activity");
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) { requestUpdate(); });
}

void HighlightsListActivity::activateIndex(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (mode == Mode::Books) {
    openBook(index);
    return;
  }
  openSelected();
}

void HighlightsListActivity::onRowLongPress(const int index) {
  if (confirmPopup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  showRowActions(index);
}

void HighlightsListActivity::showRowActions(const int index) {
  if (confirmPopup.isActive()) return;
  if (mode == Mode::Books) {
    if (books.empty()) return;
    const StrId options[] = {StrId::STR_OPEN, StrId::STR_EXPORT_MARKDOWN};
    confirmPopup.show(StrId::STR_HIGHLIGHTS, options, 2, 0, [this](const int idx) {
      if (idx == 0) {
        openBook(nav.selected);
      } else if (idx == 1) {
        exportAll();
      }
      requestUpdate();
    });
  } else {
    const StrId options[] = {StrId::STR_OPEN, StrId::STR_EXPORT_MARKDOWN, StrId::STR_DELETE};
    confirmPopup.show(StrId::STR_HIGHLIGHTS, options, 3, 0, [this](const int idx) {
      if (idx == 0) {
        readSelected();
      } else if (idx == 1) {
        exportCurrentBook();
      } else if (idx == 2) {
        showDeleteConfirmation();
      }
      requestUpdate();
    });
  }
  requestUpdate();
}

void HighlightsListActivity::showDeleteConfirmation() {
  if (mode != Mode::Highlights || listCount() == 0 || confirmPopup.isActive()) return;
  confirmingDelete = true;
  const char* options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  confirmPopup.show(tr(STR_DELETE_CLIPPING_CONFIRM), options, 2, 0, [this](const int index) {
    confirmingDelete = false;
    if (index == 1) deleteSelected();
    requestUpdate();
  });
  requestUpdate();
}

void HighlightsListActivity::deleteSelected() {
  if (mode != Mode::Highlights || nav.selected < 0 || nav.selected >= listCount()) return;
  if (!CLIPPINGS.removeClippingAt(static_cast<size_t>(nav.selected))) {
    LOG_ERR("CLIP", "Failed to delete highlight %d", static_cast<int>(nav.selected));
    return;
  }
  rebuildRows();
  if (listCount() == 0) {
    backToBooks();
    return;
  }
  if (nav.selected >= listCount()) nav.selected = listCount() - 1;
  nav.follow(listCount());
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
  showExportResult(ok ? StrId::STR_HIGHLIGHTS_EXPORTED : StrId::STR_HIGHLIGHTS_EXPORT_FAILED);
}

void HighlightsListActivity::exportCurrentBook() {
  if (mode != Mode::Highlights || currentBook < 0 || currentBook >= static_cast<int>(books.size())) return;
  const BookRow book = books[static_cast<size_t>(currentBook)];
  const std::string outPath = markdownPathForBook(book.title);
  // The export unloads the singleton when it finishes; reload this book so
  // the highlight rows keep working.
  const bool ok = ClippingStore::exportHighlightsMarkdown(outPath.c_str(), &book.storePath);
  loadFailed = !loadCurrentBookStore();
  rebuildRows();
  showExportResult(ok ? StrId::STR_HIGHLIGHTS_EXPORTED : StrId::STR_HIGHLIGHTS_EXPORT_FAILED);
}

void HighlightsListActivity::showExportResult(const StrId message) {
  const char* options[] = {tr(STR_OK_BUTTON)};
  // tr() takes a literal key; a runtime StrId goes through I18N.get().
  confirmPopup.showMessage("", I18N.get(message), options, 1, 0, [this](int) { requestUpdate(); });
  requestUpdate();
}

bool HighlightsListActivity::handleCustomInput() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (confirmingDelete) {
    confirmingDelete = false;
    requestUpdate();
    return true;
  }
  return false;
}

bool HighlightsListActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, ENTER_ACTIONS_MODE_MS)) {
    showRowActions(nav.selected);
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (mode == Mode::Highlights) {
      backToBooks();
      return true;
    }
    finish();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }
  return false;
}

void HighlightsListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (mode == Mode::Books) {
    if (books.empty()) {
      // A failed scan is not an empty library: say so instead of showing the
      // empty state. (tr() takes a literal key; a runtime StrId goes through
      // I18N.get().)
      screen.centeredText(I18N.get(loadFailed ? StrId::STR_HIGHLIGHTS_LOAD_FAILED : StrId::STR_NO_HIGHLIGHTS),
                          screen.theme().bodyText);
      return;
    }
    fui::ListProps props;
    props.items = bookRowItems.data();
    props.count = static_cast<uint16_t>(bookRowItems.size());
    props.action = ACTION_ROW;
    props.inputMask = fui::InputTouch | fui::InputLongPress;
    syncListViewport(screen, props);
    screen.list(props);
    return;
  }

  if (loadFailed) {
    screen.centeredText(tr(STR_HIGHLIGHTS_LOAD_FAILED), screen.theme().bodyText);
    return;
  }
  if (listCount() == 0) {
    screen.centeredText(tr(STR_NO_HIGHLIGHTS), screen.theme().bodyText);
    return;
  }

  if (!mappedInput.hasTouch()) {
    const int helpHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(helpHeight + metrics.verticalSpacing));
    GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, helpHeight},
                     tr(STR_HOLD_OPEN_FOR_ACTIONS));
  }

  fui::ListProps props;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  refreshRowWindow(nav.top);
  props.items = rowItems.data();
  props.itemsWindowFirst = static_cast<uint16_t>(windowStart);
  props.itemsWindowCount = static_cast<uint16_t>(windowCount);
  screen.list(props);
}

void HighlightsListActivity::render(RenderLock&& lock) {
  if (confirmPopup.processRender(renderer, mappedInput)) return;
  if (initialListRender && listCount() > 0) {
    renderer.clearScreen();
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
  }
  initialListRender = false;
  UiListActivity::render(std::move(lock));
}
