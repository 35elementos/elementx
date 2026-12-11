#pragma once
// Pure state logic for the status-bar radio icons (host-testable, no Arduino types).
// Wi-Fi: shown whenever the radio is on (outlined while it is not linked yet, full when linked).
// Bluetooth: shown whenever the page-turner radio is on or starting (outlined until a remote links).
namespace ex {

enum class RadioIcon : unsigned char { Hidden, Searching, Linked };

// wifiModeOn: WiFi.getMode() != WIFI_OFF. linked: WiFi.status() == WL_CONNECTED.
constexpr RadioIcon wifiIconState(bool wifiModeOn, bool linked) {
  if (linked) return RadioIcon::Linked;  // connected implies the radio is on
  return wifiModeOn ? RadioIcon::Searching : RadioIcon::Hidden;
}

constexpr RadioIcon bleIconState(bool userEnabled, bool running, bool starting, bool connected) {
  if (!userEnabled) return RadioIcon::Hidden;
  if (connected) return RadioIcon::Linked;
  return (running || starting) ? RadioIcon::Searching : RadioIcon::Hidden;
}

// One value that changes whenever either icon changes; the manager repaints the bar on change.
constexpr int radioSignature(RadioIcon wifi, RadioIcon ble) { return static_cast<int>(wifi) * 3 + static_cast<int>(ble); }

}  // namespace ex
