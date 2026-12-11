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
  int rdSheet = 0, rdScroll = 0, rdChap = 0, rdQuery = 0, rdFont = 1, rdFocus = -1, rdFonts = 6, rdInd = 0;
  int rdMore = 0, rdPreset = 1, rdMy = 0;  // --more (Mais panel), --preset N (-1 none), --my (Meu estilo saved)
  int orient = 0;  // --orient 0 portrait, 1 landscape CW (90), 2 inverted, 3 landscape CCW (270)
  bool rdBookmark = false, rdDark = false;
  // Tools/Ajustes shell: --page N (expages::PageId), --pscroll N, --pfocus N, --popup T (open the select of target T), --step N (setup)
  int shPress = -1;  // --press T: draw target T of the shell page in its pressed (inverted) state
  int shPage = 0, shScroll = 0, shFocus = -1, shPopup = -1, shStep = 0, shTab = 0, wpMode = 0, wpIndex = 0;
  bool wpRemove = false;
  // Vocabulary list: --vpage N --vsel N --vcount N; dictionary card: --dpage N --dlong --dword N
  int vPage = 0, vSel = -1, vCount = 8, dPage = 0, dWord = 0;
  bool dLong = false, dNf = false;
  // Highlights list: --hpage N --hmode books|book --hsel N --hnotice; reader selection: --sel 1|2 --selbelow --hl
  int hPage = 0, hSel = -1, sel = 0;
  bool hBook = false, hNotice = false, selBelow = false, hlPage = false;
};
extern HostState g_host;
