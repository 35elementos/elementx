#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "ClippingStore.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/elementx/ExUi.h"

// ElementX Destaques: every saved highlight on the card, grouped by book. Books mode lists the books that
// have highlights (alphabetical, five per page); tapping a book opens its highlights in save order (four
// per page, excerpt + chapter + page). Both lists use full-page paging ("x/y" pager, swipe / arrows / page
// keys), never scrolling.
//
// Tapping a highlight reopens the book at the passage. Long-press (or hold Confirm) offers Go to passage /
// Delete / Export Markdown (this book) / Export Markdown (all books). The export writes to the SD root
// (/Highlights.md for everything, /Highlights-<book>.md per book) and the result dialog names the file.
//
// The list reads the per-book stores (/.crosspoint/clippings/epub_<hash>.bin) through
// ClippingStore::loadForStorePath, one book at a time, and leaves the singleton unloaded on exit, so the
// reader's own loaded store is never disturbed. The store format is untouched.
class HighlightsListActivity final : public Activity {
 public:
  explicit HighlightsListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Mode : uint8_t { Books, Highlights };

  struct BookRow {
    std::string storePath;
    std::string bookPath;
    std::string title;
    std::string author;
    uint16_t count = 0;
  };

  static constexpr size_t kMaxBooks = 128;
  static constexpr int kBookRows = 5;
  static constexpr int kHighlightRows = 4;
  static constexpr const char* kHighlightsMarkdownPath = "/Highlights.md";

  int rowsPerPage() const { return mode == Mode::Books ? kBookRows : kHighlightRows; }
  int count() const;
  int pageCount() const { return std::max(1, (count() + rowsPerPage() - 1) / rowsPerPage()); }
  ex::Box rowBox(int slot) const;
  void drawBookRow(const BookRow& book, ex::Box box, bool focus) const;
  void drawHighlightRow(int index, ex::Box box, bool focus) const;
  void drawPager();
  void turnPage(int dir);
  void select(int index);
  void handleTap(int x, int y);
  void activate(int index);

  bool loadBooks();
  bool loadCurrentBookStore();
  void openBook(int index);
  void backToBooks();
  void goToPassage(int index);
  void showRowActions(int index);
  void showDeleteConfirmation();
  void deleteSelected();
  void exportAll();
  void exportCurrentBook();
  void showExportResult(bool ok, const std::string& path);
  void showNotice(const char* title, const std::string& message);
  static std::string markdownPathForBook(const std::string& title);

  Mode mode = Mode::Books;
  std::vector<BookRow> books;
  int currentBook = -1;
  bool loadFailed = false;
  OptionPopup confirmPopup;
  std::string resultTitle, resultPath;
  int pg = 0;
  int sel = 0;
  bool focusShown = false;
  bool lockConfirm = false;
  ex::Box prevBox{0, 0, 0, 0}, nextBox{0, 0, 0, 0};
};
