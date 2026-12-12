#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "components/elementx/ExUi.h"

class GfxRenderer;

// ElementX reader chrome (docs/design/SPEC.md section 4): page footer, bookmark ribbon, the six-tile tap menu and
// the Fonte / Luz / Capitulos / Buscar bottom sheets. Pure drawing + hit-testing over a plain data model, so the host
// preview renders the very same code. Geometry is device px measured on the prototype screenshots (480x800).
namespace rs {

enum class Kind : uint8_t { None, Menu, Text, Light, Chapters, Search };

enum class Act : uint8_t {
  None,
  Close,         // sheet close button / tap outside
  Library,       // menu tiles
  OpenText,
  OpenLight,
  Bookmark,
  OpenChapters,
  OpenSearch,
  Font,          // v = chip index
  SizeMinus,
  SizePlus,
  SizeSlider,    // slider: use permille()
  Spacing,       // v = 0..2
  Align,         // v = 0 left, 1 justified, 2 center
  Margin,        // v = 0..2
  Bionic,
  Auto,          // v = 0..4 (Off,15s,30s,45s,60s)
  Rot,           // v = 0..3
  RotAuto,
  Preset,        // v = 0..2
  BackLibrary,
  LightOn,
  Dark,
  Brightness,    // slider
  Warmth,        // slider
  Chapter,       // v = chapter index
  GoSlider,      // slider
  GoApply,
  SearchInput,
  SearchGo,
  SearchResult,  // v = result index
  RotStep,       // Fonte sheet: one button, each tap turns the screen 90 deg clockwise
  More,          // Fonte sheet: "Mais opcoes" -> Ajustes > Leitura
  ChipPage,      // Fonte sheet: font chip row paging, v = -1 / +1
  ListPage,      // Capitulos / Buscar: whole-page paging, v = -1 / +1
  Style,         // Fonte sheet: style preset, v = 0..2 built-in, 3 = Meu estilo (long-press saves)
  TextPage,      // Fonte sheet: v = 1 open the "Mais" panel, 0 back to the main panel
  Classic,       // tap menu "Mais": the classic list menu (bookmarks list, go to %, clippings, QR, sync ...)
  Panel          // tap on the sheet body that does nothing
};

struct Hit {
  ex::Box box{0, 0, 0, 0};
  Act act = Act::None;
  int v = 0;
  int pad = 0;  // sliders: thumb radius (track runs box.x+pad .. box.x+box.w-pad)
};

// Pressed-state geometry (instant tap feedback) of a control: the drawn shape, not the whole hit area.
inline ex::Box pressBoxOf(const Hit& h, int& rad) {
  ex::Box b = h.box;
  if (h.act == Act::Spacing || h.act == Act::Align || h.act == Act::Margin || h.act == Act::Auto) {
    b = ex::Box{b.x + 2, b.y + 2, b.w - 4, b.h - 4};  // segment of a pill: inset like its active fill
  }
  rad = std::min(26, std::min(b.w, b.h) / 2);
  return b;
}

struct ChapRow {
  std::string title;
  int pct = 0;  // book progress at the chapter start
};

struct SearchRow {
  int page = 0;
  std::string snippet;
};

struct Data {
  bool bookmarked = false;
  // Fonte
  std::vector<std::string> fonts;
  int fontIdx = 0;
  int sizePct = 100;
  int sizeDeci = 140;  // point size x10
  int spacing = 1, align = 1, margin = 1, autoIdx = 0, rot = 0;
  bool bionic = false, rotAuto = false;
  int preset = -1;       // Fonte sheet: active style preset (0..3, 4 = Meu estilo) or -1 when none matches
  bool myValid = false;  // a "Meu estilo" has been saved
  bool busy = false;  // Fonte sheet: re-paginating after a change (shows a small "..." hint)
  // Luz
  bool lightOn = true, dark = false;
  int brightness = 70, warmth = 45;
  // Capitulos
  std::string bookTitle;
  int chapCount = 0, chapCur = 0, bookPct = 0;
  std::function<ChapRow(int)> chapRow;
  // Buscar
  std::string query;
  bool searched = false;
  std::vector<SearchRow> results;
};

class Sheets {
 public:
  Kind kind = Kind::None;
  int scroll = 0;     // Fonte sheet content scroll (px)
  int focus = -1;     // menu tile focus for physical keys (-1 = none)
  int goPct = -1;     // "Ir para" slider while editing (-1 = current)
  int textPage = 0;   // Fonte sheet: 0 main panel, 1 "Mais" panel (margins, alignment, bionic, auto turn, rotate)
  int chipScroll = 0; // first visible font chip (only used when the families do not fit one row)
  int resultPage = 0;  // Buscar: current page of results (kResultsPerPage each)

  void draw(const GfxRenderer& r, const Data& d);
  // Topmost hit at (x,y); Act::None when the point is outside every control and the sheet.
  Hit hit(int x, int y) const;
  // Fonte sheet focus order for the physical keys (valid after a draw): focus is an index into it.
  int focusCount() const { return static_cast<int>(focusList_.size()); }
  Hit focusHit(int idx) const { return idx >= 0 && idx < focusCount() ? focusList_[idx] : Hit{}; }
  static constexpr int kChipsPerPage = 5;  // chips per page once the families do not fit one row
  static constexpr int kChipsOneRow = 7;
  // Slider position 0..1000 for a touch x on a slider hit.
  static int permille(const Hit& h, int x);
  // Maximum scroll of the Fonte sheet / Capitulos list (valid after a draw).
  int maxScroll() const { return maxScroll_; }
  int chapPage = 0;  // Capitulos: current page (kChapsPerPage rows each); lists never scroll
  static constexpr int kChapsPerPage = 6;
  static constexpr int kResultsPerPage = 4;
  // Turns the Capitulos / Buscar page; returns true when it changed.
  bool turnListPage(int dir, int chapCount, int resultCount);
  // Pixel box of the open sheet / panel (valid after a draw).
  ex::Box panel() const { return panel_; }
  static int chapterListRows();  // rows visible at once

 private:
  std::vector<Hit> hits_;
  std::vector<Hit> focusList_;
  ex::Box panel_{0, 0, 0, 0};
  int maxScroll_ = 0;
  void add(ex::Box b, Act a, int v = 0, int pad = 0) { hits_.push_back({b, a, v, pad}); }
  void drawMenu(const GfxRenderer& r, const Data& d);
  void drawLight(const GfxRenderer& r, const Data& d);
  void drawText(const GfxRenderer& r, const Data& d);
  void drawChapters(const GfxRenderer& r, const Data& d);
  void drawSearch(const GfxRenderer& r, const Data& d);
  void drawListPager(const GfxRenderer& r, int cy, int page, int pages);
  void header(const GfxRenderer& r, const char* title, const char* sub, int top);
};

// Page chrome.
void drawFooter(const GfxRenderer& r, const char* chapterTitle, bool dark = false);
void drawRibbon(const GfxRenderer& r, bool leftHand = false);
// Small dark value pill (edge-drag feedback: "Brilho 70% . Neutra") centred above the bottom zone.
void drawIndicator(const GfxRenderer& r, const char* text);
// Pixel box of the indicator pill for a given text (for partial clears).
ex::Box indicatorBox(const GfxRenderer& r, const char* text);
// Reading-margin px for margin index 0..2 (Estreita/Normal/Larga) -> screenMargin setting value.
uint8_t marginSetting(int idx);
int marginIndex(uint8_t setting);
// Page text block geometry (device px).
constexpr int kTextTop = 62;
inline int sideMarginPx(uint8_t setting) { return setting <= 10 ? 19 : (setting <= 20 ? 32 : 49); }
constexpr int kTextBottomMargin = 43;

}  // namespace rs
