#pragma once

#include <functional>

#include "components/elementx/ExPage.h"

// Page content for Caixa de ferramentas and Ajustes (docs/design/SPEC.md sections 3 and 7). Pure data: the shell
// activity (ExShellActivity) owns navigation and launches external activities through Env::launch.
namespace expages {

enum PageId : int {
  P_TOOLS = 0,
  P_TRANSFER,
  P_SOON_STATS,
  P_SOON_HIGHLIGHTS,
  P_SOON_CALC,
  P_SOON_TEST1,
  P_WALLPAPERS,
  P_SET_ROOT,  // every id from here on is an Ajustes page (dock = Ajustes)
  P_CONTA,
  P_GERAL,
  P_SETUP,
  P_AVANCADO,
  P_TELA,
  P_CENTRAL,
  P_REDE,
  P_BOTOES,
  P_LEITURA,
  P_SOBRE,
  P_CREDITOS,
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
  A_LOCKPIN,
  A_KOSYNC,
  A_WIFI,
  A_BLE,
  A_OTA,
  A_ABOUT,
  A_STOCK_GENERAL,
  A_STOCK_DISPLAY,
  A_STOCK_READER,
  A_STOCK_CONTROLS,
  A_STOCK_LIBRARY,
  A_STOCK_NETWORK,
  A_WALLPAPER_ADD,
  A_WALLPAPER_PICK,
  A_WALLPAPER_PREVIEW,
  A_LOCK_NOW,
};

struct Env {
  std::function<void(int page)> push;   // open another page on top
  std::function<void()> back;           // pop one page (leaves the shell at the root)
  std::function<void()> rebuild;        // page structure changed: rebuild the current page
  std::function<void(int act)> launch;  // run an external activity / action
  bool hasBle = true;
  bool hasUsb = true;
};

// Fills p with the page's blocks. Re-run (keeping p.scroll) after structural changes.
void build(int page, ex::Page& p, const Env& env);
// Dock button highlighted for a page.
int dockFor(int page);
void resetState();
void g_previewWallpaperRemove(bool on);  // host preview only
void g_previewStep(int step, int tab);  // host preview only: force setup step / transfer tab  // forget transient state (setup step, transfer tab)

}  // namespace expages
