#include "CreditsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "I18nKeys.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
enum MenuItem {
  ITEM_CREDIT_LINE = 0,
  ITEM_HANDLE,
};
}  // namespace

CreditsActivity::CreditsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("Credits", renderer, mappedInput) {}

const char* CreditsActivity::headerTitle() const { return tr(STR_ABOUT_CREDITS); }

void CreditsActivity::onEnter() {
  UiListActivity::onEnter();
  rowItems_[ITEM_CREDIT_LINE].label = tr(STR_ABOUT_CREDITS_TEXT);
  rowItems_[ITEM_HANDLE].label = "@35elementos";
}

void CreditsActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems_;
  props.count = ITEM_COUNT;
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  // The credit line is a full sentence; let it wrap instead of truncating.
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
