#include "LockPin.h"

#include <HalStorage.h>
#include <Logging.h>
#include <esp_random.h>
#include <mbedtls/sha256.h>

#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"

namespace lockpin {
namespace {
constexpr size_t SALT_HEX = 8;   // 4 random bytes
constexpr size_t HASH_HEX = 64;  // SHA-256

bool isHex(const char* s, size_t n) {
  if (strlen(s) != n) return false;
  for (size_t i = 0; i < n; i++) {
    const char c = s[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

void computeHash(const char* salt, const char* pin, char* outHex) {
  char msg[32];
  const int len = snprintf(msg, sizeof(msg), "%s:%s", salt, pin);
  uint8_t digest[32];
  mbedtls_sha256(reinterpret_cast<const uint8_t*>(msg), static_cast<size_t>(len), digest, 0);
  for (int i = 0; i < 32; i++) snprintf(outHex + i * 2, 3, "%02x", digest[i]);
}

bool validPin(const char* pin) {
  if (!pin || strlen(pin) != 4) return false;
  for (int i = 0; i < 4; i++)
    if (pin[i] < '0' || pin[i] > '9') return false;
  return true;
}
}  // namespace

bool isActive() {
  if (SETTINGS.lockPinEnabled == 0) return false;
  if (!isHex(SETTINGS.lockPinSalt, SALT_HEX) || !isHex(SETTINGS.lockPinHash, HASH_HEX)) {
    LOG_ERR("LOCK", "PIN enabled but stored hash is invalid; failing open");
    return false;
  }
  return true;
}

bool setPin(const char* pin4) {
  if (!validPin(pin4)) return false;
  snprintf(SETTINGS.lockPinSalt, sizeof(SETTINGS.lockPinSalt), "%08x", static_cast<unsigned>(esp_random()));
  computeHash(SETTINGS.lockPinSalt, pin4, SETTINGS.lockPinHash);
  SETTINGS.lockPinEnabled = 1;
  return true;
}

bool verify(const char* pin4) {
  if (!validPin(pin4) || !isHex(SETTINGS.lockPinSalt, SALT_HEX) || !isHex(SETTINGS.lockPinHash, HASH_HEX)) return false;
  char hex[HASH_HEX + 1];
  computeHash(SETTINGS.lockPinSalt, pin4, hex);
  uint8_t diff = 0;
  for (size_t i = 0; i < HASH_HEX; i++) diff |= static_cast<uint8_t>(hex[i] ^ SETTINGS.lockPinHash[i]);
  return diff == 0;
}

void clear() {
  SETTINGS.lockPinEnabled = 0;
  SETTINGS.lockPinSalt[0] = '\0';
  SETTINGS.lockPinHash[0] = '\0';
}

bool consumeResetFile() {
  if (!Storage.exists(RESET_FILE)) return false;
  LOG_INF("LOCK", "Reset file found: disabling PIN");
  clear();
  SETTINGS.saveToFile();
  Storage.remove(RESET_FILE);
  return true;
}

}  // namespace lockpin
