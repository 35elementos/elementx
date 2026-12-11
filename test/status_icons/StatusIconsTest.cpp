#include <gtest/gtest.h>

#include "src/components/elementx/StatusIcons.h"

using ex::RadioIcon;

TEST(StatusIcons, WifiHiddenWhenRadioOff) { EXPECT_EQ(ex::wifiIconState(false, false), RadioIcon::Hidden); }
TEST(StatusIcons, WifiOutlinedWhileConnecting) { EXPECT_EQ(ex::wifiIconState(true, false), RadioIcon::Searching); }
TEST(StatusIcons, WifiFullWhenConnected) {
  EXPECT_EQ(ex::wifiIconState(true, true), RadioIcon::Linked);
  EXPECT_EQ(ex::wifiIconState(false, true), RadioIcon::Linked);
}
TEST(StatusIcons, BleStates) {
  EXPECT_EQ(ex::bleIconState(false, true, false, true), RadioIcon::Hidden);
  EXPECT_EQ(ex::bleIconState(true, false, false, false), RadioIcon::Hidden);
  EXPECT_EQ(ex::bleIconState(true, true, false, false), RadioIcon::Searching);
  EXPECT_EQ(ex::bleIconState(true, false, true, false), RadioIcon::Searching);
  EXPECT_EQ(ex::bleIconState(true, true, false, true), RadioIcon::Linked);
}
TEST(StatusIcons, SignatureChangesOnEveryTransition) {
  const RadioIcon all[] = {RadioIcon::Hidden, RadioIcon::Searching, RadioIcon::Linked};
  for (auto a : all)
    for (auto b : all)
      for (auto c : all)
        for (auto d : all)
          EXPECT_EQ(ex::radioSignature(a, b) == ex::radioSignature(c, d), a == c && b == d);
}
