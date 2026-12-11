#pragma once

// Kindle-style corner bookmark target (always on). Works on the logical (rotated) screen size, so portrait
// and both landscapes share one rule. The zone is generous (finger sized) and hugs the top-right corner: the
// ribbon itself is only 26x40 px at (w-49, 36), too small a target for a tap that lands on the bezel side.
namespace rs {

constexpr int kCornerZoneW = 96;  // px from the right edge
constexpr int kCornerZoneH = 120;  // px from the top edge

inline bool cornerBookmarkHit(int screenW, int screenH, int x, int y) {
  if (screenW <= 0 || screenH <= 0) return false;
  return x >= screenW - kCornerZoneW && x < screenW && y >= 0 && y < kCornerZoneH;
}

}  // namespace rs
