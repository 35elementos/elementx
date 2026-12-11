// Host-preview replacement for the clipping store: the Destaques list reads CLIPPINGS only through
// isLoaded / clippingCount / clippingAt / readClippingPreview, so a fake in-memory book is enough.
#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#define private public
#include "ClippingStore.h"
#undef private

ClippingStore ClippingStore::instance;

static std::vector<Clipping> g_clips;
static std::vector<std::string> g_texts;

void previewAddClipping(const char* chapter, unsigned page, const char* text) {
  Clipping c;
  c.startPage = static_cast<uint16_t>(page - 1);
  c.endPage = c.startPage;
  std::strncpy(c.chapterTitle, chapter, CLIPPING_CHAPTER_TITLE_MAX - 1);
  g_clips.push_back(c);
  g_texts.emplace_back(text);
  ClippingStore& s = ClippingStore::getInstance();
  s.loaded = true;
  s.clippingSize = g_clips.size();
}

const Clipping* ClippingStore::clippingAt(size_t index) const { return index < g_clips.size() ? &g_clips[index] : nullptr; }

bool ClippingStore::readClippingPreview(size_t index, char* out, size_t outSize, size_t& outLength) const {
  outLength = 0;
  if (index >= g_texts.size() || outSize < 4) return false;
  const std::string& t = g_texts[index];
  size_t n = std::min(t.size(), outSize - 4);
  const bool cut = n < t.size();
  if (cut) {  // UTF-8 safe: never end inside a multi-byte sequence
    while (n > 0 && (static_cast<unsigned char>(t[n]) & 0xC0) == 0x80) --n;
  }
  std::memcpy(out, t.data(), n);
  if (cut) {
    std::memcpy(out + n, "\xe2\x80\xa6", 3);
    n += 3;
  }
  out[n] = '\0';
  outLength = n;
  return true;
}
