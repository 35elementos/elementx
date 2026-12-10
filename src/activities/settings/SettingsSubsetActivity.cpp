#include "SettingsSubsetActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

SettingsSubsetActivity::SettingsSubsetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, StrId title,
                                               std::span<const char* const> keys)
    : UiListActivity("SettingsSubset", renderer, mappedInput), title_(title), keys_(keys.begin(), keys.end()) {}

void SettingsSubsetActivity::onEnter() {
  UiListActivity::onEnter();
  rebuildRows();
}

void SettingsSubsetActivity::rebuildRows() {
  const auto all = getSettingsList();
  rows_.clear();
  rows_.reserve(keys_.size());
  for (const char* key : keys_) {
    const auto it = std::find_if(all.begin(), all.end(), [key](const SettingInfo& s) {
      return s.key != nullptr && std::strcmp(s.key, key) == 0;
    });
    if (it != all.end()) rows_.push_back(*it);
  }
  rowValues_.assign(rows_.size(), std::string());
  rowItems_.clear();
  rowItems_.reserve(rows_.size());
  for (size_t i = 0; i < rows_.size(); i++) {
    fui::ListItem item;
    item.label = I18N.get(rows_[i].nameId);
    item.actionValue = static_cast<int16_t>(i);
    rowItems_.push_back(item);
  }
}

std::string SettingsSubsetActivity::settingValueText(const SettingInfo& setting) {
  if (setting.type == SettingType::ENUM && setting.valuePtr != nullptr) {
    const uint8_t value = SETTINGS.*(setting.valuePtr);
    const auto enumLabels = setting.enumLabels();
    if (value >= enumLabels.size()) return "";
    return I18N.get(enumLabels[value]);
  }
  if (setting.type == SettingType::ENUM && setting.valueGetter) {
    const uint8_t value = setting.valueGetter();
    if (!setting.enumStringValues.empty() && value < setting.enumStringValues.size()) {
      return setting.enumStringValues[value];
    }
    const auto enumLabels = setting.enumLabels();
    if (value < enumLabels.size()) return I18N.get(enumLabels[value]);
    return "";
  }
  if (setting.type == SettingType::VALUE && setting.valuePtr != nullptr) {
    return std::to_string(SETTINGS.*(setting.valuePtr));
  }
  return "";
}

void SettingsSubsetActivity::saveAndRebuild(int index) {
  SETTINGS.saveToFile();
  rebuildRows();
  nav.selected = std::min(index, listCount() - 1);
}

void SettingsSubsetActivity::activateRow(int index) {
  // Copy the row's interaction fields first: saveAndRebuild() below
  // replaces rows_, so nothing below may borrow from it.
  const SettingInfo row = rows_[index];
  const StrId nameId = row.nameId;
  const SettingType type = row.type;
  const auto valuePtr = row.valuePtr;
  const std::vector<StrId> labels(row.enumLabels().begin(), row.enumLabels().end());
  const std::vector<std::string> stringLabels = row.enumStringValues;
  const auto valueGetter = row.valueGetter;
  const auto valueSetter = row.valueSetter;
  const auto valueRange = row.valueRange;

  if (type == SettingType::TOGGLE && valuePtr != nullptr) {
    // Parenthesize the member-pointer dereference: unary ! binds tighter
    // than .* , so !SETTINGS.*valuePtr would negate SETTINGS itself.
    const bool current = SETTINGS.*valuePtr != 0;
    SETTINGS.*valuePtr = current ? 0 : 1;
    saveAndRebuild(index);
  } else if (type == SettingType::ENUM && valuePtr != nullptr) {
    const uint8_t current = SETTINGS.*valuePtr;
    if (labels.size() > 2) {
      optionPopup.show(nameId, labels.data(), static_cast<int>(labels.size()), current,
                       [this, valuePtr, index](int selected) {
                         SETTINGS.*valuePtr = static_cast<uint8_t>(selected);
                         saveAndRebuild(index);
                       });
      return;
    }
    SETTINGS.*valuePtr = static_cast<uint8_t>((current + 1) % std::max<size_t>(labels.size(), 1));
    saveAndRebuild(index);
  } else if (type == SettingType::ENUM && valueGetter && valueSetter) {
    const uint8_t current = valueGetter();
    const size_t total = !stringLabels.empty() ? stringLabels.size() : labels.size();
    if (total > 2) {
      if (!stringLabels.empty()) {
        optionPopup.show(nameId, stringLabels, current, [this, valueSetter, index](int selected) {
          valueSetter(static_cast<uint8_t>(selected));
          saveAndRebuild(index);
        });
      } else {
        optionPopup.show(nameId, labels.data(), static_cast<int>(labels.size()), current,
                         [this, valueSetter, index](int selected) {
                           valueSetter(static_cast<uint8_t>(selected));
                           saveAndRebuild(index);
                         });
      }
      return;
    }
    valueSetter(static_cast<uint8_t>((current + 1) % std::max<size_t>(total, 1)));
    saveAndRebuild(index);
  } else if (type == SettingType::VALUE && valuePtr != nullptr) {
    const int8_t current = SETTINGS.*valuePtr;
    if (current + valueRange.step > valueRange.max) {
      SETTINGS.*valuePtr = valueRange.min;
    } else {
      SETTINGS.*valuePtr = static_cast<int8_t>(current + valueRange.step);
    }
    saveAndRebuild(index);
  }
  // Other types (ACTION/STRING) never occur in a subset; ignore.
}

bool SettingsSubsetActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void SettingsSubsetActivity::activateIndex(int index) {
  if (optionPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  // A lingering tap flash would gray an unrelated element on return.
  app.clearTapFlash();
  nav.selected = index;
  activateRow(index);
  requestUpdate();
}

void SettingsSubsetActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void SettingsSubsetActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Content below the GUI.drawHeader band, above the button hints.
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  // rowItems_ (label/actionValue) was built by rebuildRows(); only the
  // live value text needs refreshing here, by assigning into the existing
  // rowValues_ strings (no vector growth).
  for (size_t i = 0; i < rows_.size(); i++) {
    const auto& setting = rows_[i];
    const auto labels = setting.enumLabels();
    const bool checkbox = setting.type == SettingType::TOGGLE ||
                          (setting.type == SettingType::ENUM && setting.enumStringValues.empty() &&
                           labels.size() == 2 && labels[0] == StrId::STR_STATE_OFF && labels[1] == StrId::STR_STATE_ON);
    if (checkbox && (setting.valuePtr || setting.valueGetter)) {
      const bool checked = setting.valuePtr ? SETTINGS.*(setting.valuePtr) != 0 : setting.valueGetter() != 0;
      rowValues_[i].clear();
      GUI.setCheckboxRow(rowItems_[i], checked);
    } else {
      rowValues_[i] = settingValueText(setting);
      rowItems_[i].value = rowValues_[i].empty() ? nullptr : rowValues_[i].c_str();
    }
  }

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowItems_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;               // air between the value and the row edge
  // Touch uses the standard list sizing, as in the flat Settings screen.
  props.labelText = mappedInput.hasTouch() ? screen.theme().bodyText : screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void SettingsSubsetActivity::drawFooter() {
  const int selected = nav.selected;
  bool picker = false;
  if (selected >= 0 && selected < listCount() && rows_[selected].type == SettingType::ENUM) {
    const size_t count = !rows_[selected].enumStringValues.empty() ? rows_[selected].enumStringValues.size()
                                                                   : rows_[selected].enumLabels().size();
    picker = count > 2;
  }
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), picker ? tr(STR_SELECT) : tr(STR_TOGGLE), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
