#pragma once

#include <array>
#include <string>

#include "activities/UiListActivity.h"

// Temporary "Ferramentas" hub behind the dock: keeps the existing tools reachable
// (Files, Transfer, OPDS catalogs, Plugins) plus the owner-name setting for the Desktop greeting.
// The full tool grid replaces this in a later batch.
class ToolsHubActivity final : public UiListActivity {
  enum Row : int16_t { FILES, TRANSFER, OPDS, PLUGINS, NAME };
  std::array<freeink::ui::ListItem, 5> rows_{};
  std::array<int16_t, 5> actions_{};
  int count_ = 0;
  std::string nameLabel_;
  bool hasOpds_ = false;

  void rebuild();
  int listCount() const override { return count_; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  void drawChrome() override;

 public:
  ToolsHubActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
};
