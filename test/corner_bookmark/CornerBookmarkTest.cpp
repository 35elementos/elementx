#include <gtest/gtest.h>

#include "src/activities/reader/ReaderCornerHit.h"

namespace {
struct Size {
  int w, h;
};
// Logical sizes of the four orientations: portrait, landscape (both), inverted portrait.
constexpr Size kSizes[] = {{480, 800}, {800, 480}, {480, 800}, {800, 480}};
}  // namespace

TEST(CornerBookmark, RibbonCentreHitsInEveryOrientation) {
  for (const Size& s : kSizes) {
    // The ribbon is 26x40 at (w-49, 36).
    EXPECT_TRUE(rs::cornerBookmarkHit(s.w, s.h, s.w - 36, 56)) << s.w << "x" << s.h;
    EXPECT_TRUE(rs::cornerBookmarkHit(s.w, s.h, s.w - 1, 0));
    EXPECT_TRUE(rs::cornerBookmarkHit(s.w, s.h, s.w - 90, 100));
  }
}

TEST(CornerBookmark, OutsideTheCornerMisses) {
  for (const Size& s : kSizes) {
    EXPECT_FALSE(rs::cornerBookmarkHit(s.w, s.h, s.w / 2, 56));
    EXPECT_FALSE(rs::cornerBookmarkHit(s.w, s.h, s.w - 36, rs::kCornerZoneH));
    EXPECT_FALSE(rs::cornerBookmarkHit(s.w, s.h, s.w - rs::kCornerZoneW - 1, 56));
    EXPECT_FALSE(rs::cornerBookmarkHit(s.w, s.h, 20, 56));
    EXPECT_FALSE(rs::cornerBookmarkHit(s.w, s.h, s.w - 36, s.h - 20));
  }
}
