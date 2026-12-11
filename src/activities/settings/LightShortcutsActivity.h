#pragma once

#include <I18n.h>

#include "activities/UiListActivity.h"

// ElementX light-shortcut hub (Ajustes -> Botões -> Atalhos da luz frontal):
// one switch per frontlight shortcut — L+R chord, Power double-click, Home
// hold — each persisted on its own setting, all on by default. The chord and
// Home-hold switches are new settings; the Power double-click reuses the
// existing doubleClickPwrLight switch. Toggling a row saves immediately.
// A row whose gesture is bound to another action is shown disabled, with
// that binding as its subtitle, instead of a switch that would do nothing.
class LightShortcutsActivity final : public UiListActivity {
 public:
  LightShortcutsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("LightShortcuts", renderer, mappedInput) {}

  static constexpr int ITEM_COUNT = 3;

 private:
  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};

  int listCount() const override { return ITEM_COUNT; }
  const char* headerTitle() const override { return tr(STR_LIGHT_SHORTCUTS); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawFooter() override;
};
