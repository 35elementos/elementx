#pragma once

#include <I18n.h>

#include <span>
#include <string>
#include <vector>

#include "SettingsList.h"
#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Generic sub-screen for a fixed subset of the shared settings list
// (ElementX no-scroll settings): renders the SettingInfo rows whose `key`
// is in `keys`, in that order, with the same toggle / enum / value
// interaction as the flat Settings screen. Rows are read from
// getSettingsList() on entry, so board gating (touch, frontlight, X4 Pro)
// matches the flat list; values are read and written through the shared
// descriptors, so no saved value changes — only the organization differs.
// A key absent from the list (e.g. a touch-only row on a button board)
// is skipped, so the same subset works across boards.
class SettingsSubsetActivity final : public UiListActivity {
 public:
  SettingsSubsetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, StrId title,
                         std::span<const char* const> keys);

  void onEnter() override;

 private:
  const StrId title_;
  const std::vector<const char*> keys_;
  std::vector<SettingInfo> rows_;

  // Row structure (label/actionValue), rebuilt only when the row set may
  // have changed; rowValues_ holds the live value text, refreshed every
  // buildScreen() by assigning into the existing strings.
  std::vector<std::string> rowValues_;
  std::vector<freeink::ui::ListItem> rowItems_;
  OptionPopup optionPopup;

  void rebuildRows();
  static std::string settingValueText(const SettingInfo& setting);
  void activateRow(int index);
  void saveAndRebuild(int index);

  int listCount() const override { return static_cast<int>(rows_.size()); }
  const char* headerTitle() const override { return I18N.get(title_); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  void drawFooter() override;
  void render(RenderLock&& lock) override;
};
