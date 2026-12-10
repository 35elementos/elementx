#pragma once
// Host stub: the preview always shows Wi-Fi as connected.
#define WL_CONNECTED 3
#define WL_DISCONNECTED 6
struct HostWiFi {
  int status() const { return WL_CONNECTED; }
  bool isConnected() const { return true; }
};
inline HostWiFi WiFi;
