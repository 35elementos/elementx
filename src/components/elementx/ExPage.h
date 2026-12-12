#pragma once

#include <functional>
#include <string>
#include <vector>

#include "ExUi.h"

class GfxRenderer;

// ElementX scrolling page engine shared by Caixa de ferramentas and Ajustes (docs/design/SPEC.md sections 3 and 7).
// A page is a header (back circle + title, or the root h1 + subtitle) followed by blocks: section labels, notes,
// cards of rows (switch / select / nav / info / slider / radio), button rows, a 2-column tile grid, a segmented
// control, an empty-state card or a custom-drawn block. The page lays itself out in content coordinates (y = screen
// y at scroll 0), draws with a scroll offset and exposes focus targets for the physical keys and touch hit tests.
namespace ex {

struct Row {
  enum Kind : uint8_t { Switch, Select, Nav, Info, Slider, Radio };
  Kind kind = Info;
  std::string title, desc;
  Ic icon = Ic::Count;                 // leading icon circle (Nav/Info rows); Count = none
  std::string avatar;                  // leading dark disc with this letter (wins over icon)
  bool soon = false;                   // no backend yet: shows an "Em breve" pill, not interactive
  std::function<bool()> on;            // Switch state / Radio selected
  std::function<void(bool)> setOn;     // Switch
  std::function<std::string()> value;  // right-hand text for Select (current label), Nav, Info; Slider value text
  std::vector<std::string> options;    // Select
  std::function<int()> index;          // Select: current option
  std::function<void(int)> choose;     // Select
  std::function<void()> go;            // Nav / Radio
  bool rotateIcon = false;             // Nav: a rotate-cw button (go() advances a setting) instead of the chevron
  int min = 0, max = 100, step = 1;    // Slider
  std::function<int()> get;
  std::function<void(int)> set;
};

struct Btn {
  std::string label;
  bool primary = false;
  bool soon = false;
  std::function<void()> go;
};

struct Tile {
  Ic icon = Ic::Count;
  std::string title, sub;
  bool wide = false;  // full-width row layout
  // Photo tile (album cell): title is drawn under the picture; photo() paints the picture into the given box.
  std::function<void(const GfxRenderer&, int x, int y, int w, int h)> photo;
  bool remove = false;  // badge shows an X (remove mode) instead of the check
  std::function<bool()> selected;  // photo tile in use: heavy border + check badge
  std::function<void()> go;
};

struct Block {
  enum Kind : uint8_t { Sec, Note, Card, Buttons, Tiles, Seg, Empty, Custom };
  Kind kind = Note;
  std::string text;   // Sec label / Note / Empty body
  std::string title;  // Empty title
  Ic icon = Ic::Count;
  int pad = 0;        // Card inner top/bottom padding
  std::vector<Row> rows;
  std::vector<Btn> btns;
  std::vector<Tile> tiles;
  std::vector<std::string> options;  // Seg
  std::function<int()> index;
  std::function<void(int)> choose;
  int customH = 0;
  std::function<void(const GfxRenderer&, int y)> draw;  // Custom: y = block top in screen coordinates
  // Whole-page paging (no scrolling): Card rows / photo Tiles beyond perPage go to further pages, a pager row
  // "<  x/y  >" follows the block. pg is the current page.
  int perPage = 0;
  int pg = 0;
};

class Page {
 public:
  std::string title, subtitle;
  bool root = false;  // h1 header without back button
  std::vector<Block> blocks;
  int pagerPg = 0;      // current page of the (single) paged block; survives build()
  int scroll = 0;       // always 0: menus never scroll (owner rule); kept so shells can restore state
  int bottomPad = 123;  // space reserved for the dock

  // Measures text and positions every block; call before draw()/hit()/activate().
  void layout(const GfxRenderer& r);
  int totalHeight() const { return total_; }
  // True when the laid-out content ends above the dock (no scrolling needed).
  bool fits() const { return total_ - bottomPad <= 700; }
  int maxScroll() const;
  // Pager: turns the page of the first paged block. Returns true when the page changed (caller re-lays out).
  bool hasPager() const;
  bool pageBy(int dir);
  void scrollBy(int dy);
  // Scrolls so the focus target is fully visible between the status bar and the dock.
  void reveal(int target);

  // Content (clipped under the status bar); focus = target index or -1.
  void draw(const GfxRenderer& r, int focus) const;

  // Focus targets: [0] is the back circle on sub-pages.
  int targetCount() const { return static_cast<int>(targets_.size()); }
  bool isBack(int t) const;
  // Target under screen point (accounting for scroll), -1 if none.
  int hit(int x, int y) const;
  // Activates a target. x is the touch x (or -1 for a key press); returns false if the page wants the caller to
  // pop (back circle).
  bool activate(int target, int x);
  // Left/right on the focused target (slider step, select cycle, segmented). Returns true if it changed.
  bool adjust(int target, int dir);
  // Slider drag/hold: sets the value from touch x. Returns true when it changed.
  bool dragSlider(int target, int x);
  bool isSlider(int target) const;
  // Pressed-state geometry for instant tap feedback: the drawn control under target (x = touch x, -1 for keys).
  // False for sliders and targets without a visible control.
  bool pressBox(int target, int x, Box& out, int& rad) const;

  // Select popup (modal).
  bool popupOpen() const { return popup_.open; }
  void popupMove(int dir);
  void popupPage(int dir);  // whole popup page (swipe)
  bool popupConfirm();
  void popupClose() { popup_.open = false; }
  bool popupTap(int x, int y);  // true if handled (inside or outside closes)
  void drawPopup(const GfxRenderer& r) const;

  // Whole screen: page + status bar + dock. dockActive < 0 hides the dock.
  void render(const GfxRenderer& r, int dockActive, int focus) const;

 private:
  struct Target {
    enum Kind : uint8_t { Back, RowT, BtnT, TileT, SegT, PageT } kind;
    int block, row;
    Box box;  // content coordinates
  };
  struct BlockLay {
    int y = 0, h = 0;
    std::vector<int> rowY, rowH;  // within the block (relative to block top)
    int pagerY = -1;              // pager row top (relative to block top), -1 = none
    int pages = 1;
  };
  struct Popup {
    bool open = false;
    int block = 0, row = 0, sel = 0;
  };
  static constexpr int kPopupPer = 6;  // options per popup page

  Row& rowAt(int block, int row) { return blocks[block].rows[row]; }
  const Row& rowAt(int block, int row) const { return blocks[block].rows[row]; }
  void drawSwitch(const GfxRenderer& r, int cx, int cy, bool on) const;
  void applyPopupChoice();

  std::vector<Target> targets_;
  std::vector<BlockLay> lay_;
  int total_ = 0;
  Popup popup_;
  mutable std::vector<Box> popupBoxes_;
  mutable Box popupPrev_{0, 0, 0, 0}, popupNext_{0, 0, 0, 0};
};

// Word wrap to maxW; honours '\n'.
// English for pages built in Portuguese: toEn() maps one string, localize() a whole built page (no-op in PT/P2).
bool isPortuguese();
std::string toEn(const std::string& pt);
void localize(Page& p);

std::vector<std::string> wrapLines(const GfxRenderer& r, int fontId, const std::string& text, int maxW);

}  // namespace ex
