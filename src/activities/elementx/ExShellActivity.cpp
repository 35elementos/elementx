#include "ExShellActivity.h"

#include <BlePageTurner.h>
#include <BoardConfig.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalTiltSensor.h>
#include <esp_mac.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/home/FileBrowserActivity.h"
#include "activities/reader/HighlightsListActivity.h"
#include "activities/reader/VocabularyListActivity.h"
#include "activities/plugins/PluginCatalogActivity.h"
#include "activities/settings/AboutActivity.h"
#include "activities/settings/OpdsServerListActivity.h"
#include "activities/settings/BleSettingsActivity.h"
#include "activities/settings/ClockSettingsActivity.h"
#include "activities/settings/ClockSyncActivity.h"
#include "activities/settings/KOReaderSettingsActivity.h"
#include "activities/settings/LanguageSelectActivity.h"
#include "activities/settings/LockSettingsActivity.h"
#include "activities/settings/OtaUpdateActivity.h"
#include "activities/settings/SdFirmwareUpdateActivity.h"
#include "activities/settings/SettingsActivity.h"
#include "activities/settings/StatusBarSettingsActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "SilentRestart.h"
#include "ElementXVersion.h"
#include <WiFi.h>
#include "activities/util/KeyboardEntryActivity.h"
#include "WallpaperPreviewActivity.h"
#include "WallpaperStoreActivity.h"
#include "components/elementx/ExWallpaper.h"

extern bool g_elementxSleepRequested;

using namespace expages;

ExShellActivity::ExShellActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::vector<int> stack)
    : Activity("ExShell", renderer, mappedInput) {
  for (int p : stack) stack_.push_back({p, 0, -1});
  if (stack_.empty()) stack_.push_back({P_TOOLS, 0, -1});
}

void ExShellActivity::onEnter() {
  Activity::onEnter();
  env_.push = [this](int p) { push(p); };
  env_.back = [this] { pop(); };
  env_.rebuild = [this] { rebuild(); };
  env_.launch = [this](int a) { launch(a); };
  env_.hasBle = bleturner::status().compiledIn;
  env_.hasHomeKey = BoardConfig::hasHomeKey();
  env_.hasTouch = BoardConfig::hasTouch();
  env_.hasLight = false;
#if FREEINK_CAP_FRONTLIGHT
  env_.hasLight = BoardConfig::isX4Pro();
#endif
  env_.hw = [](int item) -> std::string {
    char buf[40];
    switch (item) {
      case 0: return BoardConfig::ACTIVE.name;
      case 1: return ELEMENTX_VERSION;
      case 2:
        snprintf(buf, sizeof(buf), "%s rev %u", ESP.getChipModel(), static_cast<unsigned>(ESP.getChipRevision()));
        return buf;
      case 3:
        snprintf(buf, sizeof(buf), "%u MB", static_cast<unsigned>(ESP.getFlashChipSize() / (1024u * 1024u)));
        return buf;
      case 4:
        switch (BoardConfig::ACTIVE.displayController) {
          case BoardConfig::DisplayController::SSD1677: return "SSD1677";
          case BoardConfig::DisplayController::UC8253: return "UC8253";
          case BoardConfig::DisplayController::ED2208: return "ED2208";
          case BoardConfig::DisplayController::LgfxEpd: return "LovyanGFX EPD";
          case BoardConfig::DisplayController::IT8951: return "IT8951";
          case BoardConfig::DisplayController::UC8279: return "UC8279";
          case BoardConfig::DisplayController::UC8179: return "UC8179";
          case BoardConfig::DisplayController::UC8279C: return "UC8279C";
        }
        return "?";
      case 5:
        snprintf(buf, sizeof(buf), "%ux%u", static_cast<unsigned>(BoardConfig::ACTIVE.displayWidth),
                 static_cast<unsigned>(BoardConfig::ACTIVE.displayHeight));
        return buf;
      case 6:
        switch (BoardConfig::ACTIVE.touch.controller) {
          case BoardConfig::TouchController::None: return "No";
          case BoardConfig::TouchController::Chsc6x: return "CHSC6X";
          case BoardConfig::TouchController::Gt911: return "GT911";
          case BoardConfig::TouchController::Ft5x06: return "FT5x06";
          case BoardConfig::TouchController::Ft6336u: return "FT6336U";
          case BoardConfig::TouchController::Gslx680: return "GSLX680";
        }
        return "No";
      case 7: return Frontlight.present() ? "Yes" : "No";
      case 8: return halClock.isAvailable() ? "Yes" : "No";
      case 9: return halTiltSensor.isAvailable() ? "Yes" : "No";
      case 10: {
        uint8_t mac[6] = {0};
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        return buf;
      }
    }
    return "";
  };
#if FREEINK_CAP_USB_MSC
  env_.hasUsb = true;
#else
  env_.hasUsb = false;
#endif
  RenderLock lock(*this);
  page_.scroll = stack_.back().scroll;
  rebuild();
  requestUpdate(true);
}

int ExShellActivity::currentDock() const {
  for (const auto& f : stack_)
    if (dockFor(f.page) == ex::DOCK_SETTINGS) return ex::DOCK_SETTINGS;
  return ex::DOCK_TOOLS;
}

void ExShellActivity::rebuild() {
  build(stack_.back().page, page_, env_);
  page_.layout(renderer);
  if (focus_ >= page_.targetCount()) focus_ = -1;
}

void ExShellActivity::push(int page) {
  stack_.back().scroll = page_.scroll;
  stack_.back().focus = focus_;
  stack_.push_back({page, 0, -1});
  focus_ = -1;
  page_.scroll = 0;
  page_.pagerPg = 0;
  rebuild();
  requestUpdate();
}

void ExShellActivity::pop() {
  if (stack_.size() <= 1) {
    onGoHome();
    return;
  }
  stack_.pop_back();
  page_.scroll = stack_.back().scroll;
  page_.pagerPg = 0;
  focus_ = stack_.back().focus;
  rebuild();
  requestUpdate();
}

void ExShellActivity::render(RenderLock&&) {
  page_.layout(renderer);
  page_.render(renderer, currentDock(), focus_);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

// True when the button navigated away (its new screen replaces the pressed frame).
bool ExShellActivity::dockAction(int index) {
  switch (index) {
    case ex::DOCK_HOME: onGoHome(); return true;
    case ex::DOCK_LIBRARY: activityManager.goToLibrary(); return true;
    case ex::DOCK_READING:
      if (RECENT_BOOKS.getBooks().empty()) return false;
      onSelectBook(RECENT_BOOKS.getBooks().front().path);
      return true;
    case ex::DOCK_TOOLS: activityManager.goToTools(); return true;
    case ex::DOCK_SETTINGS: activityManager.goToSettings(); return true;
    default: return false;
  }
}

void ExShellActivity::turnedPage() {
  focus_ = -1;
  page_.layout(renderer);
  requestUpdate();
}

void ExShellActivity::focusMove(int dir) {
  const int n = page_.targetCount();
  if (n == 0) return;
  focus_ = focus_ < 0 ? 0 : std::clamp(focus_ + dir, 0, n - 1);
  page_.reveal(focus_);
  requestUpdate();
}

void ExShellActivity::handleTap(int x, int y) {
  using ex::Box;
  const bool flashed = press_.release();  // the action's own repaint replaces the pressed frame
  const Box d = ex::dockBox();
  if (y >= d.y - 4 && y < d.y + d.h + 4) {
    // Same hit zones as the pressed frame (ex::dockPress); a button that does not navigate repaints it away.
    const int i = ex::dockIndexAt(x, y);
    if (!(i >= 0 && dockAction(i)) && flashed) requestUpdate();
    return;
  }
  if (page_.popupOpen()) {
    page_.popupTap(x, y);
    requestUpdate();
    return;
  }
  const int t = page_.hit(x, y);
  if (t < 0) return;
  focus_ = -1;
  if (!page_.activate(t, x)) {
    pop();
    return;
  }
  page_.layout(renderer);
  requestUpdate();
}

void ExShellActivity::loop() {
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back)) {
    if (page_.popupOpen()) {
      page_.popupClose();
      requestUpdate();
    } else {
      pop();
    }
    return;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    heldTarget_ = -2;
    handleTap(tx, ty);
    return;
  }
  // Slider drag: while the finger is down on a slider, follow it.
  int hx = 0, hy = 0;
  const bool held = mappedInput.isScreenTouchHeld(hx, hy);
  if (!page_.popupOpen()) {
    press_.update(renderer, held, hx, hy, [&](int x, int y, ex::Box& b, int& rad) {
      if (ex::dockPress(x, y, b, rad)) return true;
      const int t = page_.hit(x, y);
      return t >= 0 && page_.pressBox(t, x, b, rad);
    });
  }
  if (held && !page_.popupOpen()) {
    if (heldTarget_ == -2) heldTarget_ = page_.hit(hx, hy);
    if (heldTarget_ >= 0 && page_.isSlider(heldTarget_)) {
        if (page_.dragSlider(heldTarget_, hx)) requestUpdate();
    }
    return;
  }
  heldTarget_ = -2;
  if (press_.release()) requestUpdate();  // finger lifted without a tap (swipe/cancel): repaint the control
  // No scrolling anywhere: a swipe turns the whole page of a paged block (or popup), otherwise it does nothing.
  const auto swipe = mappedInput.wasSwipe();
  if (swipe != MappedInputManager::SwipeDir::None) {
    const int dir = (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) ? 1 : -1;
    if (page_.popupOpen()) {
      page_.popupPage(dir);
      requestUpdate();
    } else if (page_.pageBy(dir)) {
      turnedPage();
    }
    return;
  }
  const bool up = mappedInput.wasReleased(B::Up), down = mappedInput.wasReleased(B::Down);
  const bool left = mappedInput.wasReleased(B::Left), right = mappedInput.wasReleased(B::Right);
  const bool ok = mappedInput.wasReleased(B::Confirm);
  if (page_.popupOpen()) {
    if (up || left) page_.popupMove(-1);
    if (down || right) page_.popupMove(1);
    if (ok) page_.popupConfirm();
    if (up || down || left || right || ok) requestUpdate();
    return;
  }
  const bool pgBack = mappedInput.wasReleased(B::PageBack), pgFwd = mappedInput.wasReleased(B::PageForward);
  if ((pgBack || pgFwd) && page_.hasPager()) {
    if (page_.pageBy(pgFwd ? 1 : -1)) turnedPage();
    return;
  }
  if (up || pgBack) focusMove(-1);
  else if (down || pgFwd) focusMove(1);
  else if (left || right) {
    if (focus_ >= 0 && page_.adjust(focus_, left ? -1 : 1)) requestUpdate();
    else if (page_.hasPager()) {
      if (page_.pageBy(left ? -1 : 1)) turnedPage();
    } else {
      focusMove(left ? -1 : 1);
    }
  } else if (ok) {
    if (focus_ < 0) {
      focusMove(1);
      return;
    }
    ex::Box pb{0, 0, 0, 0};
    int prad = 16;
    if (page_.pressBox(focus_, -1, pb, prad)) ex::pressFlash(renderer, pb, prad);
    if (!page_.activate(focus_, -1)) {
      pop();
      return;
    }
    page_.layout(renderer);
    requestUpdate();
  }
}

void ExShellActivity::launch(int act) {
  auto refresh = [this](const ActivityResult&) {
    SETTINGS.saveToFile();
    rebuild();
    requestUpdate();
  };
  auto stock = [this, refresh](SettingsSection s) {
    startActivityForResult(std::make_unique<SettingsActivity>(renderer, mappedInput, s), refresh);
  };
  switch (act) {
    case A_FILES: activityManager.goToFileBrowser({}, /*fromTools=*/true); break;
    case A_WEB_TRANSFER:
    case A_CALIBRE: activityManager.goToFileTransfer(); break;
    case A_WALLPAPER_ADD:
      Storage.ensureDirectoryExists(wallpaper::kUploadDir);
      activityManager.goToFileTransfer();
      break;
    case A_WALLPAPER_PICK:
      startActivityForResult(
          std::make_unique<FileBrowserActivity>(renderer, mappedInput, "/", FileBrowserActivity::Mode::PickImages),
          [this](const ActivityResult& result) {
            if (!result.isCancelled) {
              if (const auto* pr = std::get_if<FilePathResult>(&result.data)) {
                std::vector<std::string> paths;
                size_t from = 0, nl;
                while ((nl = pr->path.find('\n', from)) != std::string::npos) {
                  if (nl > from) paths.push_back(pr->path.substr(from, nl - from));
                  from = nl + 1;
                }
                if (!paths.empty()) {
                  wallpaper::addToSelection(paths);
                  SETTINGS.wallpaperMode = 1;
                  SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
                  SETTINGS.wallpaperLast = 255;
                  SETTINGS.saveToFile();
                }
              }
            }
            rebuild();
            requestUpdate();
          });
      break;
    case A_WALLPAPER_STORE:
      startActivityForResult(std::make_unique<WallpaperStoreActivity>(renderer, mappedInput), [this](const ActivityResult&) {
        rebuild();
        requestUpdate();
      });
      break;
    case A_WALLPAPER_PREVIEW:
      startActivityForResult(std::make_unique<WallpaperPreviewActivity>(renderer, mappedInput), [this](const ActivityResult&) {
        rebuild();
        requestUpdate();
      });
      break;
    case A_LOCK_NOW: g_elementxSleepRequested = true; break;
    case A_HIGHLIGHTS:
      startActivityForResult(std::make_unique<HighlightsListActivity>(renderer, mappedInput), refresh);
      break;
    case A_VOCABULARY:
      startActivityForResult(std::make_unique<VocabularyListActivity>(renderer, mappedInput), refresh);
      break;
    case A_USB: activityManager.goToUsbDrive(); break;
    case A_OPDS: activityManager.goToBrowser(); break;
    case A_PLUGINS:
      if (!SETTINGS.pluginsEnabled) {  // opening the list means wanting it on
        SETTINGS.pluginsEnabled = 1;
        SETTINGS.saveToFile();
      }
      startActivityForResult(std::make_unique<PluginCatalogActivity>(renderer, mappedInput), refresh);
      break;
    case A_OPDS_SERVERS: startActivityForResult(std::make_unique<OpdsServerListActivity>(renderer, mappedInput), refresh); break;
    case A_EDIT_NAME: {
      auto kb = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, ex::T("Seu nome", "Your name"), std::string(SETTINGS.userName),
                                                         sizeof(SETTINGS.userName) - 1, InputType::Text);
      if (!kb) return;
      startActivityForResult(std::move(kb), [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          const auto& text = std::get<KeyboardResult>(result.data).text;
          strncpy(SETTINGS.userName, text.c_str(), sizeof(SETTINGS.userName) - 1);
          SETTINGS.userName[sizeof(SETTINGS.userName) - 1] = '\0';
          SETTINGS.saveToFile();
        }
        rebuild();
        requestUpdate();
      });
      break;
    }
    case A_LANGUAGE: startActivityForResult(std::make_unique<LanguageSelectActivity>(renderer, mappedInput), refresh); break;
    case A_LANG_PT:
    case A_LANG_EN:
    case A_LANG_ES: {
      const Language l = act == A_LANG_PT ? Language::PT : (act == A_LANG_EN ? Language::EN : Language::ES);
      I18N.setLanguage(l);
      SETTINGS.language = static_cast<uint8_t>(l);
      SETTINGS.saveToFile();
      break;
    }
    case A_CLOCK: startActivityForResult(std::make_unique<ClockSettingsActivity>(renderer, mappedInput), refresh); break;
    case A_CLOCK_SYNC: startActivityForResult(std::make_unique<ClockSyncActivity>(renderer, mappedInput), refresh); break;
    case A_LOCKPIN: startActivityForResult(std::make_unique<LockSettingsActivity>(renderer, mappedInput), refresh); break;
    case A_KOSYNC: startActivityForResult(std::make_unique<KOReaderSettingsActivity>(renderer, mappedInput), refresh); break;
    case A_BLE: startActivityForResult(std::make_unique<BleSettingsActivity>(renderer, mappedInput), refresh); break;
    case A_SDFW: startActivityForResult(std::make_unique<SdFirmwareUpdateActivity>(renderer, mappedInput), refresh); break;
    case A_OTA: startActivityForResult(std::make_unique<OtaUpdateActivity>(renderer, mappedInput), refresh); break;
    case A_OTA_BETA:
      startActivityForResult(std::make_unique<OtaUpdateActivity>(renderer, mappedInput, true), refresh);
      break;
    case A_ABOUT: startActivityForResult(std::make_unique<AboutActivity>(renderer, mappedInput), refresh); break;
    case A_WIFI: {
      auto activity = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput, false);
      if (!activity) return;
      startActivityForResult(std::move(activity), [](const ActivityResult&) {
        SETTINGS.saveToFile();
        if (WiFi.getMode() == WIFI_MODE_NULL) return;
        WiFi.disconnect(false);
        delay(30);
        RenderLock lock;
        silentRestartToSettings();
      });
      break;
    }
    case A_STATUSBAR: startActivityForResult(std::make_unique<StatusBarSettingsActivity>(renderer, mappedInput), refresh); break;
    case A_FACTORY_RESET: {
      const bool pt = I18N.getLanguage() == Language::PT || I18N.getLanguage() == Language::P2;
      startActivityForResult(
          std::make_unique<ConfirmationActivity>(
              renderer, mappedInput, pt ? "Redefinir de f\xC3\xA1brica?" : "Factory reset?",
              pt ? "Os ajustes voltam ao padr\xC3\xA3o e o aparelho reinicia. Livros, destaques, vocabul\xC3\xA1rio e dicion\xC3\xA1rios no cart\xC3\xA3o SD s\xC3\xA3o mantidos."
                 : "Settings go back to defaults and the device restarts. Books, highlights, vocabulary and dictionaries on the SD card are kept.",
              pt ? "Cancelar" : "Cancel", pt ? "Redefinir" : "Reset"),
          [](const ActivityResult& result) {
            if (result.isCancelled) return;
            Storage.remove(CrossPointSettings::getFilePath());
            delay(100);
            ESP.restart();
          });
      break;
    }
    case A_STOCK_NETWORK: stock(SettingsSection::Network); break;
    case A_STOCK_GENERAL: stock(SettingsSection::General); break;
    case A_STOCK_DISPLAY: stock(SettingsSection::Display); break;
    case A_STOCK_READER: stock(SettingsSection::Reader); break;
    case A_STOCK_CONTROLS: stock(SettingsSection::Controls); break;
    case A_STOCK_LIBRARY: stock(SettingsSection::Library); break;
    default: break;
  }
}
