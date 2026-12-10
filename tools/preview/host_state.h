#pragma once
#include <HalDisplay.h>

#include <cstdint>
#include <map>
#include <ctime>
#include <string>

// Injected "device state" for the preview (time, battery, fake SD root, captured gray planes).
struct HostState {
  tm now{};
  int battery = 99;
  std::string sdRoot = "./fakesd";
  uint8_t lsb[HalDisplay::BUFFER_SIZE];
  uint8_t msb[HalDisplay::BUFFER_SIZE];
  bool haveGray = false;
  std::map<std::string, int> progress;
  int displayCalls = 0;
  // Library preview state: --filter 0-2 --sort 0-2 --query TEXT --anchor N --search-open
  int libFilter = 0, libSort = 0, libAnchor = 0;
  bool libSearchOpen = false;
  std::string libQuery;
  // Reader preview: --sheet 0 none,1 menu,2 text,3 light,4 chapters,5 search; --bookmark; --scroll N; --dark
  int rdSheet = 0, rdScroll = 0, rdChap = 0, rdQuery = 0;
  bool rdBookmark = false, rdDark = false;
};
extern HostState g_host;
