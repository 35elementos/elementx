#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Vocabulary history browser: reads the /Vocabulary.txt JSONL history
// written by VocabularyStore and lists looked-up words, newest first.
// Tapping a word reopens its stored definition; long-press offers export of
// the whole list (Markdown / Anki TSV).
//
// Definitions are not held with the list: each row keeps only the metadata
// plus the byte offset of its record, and the definition is re-read from the
// file when a row is opened, so a long history stays cheap in RAM.
class VocabularyListActivity final : public UiListActivity {
 public:
  explicit VocabularyListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  struct Entry {
    std::string word;
    std::string headword;
    std::string title;
    std::string chapter;
    uint16_t page = 0;
    uint32_t fileOffset = 0;  // byte offset of the record in /Vocabulary.txt
  };

  // Newest entries win: older ones past the cap are dropped on load.
  static constexpr size_t kMaxEntries = 150;
  // A VocabularyStore record stays under ~3 KB by construction (bounded
  // fields); the line budget leaves ample margin for externally edited tails
  // while keeping the streaming buffer small.
  static constexpr size_t kMaxLineBytes = 8 * 1024;

  int listCount() const override { return static_cast<int>(entries.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
  bool handleCustomInput() override;
  bool handleButtons() override;

  void rebuildRowItems();
  bool loadEntries();
  // Stream the history file record by record, calling `visitor` with each
  // complete line and its byte offset. Overlong lines are skipped, never
  // buffered past the line budget. Returns false on a read error.
  static bool streamVocabularyRecords(
      const std::function<bool(const std::string& line, uint32_t offset)>& visitor);
  // Re-read one record's definition straight from the file.
  bool readDefinitionAt(uint32_t offset, std::string& out) const;
  void openDefinition(int index);
  void showRowActions(int index);
  void exportMarkdown();
  void exportAnki();
  void showExportResult(StrId message);

  std::vector<Entry> entries;
  std::vector<std::string> entrySubtitles;
  std::vector<freeink::ui::ListItem> rowItems;
  OptionPopup confirmPopup;
  bool loadFailed = false;  // true when the history could not be read at all
};
