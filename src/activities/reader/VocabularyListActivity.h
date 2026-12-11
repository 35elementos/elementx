#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/elementx/ExUi.h"

// ElementX Vocabulário: reads the /Vocabulary.txt JSONL history written by VocabularyStore and lists the saved
// words, newest first, five per page ("x/y" pager, swipe / arrows / page keys; no scrolling). Each row shows the
// word, a short definition and the book. Tap opens the stored definition; long-press (or hold Confirm) offers
// Open / Delete / export (Markdown, Anki TSV).
//
// Definitions are not held with the list beyond a short snippet: each row keeps the metadata plus the byte offset
// of its record, and the full definition is re-read from the file when a row is opened.
class VocabularyListActivity final : public Activity {
 public:
  explicit VocabularyListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Entry {
    std::string word;
    std::string headword;
    std::string title;
    std::string chapter;
    std::string snippet;  // first lines of the definition, single line, for the list row
    uint16_t page = 0;
    uint32_t fileOffset = 0;  // byte offset of the record in /Vocabulary.txt
  };

  // Newest entries win: older ones past the cap are dropped on load.
  static constexpr size_t kMaxEntries = 150;
  // A VocabularyStore record stays under ~3 KB by construction (bounded fields); the line budget leaves ample
  // margin for externally edited tails while keeping the streaming buffer small.
  static constexpr size_t kMaxLineBytes = 8 * 1024;
  static constexpr int kRowsPerPage = 5;

  int count() const { return static_cast<int>(entries.size()); }
  int pageCount() const { return std::max(1, (count() + kRowsPerPage - 1) / kRowsPerPage); }
  ex::Box rowBox(int slot) const;
  void drawRow(const Entry& entry, ex::Box box, bool focus) const;
  void drawPager();
  void turnPage(int dir);
  void select(int index);

  bool loadEntries();
  // Stream the history file record by record, calling `visitor` with each complete line and its byte offset.
  // Overlong lines are skipped, never buffered past the line budget. Returns false on a read error.
  static bool streamVocabularyRecords(const std::function<bool(const std::string& line, uint32_t offset)>& visitor);
  // Re-read one record's definition straight from the file.
  bool readDefinitionAt(uint32_t offset, std::string& out) const;
  void openDefinition(int index);
  void showRowActions(int index);
  void deleteEntry(int index);
  void exportMarkdown();
  void exportAnki();
  void showExportResult(StrId message);
  void handleTap(int x, int y);

  std::vector<Entry> entries;
  OptionPopup confirmPopup;
  int pg = 0;     // current page
  int sel = 0;    // selected entry (keys)
  bool focusShown = false;
  bool loadFailed = false;  // true when the history could not be read at all
  ex::Box prevBox{0, 0, 0, 0}, nextBox{0, 0, 0, 0};
  bool lockConfirm = false;
};
