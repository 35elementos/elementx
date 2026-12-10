#include "LightShortcutsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "HomeButtonSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
// One row per frontlight shortcut, in the order the hub presents them. The
// labels reuse the existing chord / power double-click strings so the hub
// reads the same as the Controls list; the Home-hold label is hub-specific
// because the Home picker calls the same gesture "Long Press" without
// naming the key.
struct LightShortcutRow {
  StrId label;
  uint8_t CrossPointSettings::* field;
};
constexpr LightShortcutRow ROWS[LightShortcutsActivity::ITEM_COUNT] = {
    {StrId::STR_BTN_BOTH_TOGETHER, &CrossPointSettings::lightShortcutChordEnabled},
    {StrId::STR_DBL_CLICK_PWR_LIGHT, &CrossPointSettings::doubleClickPwrLight},
    {StrId::STR_LIGHT_SHORTCUT_HOME_HOLD, &CrossPointSettings::lightShortcutHomeHoldEnabled},
};

// A hub row only switches something while its gesture still means "toggle
// the frontlight". A chord or Home hold the user bound to another action
// keeps that action, so the hub switch would silently do nothing there;
// that row is shown disabled instead, with the current binding as its
// subtitle. The Power double-click is a dedicated detector, so its row
// always applies.
bool rowApplicable(int index) {
  switch (index) {
    case 0:
      return SETTINGS.sideChordAction == static_cast<uint8_t>(HomeButtonAction::ToggleFrontlight);
    case 1:
      return true;
    case 2: {
      const auto configured = static_cast<HomeButtonAction>(SETTINGS.homeButtonLongPressAction);
      return configured == HomeButtonAction::Ignore || configured == HomeButtonAction::ToggleFrontlight;
    }
    default:
      return false;
  }
}

// Current binding of a gesture whose hub row is disabled, shown as the
// row's subtitle so the user sees what the gesture does instead.
const char* rowBindingLabel(int index) {
  const uint8_t raw = index == 0 ? SETTINGS.sideChordAction : SETTINGS.homeButtonLongPressAction;
  const size_t action =
      raw < static_cast<uint8_t>(HomeButtonAction::Count) ? raw : static_cast<size_t>(HomeButtonAction::Ignore);
  return I18N.get(home_button::ACTION_LABELS[action]);
}
}  // namespace

void LightShortcutsActivity::activateIndex(int index) {
  if (index < 0 || index >= listCount() || !rowApplicable(index)) return;
  mappedInput.resetHomeButtonInput();
  app.clearTapFlash();
  nav.selected = index;
  SETTINGS.*(ROWS[index].field) = SETTINGS.*(ROWS[index].field) == 0 ? 1 : 0;
  SETTINGS.saveToFile();
  requestUpdate();
}

void LightShortcutsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  for (int i = 0; i < listCount(); ++i) {
    rowItems_[i].label = I18N.get(ROWS[i].label);
    rowItems_[i].actionValue = static_cast<int16_t>(i);
    // Button navigation can still land on a disabled row, so activateIndex
    // re-checks applicability; enabled=false only greys the row and skips
    // touch routing. Reset both fields every build: rows are reused.
    const bool applicable = rowApplicable(i);
    rowItems_[i].enabled = applicable;
    rowItems_[i].subtitle = applicable ? nullptr : rowBindingLabel(i);
    GUI.setCheckboxRow(rowItems_[i], SETTINGS.*(ROWS[i].field) != 0);
  }
  fui::ListProps props;
  props.items = rowItems_;
  props.count = listCount();
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  // Keep the shortcut name and its checkbox at the same visual weight.
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void LightShortcutsActivity::drawFooter() {
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_TOGGLE), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
