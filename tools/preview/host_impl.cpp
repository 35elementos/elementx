#include <cstdlib>
// Host implementations of the hardware-facing HAL pieces for the preview tool.
// Everything here replaces code that talks to real hardware; the UI drawing
// code itself is compiled unmodified from the firmware tree.
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalMemory.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ctime>
#include <string>

#include "MappedInputManager.h"
#include "host_state.h"

HostState g_host;

// ---------------------------------------------------------------- display
HalDisplay display;
HalDisplay::HalDisplay() { std::memset(fb_, 0xFF, sizeof(fb_)); }
HalDisplay::~HalDisplay() {}
void HalDisplay::begin(bool) {}
void HalDisplay::clearScreen(uint8_t color) const { std::memset(const_cast<uint8_t*>(fb_), color, sizeof(fb_)); }
void HalDisplay::drawImage(const uint8_t* img, uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool) const {
  const uint16_t wb = w / 8;
  for (uint16_t row = 0; row < h; ++row)
    std::memcpy(const_cast<uint8_t*>(fb_) + (size_t)(y + row) * DISPLAY_WIDTH_BYTES + x / 8, img + (size_t)row * wb, wb);
}
void HalDisplay::drawImageTransparent(const uint8_t* img, uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool b) const {
  drawImage(img, x, y, w, h, b);
}
void HalDisplay::displayBuffer(RefreshMode, bool) { g_host.displayCalls++; }
void HalDisplay::displayBufferAsync(RefreshMode) { g_host.displayCalls++; }
void HalDisplay::waitRefreshComplete() {}
bool HalDisplay::supportsAsyncRefresh() const { return false; }
bool HalDisplay::supportsAsyncGrayscaleBase() const { return false; }
void HalDisplay::refreshDisplay(RefreshMode, bool) {}
void HalDisplay::setInverted(bool) {}
bool HalDisplay::toggleInverted() { return false; }
bool HalDisplay::isInverted() const { return false; }
void HalDisplay::deepSleep() {}
uint8_t* HalDisplay::getFrameBuffer() const { return const_cast<uint8_t*>(fb_); }
uint8_t* HalDisplay::lendFrameBufferStorage(uint32_t* sizeOut) { if (sizeOut) *sizeOut = BUFFER_SIZE; return fb_; }
void HalDisplay::returnFrameBufferStorage() {}
void HalDisplay::preconditionGrayscale() {}
void HalDisplay::preconditionGrayscale(uint16_t, uint16_t, uint16_t, uint16_t) {}
void HalDisplay::displayGrayscaleBase(RefreshMode, bool) {}
bool HalDisplay::displayGrayscaleBase(GrayscaleMode, RefreshMode, bool) { return true; }
void HalDisplay::copyGrayscaleBuffers(const uint8_t* l, const uint8_t* m) {
  copyGrayscaleLsbBuffers(l);
  copyGrayscaleMsbBuffers(m);
}
void HalDisplay::copyGrayscaleLsbBuffers(const uint8_t* l) { std::memcpy(g_host.lsb, l, BUFFER_SIZE); g_host.haveGray = true; }
void HalDisplay::copyGrayscaleMsbBuffers(const uint8_t* m) { std::memcpy(g_host.msb, m, BUFFER_SIZE); g_host.haveGray = true; }
void HalDisplay::cleanupGrayscaleBuffers(const uint8_t*) {}
void HalDisplay::displayGrayBuffer(bool) {}
void HalDisplay::writeGrayscalePlaneStrip(bool, const uint8_t*, uint16_t, uint16_t) {}
bool HalDisplay::supportsStripGrayscale() const { return false; }
bool HalDisplay::combinesGrayscaleBase() const { return false; }
uint16_t HalDisplay::getDisplayWidth() const { return DISPLAY_WIDTH; }
uint16_t HalDisplay::getDisplayHeight() const { return DISPLAY_HEIGHT; }
uint16_t HalDisplay::getDisplayWidthBytes() const { return DISPLAY_WIDTH_BYTES; }
uint32_t HalDisplay::getBufferSize() const { return BUFFER_SIZE; }
HalDisplay::GrayscaleCapabilities HalDisplay::grayscaleCapabilities(GrayscaleMode) const {
  GrayscaleCapabilities c;
  c.encoding = freeink::GrayscaleEncoding::OverlayMasks;
  return c;
}

// ---------------------------------------------------------------- clock
HalClock halClock;
#include <HalTiltSensor.h>
HalTiltSensor halTiltSensor;
void HalClock::begin() { _available = true; }
void HalClock::setTimezone(const char*) {}
bool HalClock::localTime(struct tm& out) const {
  out = g_host.now;
  return true;
}
bool HalClock::getTime(uint8_t& h, uint8_t& m) const {
  h = (uint8_t)g_host.now.tm_hour;
  m = (uint8_t)g_host.now.tm_min;
  return true;
}
bool HalClock::formatTime(char* buf, size_t n, bool use12) const {
  const int h = g_host.now.tm_hour, m = g_host.now.tm_min;
  if (!use12) { std::snprintf(buf, n, "%02d:%02d", h, m); return true; }
  std::snprintf(buf, n, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, m, h >= 12 ? "PM" : "AM");
  return true;
}
bool HalClock::syncFromNTP() { return false; }

// ---------------------------------------------------------------- gpio / power
HalGPIO gpio;
bool HalGPIO::hasTouch() const { return true; }
bool HalGPIO::hasToggleSwitch() const { return false; }
bool HalGPIO::hasEdgeSideButtons() const { return false; }
bool HalGPIO::isUsbConnected() const { return std::getenv("PREVIEW_USB") != nullptr; }  // PREVIEW_USB=1: cable plugged in
HalPowerManager powerManager;
uint16_t HalPowerManager::getBatteryPercentage() const { return g_host.battery; }

// ---------------------------------------------------------------- memory
void HalMemory::PsramDeleter::operator()(uint8_t* p) const { std::free(p); }
HalMemory::PsramBuffer HalMemory::allocatePsram(size_t bytes) { return PsramBuffer((uint8_t*)std::calloc(bytes, 1)); }
HalMemory::HeapStats HalMemory::getDefaultHeap() { return {8000000, 8000000, 8000000, 8000000}; }
HalMemory::HeapStats HalMemory::getInternalHeap() { return {200000, 300000, 200000, 100000}; }
HalMemory::HeapStats HalMemory::getPsramHeap() { return {8000000, 8000000, 8000000, 8000000}; }

// ---------------------------------------------------------------- input (no touch in preview)
// ---------------------------------------------------------------- misc libs
extern "C" {
uint32_t uzlib_crc32(const void*, unsigned int, uint32_t crc) { return crc; }
uint32_t uzlib_adler32(const void*, unsigned int, uint32_t a) { return a; }
}

// ---------------------------------------------------------------- storage (directory-backed fake SD)
HalStorage HalStorage::instance;
HalStorage::HalStorage() {}
bool HalStorage::begin() { initialized = true; return true; }
bool HalStorage::ready() const { return true; }
void HalStorage::prepareForDeepSleep() {}
bool HalStorage::beginUsbDrive() { return false; }
bool HalStorage::disconnectUsbDriveHost() { return false; }
void HalStorage::endUsbDrive() {}
UsbDriveState HalStorage::usbDriveState() const { return UsbDriveState::Unsupported; }
bool HalStorage::usbDriveHostSuspended() const { return false; }

static std::string hostPath(const char* p) { return g_host.sdRoot + (p && p[0] == '/' ? "" : "/") + (p ? p : ""); }

class HalFile::Impl {
 public:
  FILE* f = nullptr;
  DIR* d = nullptr;
  std::string path;
  bool isDir = false;
  ~Impl() { if (f) fclose(f); if (d) closedir(d); }
};

HalFile::HalFile() {}
HalFile::HalFile(std::unique_ptr<Impl> i) : impl(std::move(i)) {}
HalFile::~HalFile() {}
HalFile::HalFile(HalFile&&) = default;
HalFile& HalFile::operator=(HalFile&&) = default;
void HalFile::flush() { if (impl && impl->f) fflush(impl->f); }
size_t HalFile::getName(char* name, size_t len) {
  if (!impl) return 0;
  auto s = impl->path.substr(impl->path.find_last_of('/') + 1);
  std::snprintf(name, len, "%s", s.c_str());
  return s.size();
}
size_t HalFile::size() { return fileSize(); }
size_t HalFile::fileSize() { return (size_t)fileSize64(); }
uint64_t HalFile::fileSize64() { struct stat st; return impl && stat(impl->path.c_str(), &st) == 0 ? st.st_size : 0; }
uint32_t HalFile::modificationTime() { return 0; }
bool HalFile::seek(size_t pos) { return seekSet(pos); }
bool HalFile::seek64(uint64_t pos) { return seekSet((size_t)pos); }
bool HalFile::seekCur(int64_t o) { return impl && impl->f && fseek(impl->f, (long)o, SEEK_CUR) == 0; }
bool HalFile::seekSet(size_t o) { return impl && impl->f && fseek(impl->f, (long)o, SEEK_SET) == 0; }
bool HalFile::truncate(uint64_t) { return false; }
int HalFile::available() const {
  if (!impl || !impl->f) return 0;
  long p = ftell(impl->f);
  fseek(impl->f, 0, SEEK_END);
  long e = ftell(impl->f);
  fseek(impl->f, p, SEEK_SET);
  return (int)(e - p);
}
size_t HalFile::position() const { return impl && impl->f ? (size_t)ftell(impl->f) : 0; }
int HalFile::read(void* b, size_t n) { return impl && impl->f ? (int)fread(b, 1, n, impl->f) : -1; }
int HalFile::read() { uint8_t c; return read(&c, 1) == 1 ? c : -1; }
size_t HalFile::write(const uint8_t* b, size_t n) { return impl && impl->f ? fwrite(b, 1, n, impl->f) : 0; }
size_t HalFile::write(const void* b, size_t n) { return write((const uint8_t*)b, n); }
size_t HalFile::write(uint8_t b) { return write(&b, 1); }
bool HalFile::rename(const char*) { return false; }
bool HalFile::isDirectory() const { return impl && impl->isDir; }
void HalFile::rewindDirectory() { if (impl && impl->d) rewinddir(impl->d); }
bool HalFile::close() { impl.reset(); return true; }
HalFile HalFile::openNextFile() {
  if (!impl || !impl->d) return HalFile();
  while (dirent* e = readdir(impl->d)) {
    if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
    return Storage.open((impl->path.substr(g_host.sdRoot.size()) + "/" + e->d_name).c_str());
  }
  return HalFile();
}
bool HalFile::isOpen() const { return (bool)impl; }
HalFile::operator bool() const { return (bool)impl; }

HalFile HalStorage::open(const char* path, const oflag_t oflag) {
  const std::string hp = hostPath(path);
  struct stat st;
  auto i = std::make_unique<HalFile::Impl>();
  i->path = hp;
  if (stat(hp.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
    i->isDir = true;
    i->d = opendir(hp.c_str());
    if (!i->d) return HalFile();
  } else {
    const bool wr = (oflag & (O_WRONLY | O_RDWR)) != 0;
    i->f = fopen(hp.c_str(), wr ? ((oflag & O_TRUNC) || !(oflag & O_APPEND) ? "wb" : "ab") : "rb");
    if (!i->f) return HalFile();
  }
  return HalFile(std::move(i));
}
bool HalStorage::mkdir(const char* path, const bool) {
  const std::string p = hostPath(path);
  for (size_t k = 1; k <= p.size(); ++k)
    if (k == p.size() || p[k] == '/') ::mkdir(p.substr(0, k).c_str(), 0755);
  return true;
}
bool HalStorage::ensureDirectoryExists(const char* path) { return mkdir(path, true); }
bool HalStorage::exists(const char* path) { struct stat st; return stat(hostPath(path).c_str(), &st) == 0; }
bool HalStorage::remove(const char* path) { return ::remove(hostPath(path).c_str()) == 0; }
bool HalStorage::rename(const char* a, const char* b) { return ::rename(hostPath(a).c_str(), hostPath(b).c_str()) == 0; }
bool HalStorage::replaceFile(const char* a, const char* b) { return rename(a, b); }
bool HalStorage::rmdir(const char* path) { return ::rmdir(hostPath(path).c_str()) == 0; }
bool HalStorage::removeDir(const char* path) { return rmdir(path); }
std::vector<String> HalStorage::listFiles(const char* path, int max) {
  std::vector<String> out;
  if (DIR* d = opendir(hostPath(path).c_str())) {
    while (dirent* e = readdir(d)) if (e->d_name[0] != '.' && (int)out.size() < max) out.emplace_back(e->d_name);
    closedir(d);
  }
  return out;
}
String HalStorage::readFile(const char* path) {
  std::string s;
  if (FILE* f = fopen(hostPath(path).c_str(), "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n); fclose(f); }
  return String(s);
}
bool HalStorage::readFileToStream(const char* path, Print& out, size_t) {
  String s = readFile(path);
  out.write((const uint8_t*)s.data(), s.size());
  return true;
}
size_t HalStorage::readFileToBuffer(const char* path, char* buf, size_t bs, size_t maxBytes) {
  String s = readFile(path);
  size_t n = std::min(s.size(), bs ? bs - 1 : 0);
  if (maxBytes) n = std::min(n, maxBytes);
  std::memcpy(buf, s.data(), n);
  if (bs) buf[n] = 0;
  return n;
}
bool HalStorage::readFileToString(const char*, const std::string& path, size_t cap, std::string& out) {
  String s = readFile(path.c_str());
  if (s.empty() || s.size() > cap) return false;
  out = s;
  return true;
}
bool HalStorage::writeFile(const char* path, const String& content) {
  mkdir(std::string(path).substr(0, std::string(path).find_last_of('/')).c_str());
  FILE* f = fopen(hostPath(path).c_str(), "wb");
  if (!f) return false;
  fwrite(content.data(), 1, content.size(), f);
  fclose(f);
  return true;
}
bool HalStorage::openFileForRead(const char*, const char* p, HalFile& f) { f = open(p); return (bool)f; }
bool HalStorage::openFileForRead(const char* m, const std::string& p, HalFile& f) { return openFileForRead(m, p.c_str(), f); }
bool HalStorage::openFileForRead(const char* m, const String& p, HalFile& f) { return openFileForRead(m, p.c_str(), f); }
bool HalStorage::openFileForWrite(const char*, const char* p, HalFile& f) { f = open(p, O_WRONLY | O_TRUNC); return (bool)f; }
bool HalStorage::openFileForWrite(const char* m, const std::string& p, HalFile& f) { return openFileForWrite(m, p.c_str(), f); }
bool HalStorage::openFileForWrite(const char* m, const String& p, HalFile& f) { return openFileForWrite(m, p.c_str(), f); }

// ---------------------------------------------------------------- MemoryManager (no memory pressure on the host)
#include <MemoryManager.h>
namespace freeink {
MemoryManager& MemoryManager::instance() { static MemoryManager m; return m; }
int MemoryManager::registerSink(const CacheSink&) { return 1; }
size_t MemoryManager::freeBytes(MemPool) const { return 8000000; }
}  // namespace freeink

// ---------------------------------------------------------------- app-level stubs
#include <InputManager.h>
InputManager::InputManager() {}

#include <map>

// Reading progress shown on the covers. Keyed by the fake book path.
int loadBookProgress(const std::string& path) {
  auto it = g_host.progress.find(path);
  return it == g_host.progress.end() ? -1 : it->second;
}

namespace PluginLocations {
bool anyPluginInstalledOnDisk() { return false; }
}  // namespace PluginLocations

#include <ObfuscationUtils.h>
namespace obfuscation {
String obfuscateToBase64(const std::string& s) { return String(s); }
std::string deobfuscateFromBase64(const char* e, size_t, bool* ok, bool* tooLong) {
  if (ok) *ok = true;
  if (tooLong) *tooLong = false;
  return e ? e : "";
}
}  // namespace obfuscation
namespace obfuscation {
std::string deobfuscateFromBase64(const char* e, bool* ok) { return deobfuscateFromBase64(e, (size_t)-1, ok, nullptr); }
}  // namespace obfuscation

// ---------------------------------------------------------------- input / activity base (no live input in the preview)
void HalGPIO::update() {}
bool HalGPIO::isPressed(uint8_t) const { return false; }
bool HalGPIO::wasPressed(uint8_t) const { return false; }
bool HalGPIO::wasAnyPressed() const { return false; }
bool HalGPIO::wasReleased(uint8_t) const { return false; }
bool HalGPIO::wasAnyReleased() const { return false; }
unsigned long HalGPIO::getHeldTime() const { return 0; }
unsigned long HalGPIO::getPowerButtonHeldTime() const { return 0; }
bool HalGPIO::hasHomeKey() const { return false; }
bool HalGPIO::wasHomeKeyPressed() const { return false; }
bool HalGPIO::wasHomeKeyTapped() const { return false; }
bool HalGPIO::wasHomeKeyLongPressed() const { return false; }
bool HalGPIO::wasTouchTap(float&, float&) const { return false; }
bool HalGPIO::wasTouchDown(float&, float&) const { return false; }
bool HalGPIO::wasTouchReleased() const { return false; }
bool HalGPIO::isTouchTapCandidate(float&, float&, unsigned long&) const { return false; }
bool HalGPIO::isTouchHeldAt(float&, float&) const { return false; }
bool HalGPIO::isTouchContactDown() const { return false; }
bool HalGPIO::wasTouchLongPress(float&, float&) const { return false; }
void HalGPIO::suppressTouchContact() {}
unsigned long HalGPIO::lastTouchHeldMs() const { return 0; }
bool HalGPIO::wasSwipe(float&, float&, float&, float&) const { return false; }
bool HalGPIO::wasPinch(float&) const { return false; }
bool HalGPIO::wasTouchActivity() const { return false; }

#include "activities/Activity.h"
void Activity::onEnter() {}
void Activity::onExit() {}
void Activity::requestUpdate(bool) {}
void Activity::requestUpdateAndWait() {}

#include "activities/RenderLock.h"
RenderLock::RenderLock(Mode) {}
RenderLock::RenderLock(Activity&) {}
RenderLock::~RenderLock() {}
void RenderLock::unlock() {}
bool RenderLock::peek() { return false; }
void Activity::finish() {}

// ---------------------------------------------------------------- frontlight (Ajustes preview)
#include <HalFrontlight.h>
HalFrontlight HalFrontlight::instance;
void HalFrontlight::begin(uint8_t b, uint8_t, bool on) { lastBrightness = b; lit = on; }
void HalFrontlight::setBrightness(uint8_t p) { lastBrightness = p; }
void HalFrontlight::setWarmth(uint8_t) {}
void HalFrontlight::setOn(bool on) { lit = on; }

// Preview: the status bar asks the page-turner radio for its state; show it as on and linked.
#include <BlePageTurner.h>
namespace bleturner {
Status status() { return Status{true, true, false, false, false, true, false, false, false}; }
}  // namespace bleturner
