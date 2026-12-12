#pragma once

#include <string>

// "Nova versão disponível": the device has no push channel and keeps Wi-Fi off, so it looks for a newer ElementX
// release on GitHub whenever Wi-Fi gets connected for any feature (once per boot), and remembers the answer on the SD.
namespace updatenotice {

// Called right after a Wi-Fi connection succeeds (WifiSelectionActivity). Quick, silent, at most once per boot.
void checkAfterWifi();

// Newer version found by the last check ("1.0.1"), or "" when the installed firmware is current.
const std::string& available();

// a > b for "major.minor.patch" strings (pure; tested on the host).
bool isNewer(const char* a, const char* b);

}  // namespace updatenotice
