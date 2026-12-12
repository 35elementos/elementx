#include <gtest/gtest.h>

#include "src/util/ReadingStatsCore.h"

using namespace readingstats;

TEST(ReadingStats, CountsPagesTimeAndDays) {
  Data d;
  add(d, 100, 7, "Livro", 1, 30);
  add(d, 100, 7, "Livro", 1, 40);
  add(d, 101, 7, "Livro", 1, 50);
  EXPECT_EQ(d.totalPages, 3u);
  EXPECT_EQ(d.totalSecs, 120u);
  ASSERT_NE(findDay(d, 100), nullptr);
  EXPECT_EQ(findDay(d, 100)->pages, 2u);
  EXPECT_EQ(findDay(d, 101)->secs, 50u);
  EXPECT_EQ(d.days[0].day, 101);
}

TEST(ReadingStats, StreakGrowsAndLapses) {
  Data d;
  add(d, 10, 1, "A", 1, 1);
  add(d, 11, 1, "A", 1, 1);
  add(d, 12, 1, "A", 1, 1);
  EXPECT_EQ(currentStreak(d, 12), 3);
  EXPECT_EQ(currentStreak(d, 13), 3);  // today not read yet: still alive
  EXPECT_EQ(currentStreak(d, 14), 0);
  add(d, 20, 1, "A", 1, 1);
  EXPECT_EQ(d.streak, 1);
  EXPECT_EQ(d.bestStreak, 3);
}

TEST(ReadingStats, TimeOnlyDoesNotStartStreak) {
  Data d;
  add(d, 10, 1, "A", 0, 60);
  EXPECT_EQ(d.streak, 0);
  EXPECT_EQ(d.totalSecs, 60u);
}

TEST(ReadingStats, NoClockStillCountsTotals) {
  Data d;
  add(d, kNoDay, 1, "A", 2, 10);
  EXPECT_EQ(d.totalPages, 2u);
  EXPECT_EQ(d.days[0].day, kNoDay);
  EXPECT_EQ(d.streak, 0);
}

TEST(ReadingStats, KeepsSevenDays) {
  Data d;
  for (int day = 1; day <= 10; ++day) add(d, day, 1, "A", 1, 1);
  EXPECT_EQ(d.days[0].day, 10);
  EXPECT_EQ(d.days[kDays - 1].day, 4);
  EXPECT_EQ(findDay(d, 3), nullptr);
}

TEST(ReadingStats, FinishedCountsOnce) {
  Data d;
  EXPECT_TRUE(markFinished(d, 5, "A"));
  EXPECT_FALSE(markFinished(d, 5, "A"));
  EXPECT_EQ(d.finished, 1u);
}

TEST(ReadingStats, DropsLeastRecentBook) {
  Data d;
  for (uint32_t id = 1; id <= kBooks; ++id) add(d, 1, id, "B", 1, 1);
  add(d, 1, 1, "B", 1, 1);           // book 1 becomes the most recent
  add(d, 1, 99, "Novo", 1, 1);       // evicts book 2
  bool has1 = false, has2 = false, has99 = false;
  for (const auto& b : d.books) {
    has1 |= b.id == 1;
    has2 |= b.id == 2;
    has99 |= b.id == 99;
  }
  EXPECT_TRUE(has1);
  EXPECT_FALSE(has2);
  EXPECT_TRUE(has99);
}

TEST(ReadingStats, GapIsCapped) {
  EXPECT_EQ(clampGap(45000), 45u);
  EXPECT_EQ(clampGap(3600000), kMaxGapSeconds);
}
