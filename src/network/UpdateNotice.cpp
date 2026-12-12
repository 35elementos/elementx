#include "UpdateNotice.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstdio>

#include "ElementXVersion.h"
#ifndef ELEMENTX_HOST_PREVIEW
#include <Arduino.h>

#include "OtaUpdater.h"
#endif

namespace updatenotice {
namespace {
constexpr char kFile[] = "/.crosspoint/update.txt";
std::string cached;
bool loaded = false;
bool checked = false;

void load() {
  loaded = true;
  cached.clear();
  HalFile f;
  if (!Storage.openFileForRead("UPD", kFile, f)) return;
  char buf[24] = {};
  const int n = f.read(buf, sizeof(buf) - 1);
  f.close();
  for (int i = 0; i < n && buf[i] && buf[i] != '\n' && buf[i] != '\r'; ++i) cached += buf[i];
  if (!isNewer(cached.c_str(), ELEMENTX_VERSION)) cached.clear();  // already installed (or garbage)
}

void store(const std::string& v) {
  cached = isNewer(v.c_str(), ELEMENTX_VERSION) ? v : std::string();
  loaded = true;
  if (cached.empty()) {
    Storage.remove(kFile);
    return;
  }
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile f;
  if (!Storage.openFileForWrite("UPD", kFile, f)) return;
  f.write(reinterpret_cast<const uint8_t*>(cached.data()), cached.size());
  f.close();
}
}  // namespace

bool isNewer(const char* a, const char* b) {
  int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
  if (!a || !b || sscanf(a, "%d.%d.%d", &a1, &a2, &a3) < 2) return false;
  sscanf(b, "%d.%d.%d", &b1, &b2, &b3);
  if (a1 != b1) return a1 > b1;
  if (a2 != b2) return a2 > b2;
  return a3 > b3;
}

const std::string& available() {
  if (!loaded) load();
  return cached;
}

void checkAfterWifi() {
#ifndef ELEMENTX_HOST_PREVIEW
  if (checked) return;
  checked = true;
  if (ESP.getMaxAllocHeap() < 48 * 1024) return;  // leave the heap to the feature that asked for Wi-Fi
  OtaUpdater ota;
  const auto res = ota.checkForUpdate();
  if (res == OtaUpdater::OK) store(ota.getLatestVersion());
  else if (res == OtaUpdater::NO_UPDATE) store("");
  LOG_INF("UPD", "release check: %d, available '%s'", static_cast<int>(res), cached.c_str());
#endif
}

}  // namespace updatenotice
