#include "AboutActivity.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_mac.h>

#include <cstdio>
#include <utility>

#include "CreditsActivity.h"
#include "I18nKeys.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
enum MenuItem {
  ITEM_DEVICE = 0,
  ITEM_FIRMWARE,
  ITEM_CHIP,
  ITEM_FLASH,
  ITEM_DISPLAY,
  ITEM_RESOLUTION,
  ITEM_TOUCH,
  ITEM_FRONTLIGHT,
  ITEM_RTC,
  ITEM_IMU,
  ITEM_MAC,
  // ElementX credits entry: opens the dedicated credits screen. Unlike the
  // hardware rows above, its label is translated (see AboutActivity.cpp).
  ITEM_CREDITS,
};

// Deliberately hardcoded English, exempt from the tr() rule: support reads
// these screenshots across every device language, so the labels must be
// identical on every unit.
const char* const menuNames[ITEM_MAC + 1] = {
    "Device", "Firmware",          "Chip",        "Flash", "Display Controller", "Resolution", "Touch", "Frontlight",
    "RTC",    "Tilt Sensor (IMU)", "MAC Address",
};

// Chip part numbers, not user prose — deliberately untranslated.
const char* displayControllerName(const BoardConfig::DisplayController c) {
  switch (c) {
    case BoardConfig::DisplayController::SSD1677:
      return "SSD1677";
    case BoardConfig::DisplayController::UC8253:
      return "UC8253";
    case BoardConfig::DisplayController::ED2208:
      return "ED2208";
    case BoardConfig::DisplayController::LgfxEpd:
      return "LovyanGFX EPD";
    case BoardConfig::DisplayController::IT8951:
      return "IT8951";
    case BoardConfig::DisplayController::UC8279:
      return "UC8279";
    case BoardConfig::DisplayController::UC8179:
      return "UC8179";
    case BoardConfig::DisplayController::UC8279C:
      return "UC8279C";
  }
  return "?";
}

const char* touchControllerName(const BoardConfig::TouchController c) {
  switch (c) {
    case BoardConfig::TouchController::None:
      return nullptr;
    case BoardConfig::TouchController::Chsc6x:
      return "CHSC6X";
    case BoardConfig::TouchController::Gt911:
      return "GT911";
    case BoardConfig::TouchController::Ft5x06:
      return "FT5x06";
    case BoardConfig::TouchController::Ft6336u:
      return "FT6336U";
    case BoardConfig::TouchController::Gslx680:
      return "GSLX680";
  }
  return nullptr;
}

// ElementX no-scroll About: 12 rows do not fit on one 480x800 page, so the
// hub splits the hardware rows into two groups (6 + 5) plus Credits.
constexpr MenuItem DEVICE_ITEMS[] = {ITEM_DEVICE, ITEM_CHIP, ITEM_FLASH, ITEM_DISPLAY, ITEM_RESOLUTION, ITEM_TOUCH};
constexpr MenuItem SYSTEM_ITEMS[] = {ITEM_FIRMWARE, ITEM_FRONTLIGHT, ITEM_RTC, ITEM_IMU, ITEM_MAC};
}  // namespace

AboutActivity::AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Group group)
    : UiListActivity("About", renderer, mappedInput), group_(group) {}

const char* AboutActivity::headerTitle() const {
  switch (group_) {
    case Group::Device:
      return tr(STR_ABOUT_DEVICE);
    case Group::System:
      return tr(STR_CAT_SYSTEM);
    case Group::Hub:
      break;
  }
  return tr(STR_ABOUT);
}

void AboutActivity::onEnter() {
  // Populate the values and visible rows BEFORE the base onEnter(): it
  // issues requestUpdate(), and listCount() must already be final when the
  // render task builds the screen, or it would briefly see an empty list.
  char buf[32];
  // Hardware and firmware information is fixed after boot; fill it once here.
  // BoardConfig::ACTIVE reflects RUNTIME detection: selectDevice() picked the
  // profile and applyXteinkDisplayController() may have promoted the display
  // controller to the panel actually found on the bus.
  rowValues_[ITEM_DEVICE] = BoardConfig::ACTIVE.name;
  rowValues_[ITEM_FIRMWARE] = CROSSPOINT_VERSION;
  snprintf(buf, sizeof(buf), "%s rev %u", ESP.getChipModel(), static_cast<unsigned>(ESP.getChipRevision()));
  rowValues_[ITEM_CHIP] = buf;
  snprintf(buf, sizeof(buf), "%u MB", static_cast<unsigned>(ESP.getFlashChipSize() / (1024u * 1024u)));
  rowValues_[ITEM_FLASH] = buf;
  rowValues_[ITEM_DISPLAY] = displayControllerName(BoardConfig::ACTIVE.displayController);
  snprintf(buf, sizeof(buf), "%ux%u", static_cast<unsigned>(BoardConfig::ACTIVE.displayWidth),
           static_cast<unsigned>(BoardConfig::ACTIVE.displayHeight));
  rowValues_[ITEM_RESOLUTION] = buf;
  const char* touch = touchControllerName(BoardConfig::ACTIVE.touch.controller);
  rowValues_[ITEM_TOUCH] = touch ? touch : "No";
  rowValues_[ITEM_FRONTLIGHT] = Frontlight.present() ? "Yes" : "No";
  rowValues_[ITEM_RTC] = halClock.isAvailable() ? "Yes" : "No";
  rowValues_[ITEM_IMU] = halTiltSensor.isAvailable() ? "Yes" : "No";
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  rowValues_[ITEM_MAC] = buf;

  // Visible rows depend on the group. Hardware labels are deliberately
  // hardcoded English (menuNames covers them): support reads these
  // screenshots across every device language, so the labels must be
  // identical on every unit. Group and credits labels are translated.
  visibleCount_ = 0;
  const auto addInfo = [this](int item) {
    if (visibleCount_ >= ITEM_COUNT) return;  // Guard: a future group-table edit must not overrun the row arrays.
    rowItems_[visibleCount_].label = menuNames[item];
    rowItems_[visibleCount_].actionValue = static_cast<int16_t>(visibleCount_);
    rowKinds_[visibleCount_] = RowKind::Info;
    visibleItems_[visibleCount_] = item;
    visibleCount_++;
  };
  const auto addGroup = [this](const char* label, RowKind kind) {
    if (visibleCount_ >= ITEM_COUNT) return;  // Guard: see addInfo.
    rowItems_[visibleCount_].label = label;
    rowItems_[visibleCount_].actionValue = static_cast<int16_t>(visibleCount_);
    rowKinds_[visibleCount_] = kind;
    visibleItems_[visibleCount_] = -1;
    visibleCount_++;
  };
  switch (group_) {
    case Group::Hub:
      addGroup(tr(STR_ABOUT_DEVICE), RowKind::GroupDevice);
      addGroup(tr(STR_CAT_SYSTEM), RowKind::GroupSystem);
      // The credits entry is translated, unlike the hardware rows: it names
      // the ElementX author, so it must read naturally in the device language.
      addGroup(tr(STR_ABOUT_CREDITS), RowKind::Credits);
      break;
    case Group::Device:
      for (MenuItem item : DEVICE_ITEMS) addInfo(item);
      break;
    case Group::System:
      for (MenuItem item : SYSTEM_ITEMS) addInfo(item);
      break;
  }

  UiListActivity::onEnter();
}

void AboutActivity::activateIndex(int index) {
  if (index < 0 || index >= visibleCount_) return;
  // Clear any tap flash for this tap (including no-op taps on informational
  // rows) so it can't gray an element on the next screen (UiListActivity
  // contract).
  app.clearTapFlash();
  switch (rowKinds_[index]) {
    case RowKind::Info:
      return;  // Hardware rows are informational.
    case RowKind::GroupDevice:
    case RowKind::GroupSystem: {
      const Group group = rowKinds_[index] == RowKind::GroupDevice ? Group::Device : Group::System;
      if (auto activity = makeUniqueNoThrow<AboutActivity>(renderer, mappedInput, group)) {
        startActivityForResult(std::move(activity), nullptr);
      } else {
        LOG_ERR("ABOUT", "OOM: AboutActivity group");
      }
      return;
    }
    case RowKind::Credits:
      if (auto activity = makeUniqueNoThrow<CreditsActivity>(renderer, mappedInput)) {
        startActivityForResult(std::move(activity), nullptr);
      } else {
        LOG_ERR("ABOUT", "OOM: CreditsActivity");
      }
      return;
  }
}

void AboutActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  for (int i = 0; i < visibleCount_; i++) {
    rowItems_[i].value = visibleItems_[i] >= 0 ? rowValues_[visibleItems_[i]].c_str() : nullptr;
  }

  fui::ListProps props;
  props.items = rowItems_;
  props.count = static_cast<uint16_t>(visibleCount_);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 1;
  syncListViewport(screen, props);
  screen.list(props);
}
