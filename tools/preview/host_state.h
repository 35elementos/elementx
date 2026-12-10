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
};
extern HostState g_host;
