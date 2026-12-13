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
#include <BitmapHelpers.h>
#include <PngToBmpConverter.h>
#include <Txt.h>
#ifndef ELEMENTX_HOST_PREVIEW
#include <Epub/converters/JpegToFramebufferConverter.h>
#include <Epub/converters/PngToFramebufferConverter.h>
#endif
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

#ifndef ELEMENTX_HOST_PREVIEW
// Owner: the lock screen must look like the image viewer. Same pipeline: the framebuffer decoders (fine 4x4 ordered
// dither over the 4 panel grays), written as a screen-sized 2-bit BMP that the sleep screen draws as is.
bool screenBmpLikeViewer(GfxRenderer& r, const std::string& src, const std::string& dst, bool crop) {
  const bool jpeg = FsHelpers::hasJpgExtension(src);
  JpegToFramebufferConverter jpegDecoder;
  PngToFramebufferConverter pngDecoder;
  ImageToFramebufferDecoder& decoder =
      jpeg ? static_cast<ImageToFramebufferDecoder&>(jpegDecoder) : static_cast<ImageToFramebufferDecoder&>(pngDecoder);
  ImageDimensions dim;
  if (!decoder.getDimensions(src, dim) || dim.width <= 0 || dim.height <= 0) return false;
  const int sw = r.getScreenWidth(), sh = r.getScreenHeight();
  const float ratio = static_cast<float>(dim.width) / dim.height;
  const float screenRatio = static_cast<float>(sw) / sh;
  RenderConfig cfg{0, 0, sw, sh};
  cfg.useExactDimensions = true;
  if (crop) {
    if (ratio > screenRatio) cfg.sourceCropX = 1.0f - screenRatio / ratio;
    else cfg.sourceCropY = 1.0f - ratio / screenRatio;
  } else if (ratio > screenRatio) {
    cfg.maxHeight = std::max(1, std::min(sh, static_cast<int>(sw / ratio + 0.5f)));
  } else {
    cfg.maxWidth = std::max(1, std::min(sw, static_cast<int>(sh * ratio + 0.5f)));
  }
  const int iw = cfg.maxWidth, ih = cfg.maxHeight;
  const int ox = (sw - iw) / 2, oy = (sh - ih) / 2;
  const std::string pxc = dst + ".pxc";
  Storage.remove(pxc.c_str());
  cfg.cachePath = pxc;
  r.clearScreen();
  bool cacheWritten = true;
  bool ok = jpeg ? jpegDecoder.decodeToFramebuffer(src, r, cfg, cacheWritten) : pngDecoder.decodeToFramebuffer(src, r, cfg);
  ok = ok && cacheWritten;
  r.clearScreen();
  HalFile in, out;
  const size_t inRow = (iw + 3) / 4;
  const size_t outRow = (sw + 15) / 16 * 4;
  uint16_t w = 0, h = 0;
  ok = ok && Storage.openFileForRead("WLP", pxc, in) && in.read(&w, 2) == 2 && in.read(&h, 2) == 2 && w == iw &&
       h == ih && in.size() == 4 + inRow * ih;
  std::vector<uint8_t> src2(inRow), row(outRow);
  if (ok && Storage.openFileForWrite("WLP", dst, out)) {
    static constexpr uint8_t kPalette[] = {0, 0, 0, 0, 85, 85, 85, 0, 170, 170, 170, 0, 255, 255, 255, 0};
    BmpHeader header;
    createBmpHeader(&header, sw, sh, BmpRowOrder::TopDown);
    header.infoHeader.biBitCount = 2;
    header.infoHeader.biClrUsed = header.infoHeader.biClrImportant = 4;
    header.infoHeader.biSizeImage = outRow * sh;
    header.fileHeader.bfOffBits = sizeof(header) - sizeof(header.colors) + sizeof(kPalette);
    header.fileHeader.bfSize = header.fileHeader.bfOffBits + header.infoHeader.biSizeImage;
    ok = out.write(&header, sizeof(header) - sizeof(header.colors)) == sizeof(header) - sizeof(header.colors) &&
         out.write(kPalette, sizeof(kPalette)) == sizeof(kPalette);
    for (int y = 0; ok && y < sh; ++y) {
      const bool inside = y >= oy && y < oy + ih;
      if (inside) ok = in.read(src2.data(), inRow) == static_cast<int>(inRow);
      std::fill(row.begin(), row.end(), 0xFF);  // white margins (index 3)
      if (inside) {
        for (int x = 0; x < iw; ++x) {
          const uint8_t v = (src2[x >> 2] >> (6 - 2 * (x & 3))) & 3;
          const int dx = ox + x;
          const int sh2 = 6 - 2 * (dx & 3);
          row[dx >> 2] = static_cast<uint8_t>((row[dx >> 2] & ~(3 << sh2)) | (v << sh2));
        }
      }
      ok = ok && out.write(row.data(), outRow) == static_cast<int>(outRow);
    }
    ok = out.close() && ok;
  } else {
    ok = false;
  }
  in.close();
  Storage.remove(pxc.c_str());
  return ok;
}

GfxRenderer* g_sleepRenderer = nullptr;
#endif

// BMP to draw as thumbnail / sleep image for a custom file; converts JPG/PNG on first use.
std::string derived(const std::string& path, bool thumb) {
  if (FsHelpers::hasBmpExtension(path)) return Storage.exists(path.c_str()) ? path : "";
#ifdef ELEMENTX_HOST_PREVIEW
  return "";
#else
  const std::string dst = cachePathFor(thumb ? "wpt2_" : "wps3_", path);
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
    if (g_sleepRenderer) {
      ok = screenBmpLikeViewer(*g_sleepRenderer, path, tmp, crop);
    } else {
      // No renderer to decode with: the plain 4-gray conversion as a fallback.
      g_bitmapFlatGray = true;
      ok = Txt::convertCoverImageToBmp(path, tmp, 0, crop, false);
      g_bitmapFlatGray = false;
    }
  }
  ok = ok && Storage.rename(tmp.c_str(), dst.c_str());
  if (!ok) {
    Storage.remove(tmp.c_str());
    return "";
  }
  return dst;
#endif
}

// Draws a BMP into the box on the 1-bit UI: area-averaged from the source grays, then Floyd-Steinberg error diffusion,
// so photos keep soft tonal transitions (a fine grain) instead of an ordered cross-hatch pattern. cover = fill the box
// and crop the overflow; otherwise fit inside it. 8-bit BMPs (the store's photos) are read raw, at full tonal range.
void drawDiffused(const GfxRenderer& r, const std::string& bmpPath, int x, int y, int cw, int ch, bool cover) {
  if (bmpPath.empty() || cw <= 0 || ch <= 0) return;
  HalFile f;
  if (!Storage.openFileForRead("WLP", bmpPath, f)) return;
  uint8_t hdr[54] = {};
  if (f.read(hdr, sizeof(hdr)) != static_cast<int>(sizeof(hdr)) || hdr[0] != 'B' || hdr[1] != 'M') {
    f.close();
    return;
  }
  auto le32 = [&](int o) {
    return static_cast<uint32_t>(hdr[o]) | hdr[o + 1] << 8 | hdr[o + 2] << 16 | static_cast<uint32_t>(hdr[o + 3]) << 24;
  };
  const int bpp = hdr[28] | hdr[29] << 8;
  const bool raw = bpp == 8 && le32(30) == 0;
  int W = 0, H = 0;
  bool topDown = false;
  uint8_t lumTab[256];
  std::vector<uint8_t> row;
  Bitmap bmp(f);
  if (raw) {
    W = static_cast<int32_t>(le32(18));
    const int32_t hs = static_cast<int32_t>(le32(22));
    topDown = hs < 0;
    H = topDown ? -hs : hs;
    uint32_t colors = le32(46);
    if (colors == 0 || colors > 256) colors = 256;
    for (int i = 0; i < 256; ++i) lumTab[i] = static_cast<uint8_t>(i);
    if (!f.seek(14 + le32(14))) W = 0;
    for (uint32_t i = 0; W > 0 && i < colors; ++i) {
      uint8_t q[4];
      if (f.read(q, 4) != 4) W = 0;
      lumTab[i] = static_cast<uint8_t>((77u * q[2] + 150u * q[1] + 29u * q[0]) >> 8);
    }
    if (W <= 0 || W > 2048 || H <= 0 || H > 4096 || !f.seek(le32(10))) W = 0;
    row.resize((W + 3) & ~3);
  } else {
    if (!f.seek(0) || bmp.parseHeaders() != BmpReaderError::Ok) W = 0;
    else {
      W = bmp.getWidth();
      H = bmp.getHeight();
      topDown = bmp.isTopDown();
      row.resize((W + 3) / 4 + bmp.getRowBytes() + 4);
    }
  }
  if (W <= 0 || H <= 0) {
    f.close();
    return;
  }
  if (!cover) {  // fit: shrink the box to the image's shape, then fill it exactly
    const float k = std::min(static_cast<float>(cw) / W, static_cast<float>(ch) / H);
    const int fw = std::max(1, static_cast<int>(W * k)), fh = std::max(1, static_cast<int>(H * k));
    x += (cw - fw) / 2;
    y += (ch - fh) / 2;
    cw = fw;
    ch = fh;
  }
  auto readRow = [&]() {
    if (raw) return f.read(row.data(), row.size()) == static_cast<int>(row.size());
    return bmp.readNextRow(row.data(), row.data() + (W + 3) / 4) == BmpReaderError::Ok;
  };
  auto lum = [&](int sx) {
    return raw ? static_cast<int>(lumTab[row[sx]]) : static_cast<int>((row[sx >> 2] >> (6 - ((sx & 3) * 2))) & 3) * 85;
  };

  const float s = std::max(static_cast<float>(cw) / W, static_cast<float>(ch) / H);
  const float ox = (W - cw / s) / 2, oy = (H - ch / s) / 2;
  std::vector<uint32_t> acc(cw);
  std::vector<uint16_t> cnt(cw);
  std::vector<int16_t> line(cw);
  std::vector<int16_t> e0(cw + 2), e1(cw + 2);
  int emitted = 0;
  // One output row: diffuse its error into the next row emitted (rows come in scan order, up or down).
  auto emit = [&](int dy) {
    const bool rtl = (emitted++ & 1) != 0;  // serpentine scan avoids directional streaks
    const int dir = rtl ? -1 : 1;
    for (int k = 0; k < cw; ++k) {
      const int dx = rtl ? cw - 1 - k : k;
      const int v = line[dx] + e0[dx + 1];
      const int out = v < 128 ? 0 : 255;
      const int err = v - out;
      if (out == 0) r.drawPixel(x + dx, y + dy);
      e0[dx + 1 + dir] += err * 7 / 16;
      e1[dx + 1 - dir] += err * 3 / 16;
      e1[dx + 1] += err * 5 / 16;
      e1[dx + 1 + dir] += err / 16;
    }
    std::swap(e0, e1);
    std::fill(e1.begin(), e1.end(), 0);
  };
  int cur = -1;
  auto flush = [&] {
    if (cur < 0) return;
    for (int dx = 0; dx < cw; ++dx) {
      line[dx] = cnt[dx] ? static_cast<int16_t>(acc[dx] / cnt[dx]) : 255;
      acc[dx] = 0;
      cnt[dx] = 0;
    }
    emit(cur);
  };
  for (int i = 0; i < H; ++i) {
    if (!readRow()) break;
    const int sy = topDown ? i : H - 1 - i;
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
      const int lo = std::max(d0, 0), hi = std::min(std::max(d1 - 1, d0), ch - 1);
      for (int k = 0; k <= hi - lo; ++k) {
        const int d = topDown ? lo + k : hi - k;
        for (int dx = 0; dx < cw; ++dx) line[dx] = static_cast<int16_t>(lum(std::clamp(static_cast<int>(ox + (dx + 0.5f) / s), 0, W - 1)));
        emit(d);
      }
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

bool customActive() { return useCustom(); }

std::string customPath(int index) {
  if (!useCustom()) return "";
  const auto sel = selection();
  return index >= 0 && index < static_cast<int>(sel.size()) ? sel[index] : "";
}

bool ownedFile(const std::string& path) {
  const std::string dir = std::string(kUploadDir) + "/";
  return path.compare(0, dir.size(), dir) == 0;
}

void deleteImage(const std::string& path) {
  if (path.empty()) return;
  // Cache names are keyed on the file size, so work them out before the file goes away.
  for (const char* prefix : {"wpt2_", "wps3_", "wps2_", "wps_"}) {
    const std::string cached = cachePathFor(prefix, path);
    if (Storage.exists(cached.c_str())) Storage.remove(cached.c_str());
  }
  removeFromSelection(path);
  if (ownedFile(path) && Storage.exists(path.c_str())) Storage.remove(path.c_str());
  SETTINGS.wallpaperLast = 255;
  SETTINGS.saveToFile();
}

int activeCount() { return useCustom() ? static_cast<int>(selection().size()) : kBuiltinCount; }

void drawThumb(const GfxRenderer& r, const std::string& path, int x, int y, int w, int h) {
  drawDiffused(r, derived(path, true), x, y, w, h, true);
}

void drawBuiltinThumb(const GfxRenderer& r, int index, int x, int y, int w, int h) {
  drawDiffused(r, builtinBmp(index), x, y, w, h, true);
}

std::string pickForSleep(GfxRenderer& r) {
#ifndef ELEMENTX_HOST_PREVIEW
  g_sleepRenderer = &r;
  struct Reset { ~Reset() { g_sleepRenderer = nullptr; } } reset;
#else
  (void)r;
#endif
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

bool drawFull(GfxRenderer& r, int index) {
#ifndef ELEMENTX_HOST_PREVIEW
  g_sleepRenderer = &r;
  struct Reset { ~Reset() { g_sleepRenderer = nullptr; } } reset;
#endif
  const int n = activeCount();
  if (n <= 0) return false;
  const int idx = index >= 0 && index < n ? index : SETTINGS.wallpaperLast < n ? SETTINGS.wallpaperLast : 0;
  std::string p = bmpOfActive(idx);
  if (p.empty()) p = builtinBmp(0);
  if (p.empty()) return false;
  drawDiffused(r, p, 0, 0, r.getScreenWidth(), r.getScreenHeight(), false);
  return true;
}

}  // namespace wallpaper
