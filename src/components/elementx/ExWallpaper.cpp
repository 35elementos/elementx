#include "ExWallpaper.h"

#include <Bitmap.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>

#include <algorithm>
#include <cstdio>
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

constexpr int kThumbW = 196, kThumbH = 118;
constexpr char kListFile[] = "/.crosspoint/wallpapers.txt";
constexpr int kMaxSelection = 60;
const char* const kNames[kBuiltinCount] = {"Samambaia", "Renda portuguesa", "Fronde", "Cascata"};

std::string builtinPath(int i) { return std::string("/.crosspoint/wpd_") + std::to_string(i) + ".bmp"; }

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
  const std::string dst = cachePathFor(thumb ? "wpt_" : "wps_", path);
  if (Storage.exists(dst.c_str())) return dst;
  if (!Storage.exists(path.c_str())) return "";
  Storage.ensureDirectoryExists("/.crosspoint");
  const std::string tmp = dst + ".tmp";
  bool ok = false;
  if (thumb) {
    HalFile in, out;
    if (Storage.openFileForRead("WLP", path, in) && Storage.openFileForWrite("WLP", tmp, out)) {
      ok = FsHelpers::hasPngExtension(path) ? PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(in, out, kThumbW, kThumbH)
                                            : JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(in, out, kThumbW, kThumbH);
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
  drawBmpFit(r, derived(path, true), x, y, w, h, false);
}

void drawBuiltinThumb(const GfxRenderer& r, int index, int x, int y, int w, int h) {
  drawBmpFit(r, builtinBmp(index), x, y, w, h, false);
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

bool drawFull(const GfxRenderer& r) {
  const int n = activeCount();
  if (n <= 0) return false;
  const int idx = SETTINGS.wallpaperLast < n ? SETTINGS.wallpaperLast : 0;
  std::string p = bmpOfActive(idx);
  if (p.empty()) p = builtinBmp(0);
  if (p.empty()) return false;
  drawBmpFit(r, p, 0, 0, r.getScreenWidth(), r.getScreenHeight(), true);
  return true;
}

}  // namespace wallpaper
