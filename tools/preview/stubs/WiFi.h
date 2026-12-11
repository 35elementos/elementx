#pragma once
// Host stub: the preview always shows Wi-Fi as connected.
#define WL_CONNECTED 3
#define WL_DISCONNECTED 6
#define WIFI_OFF 0
#define WIFI_STA 1
struct HostWiFi {
  int status() const { return WL_CONNECTED; }
  int getMode() const { return WIFI_STA; }
  bool isConnected() const { return true; }
};
inline HostWiFi WiFi;
