#pragma once

#include <LibraryIndexFile.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/elementx/ExUi.h"

// ElementX Biblioteca, identical to the prototype: title + search button, filter chips (Todos / Lendo /
// Coleções), sort icons (Recentes / Título / Autor), 2-column cards (cover, title, author, "+ Adicionar
// capa", progress), footer note, dock. Content pages one whole page at a time with an x/y pager (swipe / arrows / side keys), never scrolls. Tap a cover opens
// the book, hold a cover picks a cover image, hold elsewhere (title, card text, Confirm) opens Gerenciar
// (LibraryListActivity: search, delete, rebuild).
class LibraryGridActivity final : public Activity {
 public:
  LibraryGridActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("LibraryGrid", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

  enum Filter : int { F_ALL = 0, F_READING, F_COLLECTIONS };
  enum Sort : int { S_RECENT = 0, S_TITLE, S_AUTHOR };

 private:
  struct Entry {
    uint16_t ordinal;
    uint16_t group;
  };
  struct Row {
    uint16_t first;  // first entry (cards) or group index (header)
    uint8_t count;
    bool header;
  };
  struct Cell {
    int entry = -1;
    std::string path, title, author, thumbPath;
    int pct = -1;
    bool hasCover = false;
  };
  struct Hit {
    ex::Box card, cover, btn;
    int entry;
  };

  void rebuild();
  void buildAnchors();
  bool loadCell(int entry, Cell& out);
  const Cell* cellFor(int entry);
  void loadThumb(Cell& cell);
  void drawCard(const Cell& c, ex::Box b, bool pt, bool focus, int lines);
  void openSearch();
  void openCoverPicker(const Cell& c);
  void openManage();
  void setFilter(int f);
  void setSort(int s);
  void scrollTo(int anchorIdx);
  void drawPager();
  int anchorOfRow(int row) const;
  void handleTap(int x, int y);
  void handleLong(int x, int y);
  void activateCtrl(int id);
  int ctrlAt(int x, int y) const;
  int searchShift() const { return searchOpen ? ex::Y(52) : 0; }
  int controlsCY() const { return 122 + searchShift(); }
  bool dockAction(int index);  // true when it navigated away
  std::string groupName(const std::string& path, bool pt) const;

  library::LibraryIndexFile index;
  int total = 0;
  int filter = F_ALL, sort = S_RECENT;
  bool searchOpen = false;
  std::string query;
  std::vector<Entry> entries;
  std::vector<Row> rows;
  std::vector<uint16_t> anchors;
  std::vector<std::string> groups;
  int anchor = 0;  // index into anchors of the top row (0 = page with the header)
  int sel = 0;     // selected entry (key navigation)
  int ctrlFocus = -1;  // 0 search, 1-3 filters, 4-6 sorts; -1 = cards
  bool focusShown = false;
  bool dirty = true;
  bool lockConfirm = false;
  std::vector<Cell> cache;
  std::vector<Hit> hits;
  int visibleFirstEntry = 0;
  ex::PressTracker press_;  // instant pressed-state feedback
  bool pressResolve(int x, int y, ex::Box& b, int& rad) const;
  ex::Box prevBox{0, 0, 0, 0}, nextBox{0, 0, 0, 0};  // x/y pager arrows (touch)
};
