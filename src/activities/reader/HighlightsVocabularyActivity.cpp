#include "HighlightsVocabularyActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include "ClippingStore.h"
#include "HighlightsListActivity.h"
#include "MappedInputManager.h"
#include "VocabularyListActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

HighlightsVocabularyActivity::HighlightsVocabularyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("HighlightsVocabulary", renderer, mappedInput) {}

void HighlightsVocabularyActivity::onEnter() {
  UiListActivity::onEnter();
  refreshSubtitle();
  rebuildRowItems();
}

void HighlightsVocabularyActivity::refreshSubtitle() {
  // A directory listing only: no store is loaded, so entering this screen
  // never disturbs the reader's loaded highlights.
  std::vector<std::string> stores;
  highlightsSubtitle.clear();
  if (CLIPPINGS.listStorePaths(stores) && !stores.empty()) {
    highlightsSubtitle = std::to_string(stores.size()) + " " + tr(STR_BOOKS);
  }
}

const char* HighlightsVocabularyActivity::headerTitle() const { return tr(STR_HIGHLIGHTS_AND_VOCABULARY); }

void HighlightsVocabularyActivity::rebuildRowItems() {
  rowItems.clear();
  rowItems.reserve(2);

  fui::ListItem highlights;
  highlights.label = tr(STR_HIGHLIGHTS);
  // Leave subtitle null (not an empty string) when there is nothing to
  // show: the list renderer reserves subtitle height for a non-null pointer.
  highlights.subtitle = highlightsSubtitle.empty() ? nullptr : highlightsSubtitle.c_str();
  highlights.icon = listIconFor(UIIcon::Bookmark, 32);
  highlights.actionValue = 0;
  rowItems.push_back(highlights);

  fui::ListItem vocabulary;
  vocabulary.label = tr(STR_VOCABULARY);
  vocabulary.subtitle = nullptr;
  vocabulary.icon = listIconFor(UIIcon::Book, 32);
  vocabulary.actionValue = 1;
  rowItems.push_back(vocabulary);
}

void HighlightsVocabularyActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  if (index == 0) {
    auto activity = makeUniqueNoThrow<HighlightsListActivity>(renderer, mappedInput);
    if (!activity) {
      LOG_ERR("CLIP", "OOM: HighlightsListActivity");
      return;
    }
    startActivityForResult(std::move(activity), [this](const ActivityResult&) {
      // Counts may have changed (a highlight deleted); re-read them.
      // onEnter does not re-run on pop, so refresh explicitly.
      refreshSubtitle();
      rebuildRowItems();
      requestUpdate();
    });
    return;
  }
  auto activity = makeUniqueNoThrow<VocabularyListActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("VOCAB", "OOM: VocabularyListActivity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}

bool HighlightsVocabularyActivity::handleButtons() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }
  return false;
}

void HighlightsVocabularyActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
  screen.list(props);
}
