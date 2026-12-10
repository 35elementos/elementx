#include "LockSettingsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <memory>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/lock/LockScreenActivity.h"
#include "components/UITheme.h"
#include "util/LockPin.h"

namespace fui = freeink::ui;

namespace {
enum MenuItem { ITEM_ENABLE = 0, ITEM_SET };

bool isPt() {
  const auto lang = I18n::getInstance().getLanguage();
  return lang == Language::PT || lang == Language::P2;
}
}  // namespace

LockSettingsActivity::LockSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("LockSettings", renderer, mappedInput) {}

void LockSettingsActivity::onEnter() {
  UiListActivity::onEnter();
  for (int i = 0; i < ITEM_COUNT; i++) rowItems_[i].actionValue = static_cast<int16_t>(i);
  rowItems_[ITEM_ENABLE].label = tr(STR_LOCK_PIN);
  rowItems_[ITEM_SET].label = isPt() ? "Definir PIN" : "Set PIN";
}

const char* LockSettingsActivity::headerTitle() const { return tr(STR_LOCK_PIN); }

void LockSettingsActivity::openSetPin() {
  if (auto activity = makeUniqueNoThrow<LockScreenActivity>(renderer, mappedInput, LockScreenActivity::Mode::SetPin)) {
    startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
  } else {
    LOG_ERR("LOCKSET", "OOM: LockScreenActivity");
  }
}

void LockSettingsActivity::activateIndex(const int index) {
  nav.selected = index;
  app.clearTapFlash();
  if (index == ITEM_ENABLE) {
    if (lockpin::isActive()) {
      lockpin::clear();
      SETTINGS.saveToFile();
    } else {
      // Enabling needs a PIN first; the set flow turns the lock on once confirmed.
      openSetPin();
      return;
    }
  } else if (index == ITEM_SET) {
    openSetPin();
    return;
  } else {
    return;
  }
  requestUpdate();
}

void LockSettingsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  GUI.setCheckboxRow(rowItems_[ITEM_ENABLE], lockpin::isActive());
  rowItems_[ITEM_SET].value = lockpin::isActive() ? (isPt() ? "Alterar" : "Change") : "";

  fui::ListProps props;
  props.items = rowItems_;
  props.count = ITEM_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
