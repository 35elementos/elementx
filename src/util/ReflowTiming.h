#pragma once
// Stopwatch for the reader's font-size change (Fonte sheet / pinch), from the last tap to the new page on screen.
// Diagnostic for test builds: the result is shown in Ajustes > Sobre > Sobre o aparelho.
#include <cstdint>
#include <string>

namespace reflowtiming {
struct Marks {
  bool active = false;
  uint32_t tap = 0;        // last size tap (debounce start)
  uint32_t commit = 0;     // debounce over: re-pagination starts
  uint32_t applied = 0;    // settings saved, font loaded, old layout released
  uint32_t renderStart = 0;
  uint32_t loaded = 0;     // layout cache checked
  uint32_t built = 0;      // laid out up to the reading position
  uint32_t drawn = 0;      // page drawn into the framebuffer
  uint32_t progress = 0;   // reading progress saved
  uint32_t shown = 0;      // refresh pushed
  bool cacheHit = false;
  int pages = 0;
};
inline Marks marks;
struct Result {
  bool valid = false;
  uint32_t total = 0, wait = 0, apply = 0, queue = 0, load = 0, build = 0, draw = 0, progress = 0, refresh = 0;
  bool cacheHit = false;
  int pages = 0;
};
inline Result last;
inline void finish(uint32_t now) {
  Marks& m = marks;
  if (!m.active) return;
  m.active = false;
  m.shown = now;
  if (m.renderStart == 0) m.renderStart = m.loaded = m.applied;  // no new section (layout unchanged)
  if (m.built == 0) m.built = m.loaded;
  if (m.progress == 0) m.progress = m.drawn;
  Result r;
  r.valid = true;
  const uint32_t t0 = m.tap ? m.tap : m.commit;
  r.total = now - t0;
  r.wait = m.commit - t0;
  r.apply = m.applied - m.commit;
  r.queue = m.renderStart > m.applied ? m.renderStart - m.applied : 0;
  r.load = m.loaded - m.renderStart;
  r.build = m.built - m.loaded;
  r.draw = m.drawn - m.built;
  r.progress = m.progress - m.drawn;
  r.refresh = now - m.progress;
  r.cacheHit = m.cacheHit;
  r.pages = m.pages;
  last = r;
}
}  // namespace reflowtiming
