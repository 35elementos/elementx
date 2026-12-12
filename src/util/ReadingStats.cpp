#include "ReadingStats.h"

#include <HalClock.h>
#include <HalStorage.h>

#include <ctime>

namespace readingstats {
namespace {
constexpr const char* kPath = "/.crosspoint/stats.bin";
Data g;
bool loaded = false, dirty = false;
uint32_t lastMs = 0;
bool active = false;

void load() {
  if (loaded) return;
  loaded = true;
  HalFile f;
  if (!Storage.openFileForRead("STAT", kPath, f)) return;
  Data tmp;
  if (f.read(&tmp, sizeof(tmp)) == static_cast<int>(sizeof(tmp)) && tmp.magic == kMagic) g = tmp;
  f.close();
}

void save() {
  if (!dirty) return;
  Storage.mkdir("/.crosspoint");
  HalFile f;
  if (!Storage.openFileForWrite("STAT", kPath, f)) return;
  f.write(&g, sizeof(g));
  f.close();
  dirty = false;
}

// Days since 1970-01-01 for a civil date (Howard Hinnant's days_from_civil).
int32_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int32_t>(doe) - 719468;
}
}  // namespace

int32_t today() {
  struct tm t{};
  if (!halClock.isAvailable() || !halClock.localTime(t) || t.tm_year < 125) return kNoDay;
  return daysFromCivil(t.tm_year + 1900, static_cast<unsigned>(t.tm_mon + 1), static_cast<unsigned>(t.tm_mday));
}

const Data& data() {
  load();
  return g;
}

void beginSession(uint32_t nowMs) {
  load();
  lastMs = nowMs;
  active = true;
}

void notePage(const char* bookPath, const char* title, bool forward, uint32_t nowMs) {
  if (!active) beginSession(nowMs);
  const uint32_t secs = clampGap(nowMs - lastMs);
  lastMs = nowMs;
  add(g, today(), hashPath(bookPath), title, forward ? 1 : 0, secs);
  dirty = true;
}

void noteFinished(const char* bookPath, const char* title) {
  load();
  if (markFinished(g, hashPath(bookPath), title)) dirty = true;
}

void endSession(const char* bookPath, const char* title, uint32_t nowMs) {
  if (active) {
    const uint32_t secs = clampGap(nowMs - lastMs);
    if (secs > 0) {
      add(g, today(), hashPath(bookPath), title, 0, secs);
      dirty = true;
    }
  }
  active = false;  // the next turn (after sleep or reopening) starts a fresh gap
  save();
}

}  // namespace readingstats
