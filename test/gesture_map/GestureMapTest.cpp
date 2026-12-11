#include <gtest/gtest.h>

#include "src/GestureMap.h"

namespace {
struct Size {
  int w, h;
  const char* name;
};
// Logical sizes: portrait, 90 degrees, 270 degrees (landscape sizes are the same, the rotation is in the mapping).
constexpr Size kSizes[] = {{480, 800, "portrait"}, {800, 480, "90"}, {800, 480, "270"}};
}  // namespace

TEST(GestureMap, CornerTapBeatsEverythingInTheCorner) {
  for (const auto& s : kSizes) {
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, s.w - 36, 56), gesture::Zone::CornerBookmark) << s.name;
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, s.w - 1, 0), gesture::Zone::CornerBookmark) << s.name;
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, s.w - gesture::kCornerW, gesture::kCornerH - 1),
              gesture::Zone::CornerBookmark);
  }
}

TEST(GestureMap, PullDownNeverStartsInTheCorner) {
  for (const auto& s : kSizes) {
    EXPECT_FALSE(gesture::pullDownMayStart(s.w, s.h, s.w - 36, 20)) << s.name;
    EXPECT_FALSE(gesture::pullDownMayStart(s.w, s.h, s.w - 1, 0)) << s.name;
    EXPECT_TRUE(gesture::pullDownMayStart(s.w, s.h, s.w / 2, 10)) << s.name;
    EXPECT_TRUE(gesture::pullDownMayStart(s.w, s.h, s.w - gesture::kCornerW - 1, 10)) << s.name;
    EXPECT_FALSE(gesture::pullDownMayStart(s.w, s.h, s.w / 2, static_cast<int>(s.h * 0.14f) + 2)) << s.name;
  }
}

TEST(GestureMap, EdgeLightStripsDoNotOverlapThePullDownBand) {
  for (const auto& s : kSizes) {
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, 5, gesture::kEdgeTopPx - 1), gesture::DragStart::None) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, s.w - 5, gesture::kCornerH - 1), gesture::DragStart::None) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, s.w - 5, gesture::kEdgeTopPx), gesture::DragStart::EdgeRight) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, 5, s.h / 2), gesture::DragStart::EdgeLeft) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, s.w - 5, s.h / 2), gesture::DragStart::EdgeRight) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, s.w / 2, s.h / 2), gesture::DragStart::None) << s.name;
    EXPECT_EQ(gesture::edgeLightStart(s.w, s.h, s.w - 5, s.h - 5), gesture::DragStart::None) << s.name;
  }
}

TEST(GestureMap, DragStartPriorityAndTapZones) {
  for (const auto& s : kSizes) {
    EXPECT_EQ(gesture::classifyDragStart(s.w, s.h, s.w / 2, 5), gesture::DragStart::PullDown) << s.name;
    EXPECT_EQ(gesture::classifyDragStart(s.w, s.h, s.w - 5, 5), gesture::DragStart::None) << s.name;  // corner
    EXPECT_NE(gesture::classifyTap(s.w, s.h, s.w / 2, s.h - 20), gesture::Zone::CornerBookmark) << s.name;
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, s.w / 2, s.h / 2), gesture::Zone::CenterMenu) << s.name;
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, 10, s.h / 2), gesture::Zone::PageTap) << s.name;
    EXPECT_EQ(gesture::classifyTap(s.w, s.h, s.w - 10, s.h / 2), gesture::Zone::PageTap) << s.name;
  }
}

TEST(GestureMap, BottomSheetSwipe) {
  for (const auto& s : kSizes) {
    const int y0 = s.h - 20;
    EXPECT_TRUE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, y0, s.w / 2, y0 - 60)) << s.name;
    EXPECT_TRUE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, y0, s.w / 2 + 20, y0 - 60)) << s.name;
    EXPECT_FALSE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, y0, s.w / 2, y0 - 39)) << s.name;        // too short
    EXPECT_FALSE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, y0, s.w / 2 + 80, y0 - 50)) << s.name;   // horizontal swipe
    EXPECT_FALSE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, s.h - 81, s.w / 2, s.h - 200)) << s.name;  // starts above band
    EXPECT_FALSE(gesture::bottomSheetSwipe(s.w, s.h, s.w / 2, y0, s.w / 2, y0 + 60)) << s.name;        // downwards
  }
}
