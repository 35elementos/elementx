#pragma once
#include <string>

#include "activities/UiListActivity.h"

// Read-only device information: detected hardware (device profile, display
// controller, touch, frontlight, RTC, IMU), firmware version, and MAC address.
// ElementX no-scroll settings: 12 rows do not fit on one 480x800 page, so
// About is a hub with two groups — Device (hardware identity) and System
// (firmware and subsystems) — plus the Credits entry. Hardware rows are
// informational; activating one does nothing. The last row ("Créditos")
// opens the dedicated ElementX credits screen.
class AboutActivity final : public UiListActivity {
 public:
  // Which level of the About hub this instance shows. Hub is the top level
  // (Device / System / Credits); Device and System show one group's rows.
  enum class Group { Hub, Device, System };

  explicit AboutActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Group group = Group::Hub);

  static constexpr int ITEM_COUNT = 12;

  void onEnter() override;

 private:
  // What activating a visible row does (hub level only; group rows are
  // informational, like the hardware rows).
  enum class RowKind { Info, GroupDevice, GroupSystem, Credits };

  int listCount() const override { return visibleCount_; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;

  const Group group_;
  int visibleCount_ = 0;
  RowKind rowKinds_[ITEM_COUNT]{};
  // MenuItem index per visible slot (-1 for the group and credits rows,
  // which have no hardware value); values are assigned in buildScreen().
  int visibleItems_[ITEM_COUNT]{};
  std::string rowValues_[ITEM_COUNT];
  freeink::ui::ListItem rowItems_[ITEM_COUNT]{};
};
