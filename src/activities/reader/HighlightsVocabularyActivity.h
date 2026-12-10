#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// Highlights & Vocabulary home (ElementX prototype: Ferramentas → Destaques
// e vocabulário): two rows, Highlights opens the highlights browser grouped
// by book, Vocabulary opens the saved-words list. Reached from
// Settings → Reader, next to the direct Vocabulary row.
class HighlightsVocabularyActivity final : public UiListActivity {
 public:
  explicit HighlightsVocabularyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;

 private:
  int listCount() const override { return 2; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleButtons() override;
  const char* headerTitle() const override;

  void rebuildRowItems();
  void refreshSubtitle();

  std::string highlightsSubtitle;  // "<n> books" while any book has highlights, else empty
  std::vector<freeink::ui::ListItem> rowItems;
};
