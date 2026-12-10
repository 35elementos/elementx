#pragma once

#include "activities/UiListActivity.h"

// ElementX credits: a dedicated read-only screen opened from About.
// Two rows, no actions: the ElementX credit line and the author's handle.
class CreditsActivity final : public UiListActivity {
 public:
  explicit CreditsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  static constexpr int ITEM_COUNT = 2;

  void onEnter() override;

 private:
  int listCount() const override { return ITEM_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int) override {}
  const char* headerTitle() const override;

  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
