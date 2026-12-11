#pragma once
#include <cstdint>

// ElementX gesture map: ONE place that decides which gesture owns a point of the logical (rotated) screen.
// Pure integer geometry over the logical width/height, so portrait, 90 and 270 degree layouts share every rule.
// See docs/design/GESTOS.md for the table. Priority order (first match wins):
//   1 pinch  2 pull-down quick bar  3 corner bookmark tap  4 edge light drag  5 long-press word
//   6 bottom swipe up (text sheet)  7 centre tap (tap menu)  8 page-turn tap / swipe
namespace gesture {

constexpr int kCornerW = 80;                // top-right bookmark corner: x >= w - kCornerW ...
constexpr int kCornerH = 80;                // ... and y < kCornerH
constexpr int kEdgeTopPx = 96;              // edge light strips start below the corner (corner + margin)
constexpr float kTopBandFrac = 0.14f;       // pull-down may start in the top 14 % (mirrors fui EDGE_SWIPE_TOP_BOTTOM_FRAC)
constexpr int kEdgeStripPx = 26;            // left / right light-drag strips
constexpr int kBottomZonePx = 100;          // bottom footer area: edge light strips stop above it
constexpr int kSheetSwipeBandPx = 80;       // swipe UP from the bottom 80 px opens the text sheet
constexpr int kSheetSwipeMinPx = 40;        // minimum vertical travel
constexpr int kMenuX0 = 22, kMenuX1 = 78;   // centre tap menu, percent of width
constexpr int kMenuY0 = 12, kMenuY1 = 88;   // percent of height

enum class Zone : uint8_t { PageTap, CornerBookmark, CenterMenu };
enum class DragStart : uint8_t { None, PullDown, EdgeLeft, EdgeRight };

inline bool inCorner(int w, int, int x, int y) { return x >= w - kCornerW && x < w && y >= 0 && y < kCornerH; }

// A pull-down starts in the top band, but never inside the bookmark corner (the corner owns taps there).
inline bool pullDownMayStart(int w, int h, int sx, int sy) {
  return sy >= 0 && sy <= static_cast<int>(h * kTopBandFrac) && !inCorner(w, h, sx, sy);
}

// Edge light strips: left / right edge, from kEdgeTopPx (below the corner) to the bottom zone, so the strips never
// reach the bookmark corner (portrait, 90 and 270 alike: logical coordinates).
inline DragStart edgeLightStart(int w, int h, int x, int y) {
  if (y < kEdgeTopPx || y >= h - kBottomZonePx) return DragStart::None;
  if (x < kEdgeStripPx) return DragStart::EdgeLeft;
  if (x >= w - kEdgeStripPx) return DragStart::EdgeRight;
  return DragStart::None;
}

// Where a drag that begins at (x, y) belongs, by priority: pull-down, then the edge light strips.
inline DragStart classifyDragStart(int w, int h, int x, int y) {
  if (pullDownMayStart(w, h, x, y)) return DragStart::PullDown;
  return edgeLightStart(w, h, x, y);
}

// Text sheet: a mostly vertical swipe UP that starts in the bottom band, never in the bookmark corner. Taps in the
// bottom area are ordinary page-turn / centre taps now.
inline bool bottomSheetSwipe(int w, int h, int sx, int sy, int ex, int ey) {
  if (sy < h - kSheetSwipeBandPx || sy >= h || inCorner(w, h, sx, sy)) return false;
  const int up = sy - ey;
  const int adx = ex > sx ? ex - sx : sx - ex;
  return up >= kSheetSwipeMinPx && up >= 2 * adx;
}

// Which reader zone owns a tap at (x, y). Priority: corner, bottom sheet, centre menu, page turn.
inline Zone classifyTap(int w, int h, int x, int y) {
  if (inCorner(w, h, x, y)) return Zone::CornerBookmark;
  if (x >= w * kMenuX0 / 100 && x < w * kMenuX1 / 100 && y >= h * kMenuY0 / 100 && y < h * kMenuY1 / 100)
    return Zone::CenterMenu;
  return Zone::PageTap;
}

}  // namespace gesture
