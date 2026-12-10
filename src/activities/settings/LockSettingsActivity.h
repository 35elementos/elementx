#pragma once
#include "activities/UiListActivity.h"

// Lock-screen PIN: enable toggle and "Set PIN" (entered twice).
class LockSettingsActivity final : public UiListActivity {
 public:
  explicit LockSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  static constexpr int ITEM_COUNT = 2;

  void onEnter() override;

 private:
  int listCount() const override { return ITEM_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  void openSetPin();

  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
