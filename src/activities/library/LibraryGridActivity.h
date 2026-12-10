#pragma once

#include <LibraryIndexFile.h>

#include <string>

#include "activities/Activity.h"

// ElementX Library: a clean 2x2 cover grid, four books per page, ordered by
// recency. Side Up/Down step through books (rolling across pages), front
// Left/Right turn pages, Confirm opens, Back returns to the Desktop.
class LibraryGridActivity final : public Activity {
 public:
  LibraryGridActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("LibraryGrid", renderer, mappedInput) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int PER_PAGE = 4;
  struct Cell {
    std::string path, title, author, coverBmpPath;
    bool valid = false;
  };
  void loadPage();
  void loadCover(Cell& cell, int height, bool& popupShown);
  void metricsFor(int& coverH, int& coverW) const;
  int pageCount() const { return total == 0 ? 1 : (total + PER_PAGE - 1) / PER_PAGE; }

  library::LibraryIndexFile index;
  Cell cells[PER_PAGE];
  int total = 0;
  int page = 0;
  int sel = 0;  // 0..PER_PAGE-1 within the page
  bool pageDirty = true;
  bool lockConfirm = false;
};
