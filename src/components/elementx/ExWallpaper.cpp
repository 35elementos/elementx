#include "ExWallpaper.h"

#include <Bitmap.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstring>
#include <functional>

#include "CrossPointSettings.h"
#include "ExBuiltinWallpapers.h"
#ifndef ELEMENTX_HOST_PREVIEW
#include <JpegToBmpConverter.h>
#include <Memory.h>
#include <PNGdec.h>
#include <PngToBmpConverter.h>
#include <Txt.h>
#endif

namespace wallpaper {
namespace {

constexpr int kThumbW = 232, kThumbH = 232;
constexpr char kListFile[] = "/.crosspoint/wallpapers.txt";
constexpr int kMaxSelection = 60;
const char* const kNames[kBuiltinCount] = {"Flux", "Axis", "Contour", "Arch", "Orbit", "Intersections"};
static_assert(kBuiltinWallpapers == kBuiltinCount, "assets/wallpapers count must match kBuiltinCount");

std::string builtinPath(int i) { return std::string("/.crosspoint/wpx_") + std::to_string(i) + ".bmp"; }

uint32_t sizeOf(const std::string& path) {
  HalFile f;
  if (!Storage.openFileForRead("WLP", path, f)) return 0;
  const uint32_t s = static_cast<uint32_t>(f.size());
  f.close();
  return s;
}

#ifndef ELEMENTX_HOST_PREVIEW
void writeLE(HalFile& f, uint32_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) f.write(static_cast<uint8_t>(v >> (8 * i)));
}

int pngRow(PNGDRAW* d) {
  HalFile* f = static_cast<HalFile*>(d->pUser);
  f->write(d->pPixels, 120);  // 480 px at 2 bits: palette index == gray level
  return 1;
}

// Decodes the embedded PNG into a top-down 2-bit BMP (palette 0/85/170/255) on the SD.
bool buildBuiltin(int i, const std::string& path) {
  Storage.ensureDirectoryExists("/.crosspoint");
  const std::string tmp = path + ".tmp";
  HalFile out;
  if (!Storage.openFileForWrite("WLP", tmp, out)) return false;
  const uint32_t pix = 120u * 800u;
  const uint8_t hdr[2] = {'B', 'M'};
  out.write(hdr, 2);
  writeLE(out, 54 + 16 + pix, 4);
  writeLE(out, 0, 4);
  writeLE(out, 54 + 16, 4);
  writeLE(out, 40, 4);
  writeLE(out, 480, 4);
  writeLE(out, static_cast<uint32_t>(-800), 4);
  writeLE(out, 1, 2);
  writeLE(out, 2, 2);
  writeLE(out, 0, 4);
  writeLE(out, pix, 4);
  writeLE(out, 2835, 4);
  writeLE(out, 2835, 4);
  writeLE(out, 4, 4);
  writeLE(out, 4, 4);
  for (int g = 0; g < 4; ++g) writeLE(out, (g * 85u) | (g * 85u) << 8 | (g * 85u) << 16, 4);
  bool ok = false;
  auto png = makeUniqueNoThrow<PNG>();
  if (png) {
    if (png->openFLASH(const_cast<uint8_t*>(kWallpaperData[i]), static_cast<int>(kWallpaperLen[i]), pngRow) == PNG_SUCCESS &&
        png->getWidth() == 480 && png->getHeight() == 800 && png->getBpp() == 2) {
      ok = png->decode(&out, 0) == PNG_SUCCESS;
    }
    png->close();
  }
  ok = out.close() && ok;
  ok = ok && Storage.rename(tmp.c_str(), path.c_str());
  if (!ok) Storage.remove(tmp.c_str());
  return ok;
}
#endif

// BMP of built-in i (cached on the SD); "" when it cannot be prepared.
std::string builtinBmp(int i) {
  const std::string p = builtinPath(i);
  if (Storage.exists(p.c_str())) return p;
#ifdef ELEMENTX_HOST_PREVIEW
  return "";
#else
  return buildBuiltin(i, p) ? p : "";
#endif
}

std::string cachePathFor(const char* prefix, const std::string& path) {
  const std::string key = path + '|' + std::to_string(sizeOf(path));
  return std::string("/.crosspoint/") + prefix + std::to_string(std::hash<std::string>{}(key)) + ".bmp";
}

// BMP to draw as thumbnail / sleep image for a custom file; converts JPG/PNG on first use.
std::string derived(const std::string& path, bool thumb) {
  if (FsHelpers::hasBmpExtension(path)) return Storage.exists(path.c_str()) ? path : "";
#ifdef ELEMENTX_HOST_PREVIEW
  return "";
#else
  const std::string dst = cachePathFor(thumb ? "wpt2_" : "wps_", path);
  if (Storage.exists(dst.c_str())) return dst;
  if (!Storage.exists(path.c_str())) return "";
  Storage.ensureDirectoryExists("/.crosspoint");
  const std::string tmp = dst + ".tmp";
  bool ok = false;
  if (thumb) {
    HalFile in, out;
    if (Storage.openFileForRead("WLP", path, in) && Storage.openFileForWrite("WLP", tmp, out)) {
      ok = FsHelpers::hasPngExtension(path) ? PngToBmpConverter::pngFileToBmpStreamWithSize(in, out, kThumbW, kThumbH)
                                            : JpegToBmpConverter::jpegFileToBmpStreamWithSize(in, out, kThumbW, kThumbH);
    }
    in.close();
    out.close();
  } else {
    const bool crop = SETTINGS.sleepScreenCoverMode == CrossPointSettings::SLEEP_SCREEN_COVER_MODE::CROP;
    ok = Txt::convertCoverImageToBmp(path, tmp, 0, crop, false);
  }
  ok = ok && Storage.rename(tmp.c_str(), dst.c_str());
  if (!ok) {
    Storage.remove(tmp.c_str());
    return "";
  }
  return dst;
#endif
}

void drawBmpFit(const GfxRenderer& r, const std::string& bmpPath, int x, int y, int w, int h, bool allowUpscale) {
  if (bmpPath.empty()) return;
  HalFile f;
  if (!Storage.openFileForRead("WLP", bmpPath, f)) return;
  Bitmap bmp(f);
  if (bmp.parseHeaders() == BmpReaderError::Ok && bmp.getWidth() > 0 && bmp.getHeight() > 0) {
    float s = std::min(static_cast<float>(w) / bmp.getWidth(), static_cast<float>(h) / bmp.getHeight());
    if (!allowUpscale) s = std::min(1.0f, s);
    const int dw = static_cast<int>(bmp.getWidth() * s), dh = static_cast<int>(bmp.getHeight() * s);
    r.drawBitmap(bmp, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh);
  }
  f.close();
}

// Fills the box with the bitmap (same aspect scales exactly; others centre-cropped), area-averaged and ordered-dithered
// from the source grays so thin detail stays visible on the 1-bit UI.
void drawFillDithered(const GfxRenderer& r, const std::string& bmpPath, int x, int y, int cw, int ch) {
  static const uint8_t kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  if (bmpPath.empty()) return;
  HalFile f;
  if (!Storage.openFileForRead("WLP", bmpPath, f)) return;
  Bitmap bmp(f);
  if (bmp.parseHeaders() != BmpReaderError::Ok || bmp.getWidth() <= 0 || bmp.getHeight() <= 0) {
    f.close();
    return;
  }
  const int W = bmp.getWidth(), H = bmp.getHeight();
  const float s = std::max(static_cast<float>(cw) / W, static_cast<float>(ch) / H);
  const float ox = (W - cw / s) / 2, oy = (H - ch / s) / 2;
  std::vector<uint8_t> row((W + 3) / 4 + bmp.getRowBytes() + 4);
  std::vector<uint32_t> acc(cw);
  std::vector<uint16_t> cnt(cw);
  int cur = -1;
  auto put = [&](int dx, int dy, int v) {
    if (v < kBayer[(dy & 3) * 4 + (dx & 3)] * 16 + 8) r.drawPixel(x + dx, y + dy);
  };
  auto flush = [&] {
    if (cur < 0) return;
    for (int dx = 0; dx < cw; ++dx) {
      if (cnt[dx]) put(dx, cur, static_cast<int>(acc[dx] / cnt[dx]));
      acc[dx] = 0;
      cnt[dx] = 0;
    }
  };
  auto lum = [&](int sx) { return static_cast<int>((row[sx >> 2] >> (6 - ((sx & 3) * 2))) & 3) * 85; };
  for (int i = 0; i < H; ++i) {
    if (bmp.readNextRow(row.data(), row.data() + (W + 3) / 4) != BmpReaderError::Ok) break;
    const int sy = bmp.isTopDown() ? i : H - 1 - i;
    const int d0 = static_cast<int>(std::floor((sy - oy) * s));
    const int d1 = static_cast<int>(std::floor((sy + 1 - oy) * s));
    if (d1 <= 0 && d0 < 0) continue;
    if (d0 >= ch) continue;
    if (s <= 1.0f) {
      const int d = std::clamp(d0, 0, ch - 1);
      if (d != cur) {
        flush();
        cur = d;
      }
      const int a = std::max(0, static_cast<int>(std::ceil(ox))), b = std::min(W, static_cast<int>(std::floor(ox + cw / s)));
      for (int sx = a; sx < b; ++sx) {
        const int dx = std::clamp(static_cast<int>(std::floor((sx - ox) * s)), 0, cw - 1);
        acc[dx] += lum(sx);
        ++cnt[dx];
      }
    } else {
      for (int d = std::max(d0, 0); d <= std::min(std::max(d1 - 1, d0), ch - 1); ++d)
        for (int dx = 0; dx < cw; ++dx) put(dx, d, lum(std::clamp(static_cast<int>(ox + (dx + 0.5f) / s), 0, W - 1)));
    }
  }
  flush();
  f.close();
}

bool useCustom() { return SETTINGS.wallpaperMode == 1 && !selection().empty(); }

// BMP of entry idx in the active list.
std::string bmpOfActive(int idx) {
  if (useCustom()) {
    const auto sel = selection();
    if (idx < 0 || idx >= static_cast<int>(sel.size())) return "";
    return derived(sel[idx], false);
  }
  return idx >= 0 && idx < kBuiltinCount ? builtinBmp(idx) : "";
}

}  // namespace

const char* builtinName(int i) { return i >= 0 && i < kBuiltinCount ? kNames[i] : ""; }

std::string baseName(const std::string& path) {
  std::string n = path.substr(path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1);
  const size_t dot = n.rfind('.');
  if (dot != std::string::npos && dot > 0) n.resize(dot);
  return n;
}

static std::vector<std::string> readList() {
  std::vector<std::string> out;
  HalFile f;
  if (!Storage.openFileForRead("WLP", kListFile, f)) return out;
  std::string line;
  int c;
  while ((c = f.read()) >= 0) {
    if (c == '\n') {
      if (!line.empty()) out.push_back(line);
      line.clear();
    } else if (c != '\r') {
      line += static_cast<char>(c);
    }
  }
  if (!line.empty()) out.push_back(line);
  f.close();
  return out;
}

static void writeList(const std::vector<std::string>& v) {
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile f;
  if (!Storage.openFileForWrite("WLP", kListFile, f)) return;
  for (const auto& p : v) {
    f.write(reinterpret_cast<const uint8_t*>(p.data()), p.size());
    f.write('\n');
  }
  f.close();
}

std::vector<std::string> selection() {
  auto all = readList();
  all.erase(std::remove_if(all.begin(), all.end(), [](const std::string& p) { return !Storage.exists(p.c_str()); }), all.end());
  return all;
}

void addToSelection(const std::vector<std::string>& paths) {
  auto cur = readList();
  for (const auto& p : paths) {
    if (static_cast<int>(cur.size()) >= kMaxSelection) break;
    if (std::find(cur.begin(), cur.end(), p) == cur.end()) cur.push_back(p);
  }
  writeList(cur);
}

void removeFromSelection(const std::string& path) {
  auto cur = readList();
  cur.erase(std::remove(cur.begin(), cur.end(), path), cur.end());
  writeList(cur);
}

int activeCount() { return useCustom() ? static_cast<int>(selection().size()) : kBuiltinCount; }

void drawThumb(const GfxRenderer& r, const std::string& path, int x, int y, int w, int h) {
  drawFillDithered(r, derived(path, true), x, y, w, h);
}

void drawBuiltinThumb(const GfxRenderer& r, int index, int x, int y, int w, int h) {
  drawFillDithered(r, builtinBmp(index), x, y, w, h);
}

std::string pickForSleep() {
  const int n = activeCount();
  if (n <= 0) return "";
  int idx = SETTINGS.wallpaperLast < n ? SETTINGS.wallpaperLast : -1;
  if (idx < 0) idx = 0;
  else if (SETTINGS.wallpaperRotate) idx = (idx + 1) % n;
  // Skip entries that cannot be prepared (corrupt files); the built-ins are the last resort.
  for (int k = 0; k < n; ++k) {
    const int i = (idx + k) % n;
    const std::string p = bmpOfActive(i);
    if (!p.empty()) {
      SETTINGS.wallpaperLast = static_cast<uint8_t>(i);
      SETTINGS.saveToFile();
      return p;
    }
  }
  if (useCustom()) {
    const std::string p = builtinBmp(0);
    if (!p.empty()) return p;
  }
  return "";
}

bool drawFull(const GfxRenderer& r, int index) {
  const int n = activeCount();
  if (n <= 0) return false;
  const int idx = index >= 0 && index < n ? index : SETTINGS.wallpaperLast < n ? SETTINGS.wallpaperLast : 0;
  std::string p = bmpOfActive(idx);
  if (p.empty()) p = builtinBmp(0);
  if (p.empty()) return false;
  drawBmpFit(r, p, 0, 0, r.getScreenWidth(), r.getScreenHeight(), true);
  return true;
}

}  // namespace wallpaper
