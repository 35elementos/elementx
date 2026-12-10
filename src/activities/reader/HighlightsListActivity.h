#pragma once

#include <array>
#include <string>
#include <vector>

#include "ClippingStore.h"
#include "activities/UiListActivity.h"
#include "clippings/ClippingPreview.h"
#include "components/OptionPopup.h"

// Highlights browser: every saved highlight on the card, grouped by book.
// Books mode lists the books that have highlights (alphabetical); tapping a
// book opens its highlights in save order. Tapping a highlight reads the
// full text; long-press offers export (Markdown) and delete.
//
// The list reads the per-book stores (/.crosspoint/clippings/epub_<hash>.bin)
// through ClippingStore::loadForStorePath, one book at a time, and leaves the
// singleton unloaded on exit, so the reader's own loaded store is never
// disturbed: this screen only runs from Settings, after the reader finished
// and unloaded. The store format itself is untouched (versions 1-4 stay
// readable, no migration), and the export writes Markdown without rewriting
// any store.
class HighlightsListActivity final : public UiListActivity {
 public:
  explicit HighlightsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;

 private:
  enum class Mode : uint8_t { Books, Highlights };

  struct BookRow {
    std::string storePath;
    std::string title;
    std::string author;
    uint16_t count = 0;
  };

  static constexpr size_t kMaxBooks = 128;
  static constexpr int ROW_WINDOW = 8;
  static constexpr const char* kHighlightsMarkdownPath = "/Highlights.md";

  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override;

  bool loadBooks();
  void rebuildBookRows();
  void openBook(int index);
  void backToBooks();
  bool loadCurrentBookStore();

  void rebuildRows();
  void refreshRowWindow(int start);
  void openSelected();
  void readSelected();
  void showRowActions(int index);
  void showDeleteConfirmation();
  void deleteSelected();
  void exportAll();
  void exportCurrentBook();
  void showExportResult(StrId message);
  static std::string markdownPathForBook(const std::string& title);

  Mode mode = Mode::Books;
  std::vector<BookRow> books;
  std::vector<std::string> bookSubtitles;
  std::vector<freeink::ui::ListItem> bookRowItems;
  int currentBook = -1;
  bool loadFailed = false;       // the book scan failed, or the open book's store failed to load
  bool initialListRender = true;

  std::array<std::array<char, clippingPreview::BUFFER_BYTES>, ROW_WINDOW> previews{};
  std::array<size_t, ROW_WINDOW> previewLengths{};
  std::array<freeink::ui::ListItem, ROW_WINDOW> rowItems;
  int windowStart = -1;
  int windowCount = 0;
  OptionPopup confirmPopup;
  bool confirmingDelete = false;
};
