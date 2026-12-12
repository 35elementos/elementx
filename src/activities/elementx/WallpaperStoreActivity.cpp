#include "WallpaperStoreActivity.h"

// clang-format off
// HttpDownloader.h pulls Arduino/SdFat, whose macros collide with lwip's headers unless seen first.
#include "network/HttpDownloader.h"
// clang-format on

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <WiFi.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/elementx/ExWallpaper.h"

namespace {
// Catalogue on the project's gh-pages branch, served raw (works whether or not GitHub Pages is switched on).
constexpr char kBase[] = "https://raw.githubusercontent.com/35elementos/elementx/gh-pages/wallpapers/";
constexpr char kThumbDir[] = "/.crosspoint/wpstore";
constexpr size_t kMaxCatalog = 24 * 1024;
constexpr int kTop = 116, kGap = 14;
constexpr int kCellW = (436 - 2 * kGap) / 3;  // 136
constexpr int kPhotoH = kCellW * 5 / 3;        // 480x800 aspect
constexpr int kRowH = kPhotoH + 34;

bool validId(const std::string& s) {
  if (s.empty() || s.size() > 40) return false;
  return std::all_of(s.begin(), s.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; });
}
std::string thumbPath(const std::string& id) { return std::string(kThumbDir) + "/" + id + ".bmp"; }
std::string fullPath(const std::string& id) { return std::string(wallpaper::kUploadDir) + "/" + id + ".bmp"; }

// A downloaded file must be a BMP of the expected size before it replaces anything.
bool looksLikeBmp(const std::string& path, int w, int h) {
  HalFile f;
  if (!Storage.openFileForRead("WPS", path, f)) return false;
  uint8_t hdr[26] = {};
  const bool ok = f.read(hdr, sizeof(hdr)) == static_cast<int>(sizeof(hdr));
  f.close();
  if (!ok || hdr[0] != 'B' || hdr[1] != 'M') return false;
  const int32_t bw = static_cast<int32_t>(hdr[18] | hdr[19] << 8 | hdr[20] << 16 | static_cast<uint32_t>(hdr[21]) << 24);
  const int32_t bh = static_cast<int32_t>(hdr[22] | hdr[23] << 8 | hdr[24] << 16 | static_cast<uint32_t>(hdr[25]) << 24);
  return bw == w && (bh == h || bh == -h);
}

bool fetchTo(const std::string& url, const std::string& dest, int w, int h) {
  const std::string tmp = dest + ".dl";
  Storage.remove(tmp.c_str());
  if (HttpDownloader::downloadToFile(url, tmp) != HttpDownloader::OK || !looksLikeBmp(tmp, w, h)) {
    Storage.remove(tmp.c_str());
    return false;
  }
  Storage.remove(dest.c_str());
  return Storage.rename(tmp.c_str(), dest.c_str());
}
}  // namespace

void WallpaperStoreActivity::onEnter() {
  Activity::onEnter();
  wifiUsed_ = true;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifi(!result.isCancelled); });
}

void WallpaperStoreActivity::onExit() {
  Activity::onExit();
  // Same as the font downloader: the TLS sessions leave the heap fragmented, so restart quietly once Wi-Fi was used.
  if (wifiUsed_ && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void WallpaperStoreActivity::onWifi(bool ok) {
  if (!ok) {
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    st_ = St::Loading;
  }
  requestUpdateAndWait();
  const bool loaded = loadCatalog();
  {
    RenderLock lock(*this);
    st_ = !loaded ? St::Error : (items_.empty() ? St::Empty : St::Grid);
    page_ = 0;
    focus_ = 0;
    thumbsPending_ = st_ == St::Grid;
  }
  requestUpdate();
}

// catalog.txt: one wallpaper per line, "<id><TAB><title>"; lines starting with # are comments.
bool WallpaperStoreActivity::loadCatalog() {
  std::string body;
  const bool ok = HttpDownloader::fetchUrl(std::string(kBase) + "catalog.txt", [&body](const uint8_t* d, size_t n) {
    if (body.size() + n > kMaxCatalog) return false;
    body.append(reinterpret_cast<const char*>(d), n);
    return true;
  });
  if (!ok) return false;
  items_.clear();
  size_t pos = 0;
  while (pos < body.size()) {
    size_t end = body.find('\n', pos);
    if (end == std::string::npos) end = body.size();
    std::string line = body.substr(pos, end - pos);
    pos = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    const size_t tab = line.find('\t');
    Item it;
    it.id = line.substr(0, tab);
    it.title = tab == std::string::npos ? it.id : line.substr(tab + 1);
    if (validId(it.id)) items_.push_back(std::move(it));
  }
  return true;
}

// Thumbnails of the visible page are cached on the SD, so a page is downloaded once.
void WallpaperStoreActivity::fetchPageThumbs() {
  Storage.ensureDirectoryExists(kThumbDir);
  const int first = page_ * kPer;
  for (int i = first; i < first + kPer && i < static_cast<int>(items_.size()); ++i) {
    const std::string dst = thumbPath(items_[i].id);
    if (Storage.exists(dst.c_str())) continue;
    fetchTo(std::string(kBase) + "thumb/" + items_[i].id + ".bmp", dst, kCellW, kPhotoH);
  }
}

void WallpaperStoreActivity::download(int idx) {
  if (idx < 0 || idx >= static_cast<int>(items_.size())) return;
  const Item& it = items_[idx];
  {
    RenderLock lock(*this);
    status_ = ex::T("Baixando ", "Downloading ") + it.title + "\xE2\x80\xA6";
  }
  requestUpdateAndWait();
  Storage.ensureDirectoryExists(wallpaper::kUploadDir);
  const std::string dst = fullPath(it.id);
  const bool ok = fetchTo(std::string(kBase) + "full/" + it.id + ".bmp", dst, 480, 800);
  if (ok) {
    wallpaper::addToSelection({dst});
    SETTINGS.wallpaperMode = 1;  // "Minhas imagens"
    SETTINGS.saveToFile();
  }
  {
    RenderLock lock(*this);
    status_ = ok ? ex::T("Adicionada em Minhas imagens", "Added to My images")
                 : ex::T("N\xC3\xA3o foi poss\xC3\xADvel baixar. Tente de novo.", "Could not download. Try again.");
  }
  requestUpdate();
}

ex::Box WallpaperStoreActivity::tileBox(int slot) const {
  const int c = slot % kCols, row = slot / kCols;
  return ex::Box{22 + c * (kCellW + kGap), kTop + row * (kRowH + kGap), kCellW, kRowH};
}
ex::Box WallpaperStoreActivity::photoBox(int slot) const {
  const ex::Box t = tileBox(slot);
  return ex::Box{t.x, t.y, t.w, kPhotoH};
}

void WallpaperStoreActivity::loop() {
  using B = MappedInputManager::Button;
  if (st_ == St::Wifi) return;  // the Wi-Fi picker is on top
  if (thumbsPending_) {
    thumbsPending_ = false;
    fetchPageThumbs();
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(B::Back)) {
    finish();
    return;
  }
  if (st_ != St::Grid) {
    int tx = 0, ty = 0;
    if (mappedInput.wasReleased(B::Confirm) || mappedInput.wasScreenTapped(tx, ty)) finish();
    return;
  }
  const int n = static_cast<int>(items_.size());
  const int onPage = std::min(kPer, n - page_ * kPer);
  auto turn = [this](int d) {
    const int np = std::clamp(page_ + d, 0, pages() - 1);
    if (np == page_) return;
    page_ = np;
    focus_ = 0;
    status_.clear();
    thumbsPending_ = true;
    requestUpdate();
  };
  const auto sw = mappedInput.wasSwipe();
  if (sw == MappedInputManager::SwipeDir::Left || mappedInput.wasReleased(B::Right) || mappedInput.wasReleased(B::PageForward)) {
    turn(1);
    return;
  }
  if (sw == MappedInputManager::SwipeDir::Right || mappedInput.wasReleased(B::Left) || mappedInput.wasReleased(B::PageBack)) {
    turn(-1);
    return;
  }
  if (mappedInput.wasReleased(B::Down) || mappedInput.wasReleased(B::Up)) {
    focus_ = (focus_ + (mappedInput.wasReleased(B::Down) ? 1 : onPage - 1)) % std::max(1, onPage);
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    download(page_ * kPer + focus_);
    return;
  }
  int tx = 0, ty = 0;
  if (!mappedInput.wasScreenTapped(tx, ty)) return;
  if (ex::Box{0, 40, 90, 80}.contains(tx, ty)) {  // back circle
    finish();
    return;
  }
  const int pcy = kTop + 2 * (kRowH + kGap) + 24;
  if (ty > pcy - 30 && ty < pcy + 30) {
    if (tx < 240) turn(-1);
    else turn(1);
    return;
  }
  for (int s = 0; s < onPage; ++s) {
    if (tileBox(s).contains(tx, ty)) {
      focus_ = s;
      download(page_ * kPer + s);
      return;
    }
  }
}

void WallpaperStoreActivity::render(RenderLock&&) {
  using ex::Align;
  renderer.clearScreen();
  ex::statusBar(renderer);
  ex::iconCircle(renderer, 41, 77, ex::S(40), ex::Ic::ChevronLeft, 20, false);
  ex::textCY(renderer, ex::F_28_SB, 72, 77, ex::T("Loja de pap\xC3\xA9is", "Wallpaper store"));
  const int cx = renderer.getScreenWidth() / 2, cy = renderer.getScreenHeight() / 2;
  switch (st_) {
    case St::Wifi:
    case St::Loading:
      ex::textCY(renderer, ex::F_20_SB, cx, cy, ex::T("Carregando cat\xC3\xA1logo\xE2\x80\xA6", "Loading catalogue\xE2\x80\xA6"), Align::Center);
      break;
    case St::Empty:
      ex::iconCenter(renderer, ex::Ic::Image, 32, cx, cy - 40);
      ex::textCY(renderer, ex::F_20_SB, cx, cy + 6, ex::T("Novas imagens em breve", "New images soon"), Align::Center);
      ex::textCY(renderer, ex::F_14_SB, cx, cy + 36, ex::T("O cat\xC3\xA1logo ainda est\xC3\xA1 vazio.", "The catalogue is still empty."), Align::Center);
      break;
    case St::Error:
      ex::iconCenter(renderer, ex::Ic::Wifi, 32, cx, cy - 40);
      ex::textCY(renderer, ex::F_20_SB, cx, cy + 6, ex::T("N\xC3\xA3o foi poss\xC3\xADvel abrir a loja", "Could not open the store"), Align::Center);
      ex::textCY(renderer, ex::F_14_SB, cx, cy + 36, ex::T("Confira a internet e tente de novo.", "Check the connection and try again."), Align::Center);
      break;
    case St::Grid: {
      const int n = static_cast<int>(items_.size());
      for (int s = 0; s < kPer; ++s) {
        const int i = page_ * kPer + s;
        if (i >= n) break;
        const ex::Box ph = photoBox(s);
        const std::string tp = thumbPath(items_[i].id);
        if (Storage.exists(tp.c_str())) wallpaper::drawThumb(renderer, tp, ph.x, ph.y, ph.w, ph.h);
        else ex::iconCenter(renderer, ex::Ic::Image, 24, ph.x + ph.w / 2, ph.y + ph.h / 2);
        renderer.drawRect(ph.x, ph.y, ph.w, ph.h);
        if (s == focus_ && !mappedInput.hasTouch()) renderer.drawRect(ph.x - 3, ph.y - 3, ph.w + 6, ph.h + 6, 2, true);
        ex::textCY(renderer, ex::F_14_SB, ph.x + ph.w / 2, ph.y + ph.h + 16, ex::fit(renderer, ex::F_14_SB, items_[i].title.c_str(), ph.w).c_str(),
                   Align::Center);
        if (Storage.exists(fullPath(items_[i].id).c_str())) {  // already downloaded
          ex::disc(renderer, ph.x + ph.w - 18, ph.y + 18, 28, true);
          ex::iconCenter(renderer, ex::Ic::Check, 20, ph.x + ph.w - 18, ph.y + 18, false);
        }
      }
      const int pcy = kTop + 2 * (kRowH + kGap) + 24;
      if (pages() > 1) {
        if (page_ > 0) ex::iconCircle(renderer, 240 - 68, pcy, ex::S(40), ex::Ic::ChevronLeft, 20, false);
        if (page_ < pages() - 1) ex::iconCircle(renderer, 240 + 68, pcy, ex::S(40), ex::Ic::ChevronRight, 20, false);
        char pg[16];
        snprintf(pg, sizeof(pg), "%d/%d", page_ + 1, pages());
        ex::textCY(renderer, ex::F_20_SB, 240, pcy, pg, Align::Center);
      }
      if (!status_.empty())
        ex::textCY(renderer, ex::F_14_SB, 240, pcy + 46, ex::fit(renderer, ex::F_14_SB, status_.c_str(), 436).c_str(), Align::Center);
      // Owner's credit (dez/2026): every store photo is his.
      ex::textCY(renderer, ex::F_14_SB, 240, 776,
                 ex::fit(renderer, ex::F_14_SB,
                         ex::T("Todas as imagens foram fotografadas por @35elementos",
                               "All images photographed by @35elementos"),
                         436)
                     .c_str(),
                 Align::Center);
      break;
    }
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
