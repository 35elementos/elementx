#pragma once

#include <functional>
#include <string>

#include "components/elementx/ExPage.h"

// Page content for Caixa de ferramentas and Ajustes (docs/design/SPEC.md sections 3 and 7). Pure data: the shell
// activity (ExShellActivity) owns navigation and launches external activities through Env::launch.
namespace expages {

enum PageId : int {
  P_TOOLS = 0,
  P_TRANSFER,
  P_STATS,
  P_STATS_BOOKS,
  P_HIGHLIGHTS,
  P_WALLPAPERS,
  P_SET_ROOT,  // every id from here on is an Ajustes page (dock = Ajustes)
  P_CONTA,
  P_CONTA_SYNC,
  P_GERAL,
  P_GERAL_LOCK,
  P_SETUP,
  P_AVANCADO,
  P_ADV_TIMES,
  P_ADV_STOCK,
  P_TELA,
  P_TELA_LIGHT,
  P_TELA_REFRESH,
  P_TELA_CLOCK,
  P_TELA_NIGHT,
  P_CENTRAL,
  P_REDE,
  P_REDE_LINK,
  P_REDE_SERV,
  P_BOTOES,
  P_BTN_SIDE,
  P_BTN_SIDE_L,
  P_BTN_SIDE_R,
  P_BTN_HOME,
  P_BTN_TOUCH,
  P_BTN_LIGHT,
  P_BTN_EDGE,
  P_BTN_POWER,
  P_LEITURA,
  P_LEIT_LAYOUT,
  P_LEIT_TOOLS,
  P_SOBRE,
  P_SOBRE_INFO,
  P_SOBRE_DEV,
  P_SOBRE_SYS,
  P_CREDITOS,
  P_FIRMWARE,
  P_PLUGINS,
  P_COUNT
};

enum Act : int {
  A_NONE = 0,
  A_FILES,
  A_WEB_TRANSFER,
  A_USB,
  A_OPDS,
  A_CALIBRE,
  A_EDIT_NAME,
  A_LANGUAGE,
  A_LANG_PT,
  A_LANG_EN,
  A_LANG_ES,
  A_CLOCK,
  A_CLOCK_SYNC,
  A_LOCKPIN,
  A_KOSYNC,
  A_WIFI,
  A_BLE,
  A_OTA,
  A_OTA_BETA,
  A_SDFW,
  A_ABOUT,
  A_STOCK_GENERAL,
  A_STOCK_DISPLAY,
  A_STOCK_READER,
  A_STOCK_CONTROLS,
  A_STOCK_LIBRARY,
  A_STOCK_NETWORK,
  A_WALLPAPER_ADD,
  A_WALLPAPER_PICK,
  A_WALLPAPER_STORE,
  A_WALLPAPER_PREVIEW,
  A_LOCK_NOW,
  A_HIGHLIGHTS,
  A_VOCABULARY,
  A_STATUSBAR,
  A_FACTORY_RESET,
  A_OPDS_SERVERS,
  A_PLUGINS,
};

struct Env {
  std::function<void(int page)> push;   // open another page on top
  std::function<void()> back;           // pop one page (leaves the shell at the root)
  std::function<void()> rebuild;        // page structure changed: rebuild the current page
  std::function<void(int act)> launch;  // run an external activity / action
  bool hasBle = true;
  bool hasUsb = true;
  bool hasHomeKey = true;
  bool hasTouch = true;
  bool hasLight = true;
  std::function<std::string(int)> hw;  // About hardware facts: 0 device,1 firmware,2 chip,3 flash,4 display,5 resolution,6 touch,7 frontlight,8 rtc,9 imu,10 mac
};

// Fills p with the page's blocks. Re-run (keeping p.scroll) after structural changes.
void build(int page, ex::Page& p, const Env& env);
// Dock button highlighted for a page.
int dockFor(int page);
void resetState();
void g_previewWallpaperRemove(bool on);  // host preview only
void g_previewStep(int step, int tab);  // host preview only: force setup step / transfer tab  // forget transient state (setup step, transfer tab)

}  // namespace expages
