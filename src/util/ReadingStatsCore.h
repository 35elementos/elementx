#pragma once

#include <cstdint>
#include <cstring>

// Reading statistics, pure data and rules (no I/O, no clock): the device side lives in ReadingStats.cpp.
// Pages count forward page turns; time counts the gap since the previous turn, capped so a book left open does not
// keep counting. Days are local days since 1970-01-01, or kNoDay when the clock is not set (totals still count).
namespace readingstats {

constexpr int kDays = 7;    // daily history kept for the 7-day chart
constexpr int kBooks = 8;   // books kept for "Por livro" (least recently read is dropped)
constexpr int kTitleLen = 48;
constexpr int32_t kNoDay = -1;
constexpr uint32_t kMaxGapSeconds = 180;  // longest time one page may add
constexpr uint32_t kMagic = 0x53545831;   // "STX1"

struct Day {
  int32_t day = kNoDay;
  uint32_t pages = 0;
  uint32_t secs = 0;
};

struct Book {
  uint32_t id = 0;  // hash of the book path; 0 = empty slot
  uint32_t pages = 0;
  uint32_t secs = 0;
  uint32_t lastRead = 0;  // ordering stamp (Data::stamp), higher = more recent
  uint8_t finished = 0;
  char title[kTitleLen] = {};
};

struct Data {
  uint32_t magic = kMagic;
  uint32_t totalPages = 0;
  uint32_t totalSecs = 0;
  uint32_t finished = 0;
  uint32_t stamp = 0;
  int32_t lastDay = kNoDay;
  uint16_t streak = 0;
  uint16_t bestStreak = 0;
  Day days[kDays];  // most recent first
  Book books[kBooks];
};

inline uint32_t hashPath(const char* s) {
  uint32_t h = 2166136261u;  // FNV-1a
  for (; s && *s; ++s) h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
  return h ? h : 1;
}

inline Day* dayEntry(Data& d, int32_t day) {
  if (day == kNoDay) return nullptr;
  if (d.days[0].day == day) return &d.days[0];
  if (d.days[0].day != kNoDay && day < d.days[0].day) {  // clock went back: find it, else ignore
    for (auto& e : d.days)
      if (e.day == day) return &e;
    return nullptr;
  }
  for (int i = kDays - 1; i > 0; --i) d.days[i] = d.days[i - 1];
  d.days[0] = Day{};
  d.days[0].day = day;
  return &d.days[0];
}

inline Book& bookEntry(Data& d, uint32_t id, const char* title) {
  Book* slot = nullptr;
  for (auto& b : d.books)
    if (b.id == id) slot = &b;
  if (!slot) {
    slot = &d.books[0];
    for (auto& b : d.books) {
      if (b.id == 0) { slot = &b; break; }
      if (b.lastRead < slot->lastRead) slot = &b;
    }
    *slot = Book{};
    slot->id = id;
  }
  if (title && *title) {
    strncpy(slot->title, title, kTitleLen - 1);
    slot->title[kTitleLen - 1] = '\0';
  }
  slot->lastRead = ++d.stamp;
  return *slot;
}

inline void touchStreak(Data& d, int32_t day) {
  if (day == kNoDay || day == d.lastDay) return;
  d.streak = (d.lastDay != kNoDay && day == d.lastDay + 1) ? d.streak + 1 : 1;
  if (d.streak > d.bestStreak) d.bestStreak = d.streak;
  d.lastDay = day;
}

// Adds reading activity for one book.
inline void add(Data& d, int32_t day, uint32_t bookId, const char* title, uint32_t pages, uint32_t secs) {
  if (pages == 0 && secs == 0) return;
  d.totalPages += pages;
  d.totalSecs += secs;
  if (Day* e = dayEntry(d, day)) {
    e->pages += pages;
    e->secs += secs;
  }
  if (pages > 0) touchStreak(d, day);
  Book& b = bookEntry(d, bookId, title);
  b.pages += pages;
  b.secs += secs;
}

// Counts a book as finished once.
inline bool markFinished(Data& d, uint32_t bookId, const char* title) {
  Book& b = bookEntry(d, bookId, title);
  if (b.finished) return false;
  b.finished = 1;
  ++d.finished;
  return true;
}

// Streak as of `today`: it lapses once a whole day passes without reading.
inline int currentStreak(const Data& d, int32_t today) {
  if (d.lastDay == kNoDay || today == kNoDay) return d.streak;
  return today - d.lastDay <= 1 ? d.streak : 0;
}

// Pages / seconds of a given day (0 if not in the history).
inline const Day* findDay(const Data& d, int32_t day) {
  if (day == kNoDay) return nullptr;
  for (const auto& e : d.days)
    if (e.day == day) return &e;
  return nullptr;
}

inline uint32_t clampGap(uint32_t ms) {
  const uint32_t s = ms / 1000;
  return s > kMaxGapSeconds ? kMaxGapSeconds : s;
}

}  // namespace readingstats
