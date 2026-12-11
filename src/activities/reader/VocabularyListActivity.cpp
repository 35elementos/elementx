#include "VocabularyListActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cctype>
#include <functional>

#include "DictionaryDefinitionActivity.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/elementx/ExUi.h"
#include "components/elementx/ExFonts.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"
#include "vocabulary/VocabularyStore.h"

namespace {

constexpr int ENTER_ACTIONS_MODE_MS = 700;
constexpr size_t kSnippetBytes = 160;
constexpr const char* kMarkdownPath = "/Vocabulary.md";
constexpr const char* kAnkiPath = "/Vocabulary-anki.txt";

// Extract the string value of "key" from one flat JSON object line. Handles
// \" \\ \/ \b \f \n \r \t and \uXXXX escapes (the writer only emits \u00XX
// for control bytes). Returns false when the key is absent or the value is
// not a JSON string. Searches from `from` so callers can walk the fields in
// record order: a definition that literally contains `"title":"` must not
// shadow the record's own title field. On success, `endPos` (when given)
// receives the offset just past the closing quote.
bool jsonStringField(const std::string& line, const char* key, std::string& out, const size_t maxBytes,
                     const size_t from = 0, size_t* endPos = nullptr) {
  out.clear();
  std::string needle = "\"";
  needle += key;
  needle += "\":\"";
  size_t pos = line.find(needle, from);
  if (pos == std::string::npos) return false;
  pos += needle.size();
  std::string value;
  for (size_t i = pos; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '"') {
      const size_t bytes = std::min(value.size(), maxBytes);
      out.assign(value.data(), utf8SafeTruncateBuffer(value.data(), bytes));
      if (endPos) *endPos = i + 1;
      return true;
    }
    if (c == '\\' && i + 1 < line.size()) {
      const char e = line[++i];
      switch (e) {
        case '"':
          value += '"';
          break;
        case '\\':
          value += '\\';
          break;
        case '/':
          value += '/';
          break;
        case 'b':
          value += '\b';
          break;
        case 'f':
          value += '\f';
          break;
        case 'n':
          value += '\n';
          break;
        case 'r':
          value += '\r';
          break;
        case 't':
          value += '\t';
          break;
        case 'u': {
          if (i + 4 >= line.size()) return false;
          const auto hexVal = [](const char h) -> int {
            if (h >= '0' && h <= '9') return h - '0';
            if (h >= 'a' && h <= 'f') return h - 'a' + 10;
            if (h >= 'A' && h <= 'F') return h - 'A' + 10;
            return -1;
          };
          uint32_t codepoint = 0;
          for (int k = 1; k <= 4; ++k) {
            const int v = hexVal(line[i + k]);
            if (v < 0) return false;
            codepoint = codepoint * 16 + static_cast<uint32_t>(v);
          }
          i += 4;
          char encoded[4];
          const char* end = utf8AppendCodepoint(encoded, codepoint);
          value.append(encoded, static_cast<size_t>(end - encoded));
          break;
        }
        default:
          return false;
      }
      continue;
    }
    if (static_cast<unsigned char>(c) < 0x20) return false;
    value += c;
  }
  return false;  // unterminated string
}

bool jsonUintField(const std::string& line, const char* key, uint32_t& out, const size_t from = 0,
                   size_t* endPos = nullptr) {
  std::string needle = "\"";
  needle += key;
  needle += "\":";
  const size_t pos = line.find(needle, from);
  if (pos == std::string::npos) return false;
  size_t i = pos + needle.size();
  while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
  if (i >= line.size() || line[i] < '0' || line[i] > '9') return false;
  uint32_t value = 0;
  while (i < line.size() && line[i] >= '0' && line[i] <= '9') {
    value = value * 10 + static_cast<uint32_t>(line[i] - '0');
    ++i;
  }
  out = value;
  if (endPos) *endPos = i;
  return true;
}

// The plain-text definition path draws a line starting with this byte in
// bold; exports strip it so the file stays plain text.
void stripHeadwordMarkers(std::string& text) {
  text.erase(std::remove(text.begin(), text.end(), DICTIONARY_PLAIN_HEADWORD_MARKER), text.end());
}

// A looked-up word can span a line break; a raw tab or newline in it would
// split a TSV row or a Markdown heading.
void sanitizeSingleLine(std::string& text) {
  for (char& c : text) {
    if (c == '\t' || c == '\r' || c == '\n') c = ' ';
  }
}

// Read the definition field of one record, walking the fields in record
// order (word, headword, definition) so a word or headword literally
// containing `"definition":"` cannot shadow the real field.
bool recordDefinition(const std::string& line, std::string& definition) {
  std::string word, headword;
  size_t pos = 0;
  jsonStringField(line, "word", word, 160, pos, &pos);
  jsonStringField(line, "headword", headword, 160, pos, &pos);
  return jsonStringField(line, "definition", definition, 2048, pos);
}

// One-line preview of a stored definition: skips the pronunciation line ("PT: /.../") and blank lines, joins the
// next lines (usually "substantivo masculino" + the first sense) with " · " and caps the length.
std::string definitionSnippet(const std::string& definition) {
  std::string out;
  size_t pos = 0;
  int taken = 0;
  while (pos < definition.size() && taken < 3 && out.size() < kSnippetBytes) {
    size_t end = definition.find('\n', pos);
    if (end == std::string::npos) end = definition.size();
    std::string line = definition.substr(pos, end - pos);
    pos = end + 1;
    line.erase(std::remove(line.begin(), line.end(), '\x01'), line.end());
    const size_t first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) continue;
    line = line.substr(first);
    // "PT: /ipa/" style pronunciation line
    if (line.size() > 4 && std::isalpha(static_cast<unsigned char>(line[0])) && line.find(": /") != std::string::npos &&
        line.find(": /") <= 3) {
      continue;
    }
    if (!out.empty()) out += " \xC2\xB7 ";
    out += line;
    ++taken;
  }
  if (out.size() > kSnippetBytes) out.assign(out.data(), utf8SafeTruncateBuffer(out.data(), kSnippetBytes));
  return out;
}

}  // namespace

bool VocabularyListActivity::streamVocabularyRecords(
    const std::function<bool(const std::string& line, uint32_t offset)>& visitor) {
  HalFile file = Storage.open(VocabularyStore::FILE_PATH, O_RDONLY);
  if (!file) return false;
  std::string line;
  line.reserve(1024);
  uint32_t lineStart = 0;
  uint32_t position = 0;
  bool skipping = false;
  char chunk[256];
  // The history file is append-only and unbounded, so a long history streams
  // for longer than the task watchdog allows. Feed it every 100 ms, the same
  // pattern SDCardManager uses for large file reads; vTaskDelay alone does
  // not feed the watchdog.
  constexpr uint32_t kYieldIntervalMs = 100;
  uint32_t lastYieldMs = millis();
  while (true) {
    const int read = file.read(chunk, sizeof(chunk));
    if (read < 0) return false;
    if (read == 0) break;
    for (int i = 0; i < read; ++i) {
      const char c = chunk[i];
      if (c == '\n') {
        // A visitor returning false means "failed", not "stop": a failed
        // write during export must fail the export, not report success.
        if (!skipping && !line.empty() && !visitor(line, lineStart)) return false;
        line.clear();
        skipping = false;
        lineStart = position + 1;
      } else if (!skipping) {
        if (line.size() >= kMaxLineBytes) {
          skipping = true;  // overlong line: drop the record, keep streaming
          line.clear();
        } else {
          line += c;
        }
      }
      ++position;
    }
    if (millis() - lastYieldMs >= kYieldIntervalMs) {
      resetTaskWatchdogIfSubscribed();
      vTaskDelay(1);  // let every other task on this core run
      lastYieldMs = millis();
    }
  }
  // A final line without a trailing newline still counts.
  if (!skipping && !line.empty() && !visitor(line, lineStart)) return false;
  return true;
}

bool VocabularyListActivity::loadEntries() {
  entries.clear();
  // Bounded worst case, so the heap gate below is honest: each entry keeps
  // at most 160 + 160 + 160 + 128 bytes of fields plus a subtitle capped at
  // 192 bytes, i.e. 800 bytes x 150 entries = 120 KB of small heap blocks,
  // which prefer internal RAM. Typical histories are far smaller (short
  // strings use SSO). Refuse the load rather than aborting on a fragmented
  // heap; the title/chapter caps are display-only, the file keeps the full
  // values and exports re-read them.
  const auto heap = HalMemory::getInternalHeap();
  if (heap.freeBytes < 128 * 1024 || heap.largestBlockBytes < 32 * 1024) {
    LOG_ERR("VOCAB", "Not enough memory to load vocabulary list");
    return false;
  }
  entries.reserve(kMaxEntries);  // no regrowth peak while loading
  std::string skippedDefinition;  // reused buffer, not one alloc per record
  const bool ok = streamVocabularyRecords([this, &skippedDefinition](const std::string& line,
                                                                     const uint32_t offset) {
    Entry entry;
    entry.fileOffset = offset;
    size_t pos = 0;
    if (!jsonStringField(line, "word", entry.word, 160, pos, &pos)) return true;  // not a vocabulary record
    jsonStringField(line, "headword", entry.headword, 160, pos, &pos);
    if (entry.headword.empty()) entry.headword = entry.word;
    // Skip the definition field before searching for the fields after it:
    // definition text may literally contain `"title":"` and friends.
    jsonStringField(line, "definition", skippedDefinition, 2048, pos, &pos);
    entry.snippet = definitionSnippet(skippedDefinition);
    jsonStringField(line, "title", entry.title, 160, pos, &pos);
    jsonStringField(line, "chapter", entry.chapter, 128, pos, &pos);
    uint32_t page = 0;
    if (jsonUintField(line, "page", page, pos)) entry.page = static_cast<uint16_t>(page);
    if (entries.size() >= kMaxEntries) entries.erase(entries.begin());  // keep the newest
    entries.push_back(std::move(entry));
    return true;
  });
  if (!ok) {
    // A partial list would hide the failure; show the failure state instead.
    entries.clear();
    LOG_ERR("VOCAB", "Failed to load vocabulary list");
    return false;
  }
  // Records append chronologically; the list shows newest first.
  std::reverse(entries.begin(), entries.end());
  LOG_DBG("VOCAB", "Loaded %d vocabulary entries", static_cast<int>(entries.size()));
  return ok;
}

bool VocabularyListActivity::readDefinitionAt(const uint32_t offset, std::string& out) const {
  out.clear();
  HalFile file = Storage.open(VocabularyStore::FILE_PATH, O_RDONLY);
  if (!file || !file.seek(offset)) return false;
  std::string line;
  line.reserve(1024);
  char chunk[256];
  while (line.size() < kMaxLineBytes) {
    const int read = file.read(chunk, sizeof(chunk));
    if (read <= 0) break;
    for (int i = 0; i < read; ++i) {
      if (chunk[i] == '\n') {
        std::string definition;
        if (!recordDefinition(line, definition)) return false;
        out = std::move(definition);
        return true;
      }
      line += chunk[i];
      if (line.size() >= kMaxLineBytes) return false;
    }
  }
  // A final record without a trailing newline is still a record (the
  // streamer lists it); end of file terminates the line here too.
  if (!line.empty()) {
    std::string definition;
    if (!recordDefinition(line, definition)) return false;
    out = std::move(definition);
    return true;
  }
  return false;
}

void VocabularyListActivity::showExportResult(const StrId message) {
  const char* options[] = {tr(STR_OK_BUTTON)};
  // tr() takes a literal key; a runtime StrId goes through I18N.get().
  confirmPopup.showMessage("", I18N.get(message), options, 1, 0, [this](int) { requestUpdate(); });
  requestUpdate();
}

// The history must be readable before a previous export is truncated:
// a missing or unreadable history must fail without destroying the last
// good export. Returns false when the input cannot be opened.
static bool vocabularyHistoryReadable() {
  HalFile in = Storage.open(VocabularyStore::FILE_PATH, O_RDONLY);
  if (!in) return false;
  return in.close();
}

void VocabularyListActivity::exportMarkdown() {
  if (!vocabularyHistoryReadable()) {
    LOG_ERR("VOCAB", "Cannot open %s for export", VocabularyStore::FILE_PATH);
    showExportResult(StrId::STR_VOCABULARY_EXPORT_FAILED);
    return;
  }
  // Write to a temp file and rename only on success, so a failed export
  // (mid-stream write error, empty history) never destroys the last good
  // export. Same pattern as ClippingStore's rewrite.
  const std::string tmpPath = std::string(kMarkdownPath) + ".tmp";
  if (Storage.exists(tmpPath.c_str())) Storage.remove(tmpPath.c_str());
  HalFile out = Storage.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!out) {
    LOG_ERR("VOCAB", "Cannot open %s for export", tmpPath.c_str());
    showExportResult(StrId::STR_VOCABULARY_EXPORT_FAILED);
    return;
  }
  size_t exported = 0;
  bool ok = streamVocabularyRecords([&out, &exported](const std::string& line, uint32_t) {
    std::string word, definition, title, author, chapter;
    size_t pos = 0;
    if (!jsonStringField(line, "word", word, 160, pos, &pos)) return true;
    if (!jsonStringField(line, "definition", definition, 2048, pos, &pos)) return true;
    sanitizeSingleLine(word);
    stripHeadwordMarkers(definition);
    jsonStringField(line, "title", title, 256, pos, &pos);
    jsonStringField(line, "author", author, 160, pos, &pos);
    jsonStringField(line, "chapter", chapter, 160, pos, &pos);
    uint32_t page = 0;
    jsonUintField(line, "page", page, pos);

    std::string record = "## " + word + "\n\n";
    if (!title.empty()) {
      record += "*" + title;
      if (!author.empty()) record += " (" + author + ")";
      if (!chapter.empty()) record += " — " + chapter;
      if (page > 0) record += ", " + std::string(tr(STR_PAGE_ABBR)) + " " + std::to_string(page);
      record += "*\n\n";
    }
    record += definition;
    record += "\n\n---\n\n";
    if (out.write(reinterpret_cast<const uint8_t*>(record.data()), record.size()) != record.size()) return false;
    ++exported;
    return true;
  });
  ok = ok && out.close();
  if (ok && exported > 0) {
    ok = Storage.rename(tmpPath.c_str(), kMarkdownPath);
    if (!ok) LOG_ERR("VOCAB", "Cannot rename %s to %s", tmpPath.c_str(), kMarkdownPath);
  } else {
    Storage.remove(tmpPath.c_str());
  }
  LOG_DBG("VOCAB", "Exported %d entries to %s", static_cast<int>(exported), kMarkdownPath);
  showExportResult(ok && exported > 0 ? StrId::STR_VOCABULARY_EXPORTED
                                  : StrId::STR_VOCABULARY_EXPORT_FAILED);
}

void VocabularyListActivity::exportAnki() {
  if (!vocabularyHistoryReadable()) {
    LOG_ERR("VOCAB", "Cannot open %s for export", VocabularyStore::FILE_PATH);
    showExportResult(StrId::STR_VOCABULARY_EXPORT_FAILED);
    return;
  }
  // Temp file + rename on success, like exportMarkdown above.
  const std::string tmpPath = std::string(kAnkiPath) + ".tmp";
  if (Storage.exists(tmpPath.c_str())) Storage.remove(tmpPath.c_str());
  HalFile out = Storage.open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
  if (!out) {
    LOG_ERR("VOCAB", "Cannot open %s for export", tmpPath.c_str());
    showExportResult(StrId::STR_VOCABULARY_EXPORT_FAILED);
    return;
  }
  size_t exported = 0;
  bool ok = streamVocabularyRecords([&out, &exported](const std::string& line, uint32_t) {
    std::string word, definition;
    size_t pos = 0;
    if (!jsonStringField(line, "word", word, 160, pos, &pos)) return true;
    if (!jsonStringField(line, "definition", definition, 2048, pos, &pos)) return true;
    stripHeadwordMarkers(definition);
    // One TSV row per card: front = word, back = definition. Newlines become
    // <br> and tabs become spaces so the row stays on one line. The word
    // gets the same treatment: a lookup spanning a line break would
    // otherwise split the row.
    sanitizeSingleLine(word);
    for (char& c : definition) {
      if (c == '\t' || c == '\r') c = ' ';
    }
    std::string back;
    back.reserve(definition.size());
    for (size_t i = 0; i < definition.size(); ++i) {
      if (definition[i] == '\n') {
        back += "<br>";
      } else {
        back += definition[i];
      }
    }
    const std::string row = word + "\t" + back + "\n";
    if (out.write(reinterpret_cast<const uint8_t*>(row.data()), row.size()) != row.size()) return false;
    ++exported;
    return true;
  });
  ok = ok && out.close();
  if (ok && exported > 0) {
    ok = Storage.rename(tmpPath.c_str(), kAnkiPath);
    if (!ok) LOG_ERR("VOCAB", "Cannot rename %s to %s", tmpPath.c_str(), kAnkiPath);
  } else {
    Storage.remove(tmpPath.c_str());
  }
  LOG_DBG("VOCAB", "Exported %d entries to %s", static_cast<int>(exported), kAnkiPath);
  showExportResult(ok && exported > 0 ? StrId::STR_VOCABULARY_EXPORTED
                                  : StrId::STR_VOCABULARY_EXPORT_FAILED);
}


VocabularyListActivity::VocabularyListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("VocabularyList", renderer, mappedInput) {}

void VocabularyListActivity::onEnter() {
  Activity::onEnter();
  loadFailed = !loadEntries();
  pg = 0;
  sel = 0;
  requestUpdate();
}

// --- actions -----------------------------------------------------------------------------------

void VocabularyListActivity::openDefinition(const int index) {
  if (index < 0 || index >= count()) return;
  std::string definition;
  if (!readDefinitionAt(entries[index].fileOffset, definition)) {
    LOG_ERR("VOCAB", "Cannot re-read definition for entry %d", index);
    showExportResult(StrId::STR_VOCABULARY_LOAD_FAILED);
    return;
  }
  auto activity = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, entries[index].headword,
                                                                  std::move(definition), /*htmlDefinition=*/false);
  if (!activity) {
    LOG_ERR("VOCAB", "OOM: definition activity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}

void VocabularyListActivity::showRowActions(const int index) {
  if (entries.empty() || confirmPopup.isActive()) return;
  if (index < 0 || index >= count()) return;
  select(index);
  const StrId options[] = {StrId::STR_OPEN, StrId::STR_DELETE, StrId::STR_EXPORT_MARKDOWN, StrId::STR_EXPORT_ANKI};
  confirmPopup.show(StrId::STR_VOCABULARY, options, 4, 0, [this](const int idx) {
    if (idx == 0) {
      openDefinition(sel);
    } else if (idx == 1) {
      deleteEntry(sel);
    } else if (idx == 2) {
      exportMarkdown();
    } else if (idx == 3) {
      exportAnki();
    }
    requestUpdate();
  });
  requestUpdate();
}

void VocabularyListActivity::deleteEntry(const int index) {
  if (index < 0 || index >= count()) return;
  if (!VocabularyStore::removeAt(entries[index].fileOffset)) {
    LOG_ERR("VOCAB", "Could not delete entry %d", index);
    showExportResult(StrId::STR_VOCABULARY_LOAD_FAILED);
    return;
  }
  // Offsets after the removed record shifted: reload the whole list and keep the position.
  const int keep = index;
  loadFailed = !loadEntries();
  sel = std::clamp(keep, 0, std::max(0, count() - 1));
  pg = sel / kRowsPerPage;
  requestUpdate();
}

// --- paging / selection --------------------------------------------------------------------------

void VocabularyListActivity::select(const int index) {
  sel = std::clamp(index, 0, std::max(0, count() - 1));
  pg = sel / kRowsPerPage;
}

void VocabularyListActivity::turnPage(const int dir) {
  const int target = std::clamp(pg + dir, 0, pageCount() - 1);
  if (target == pg) return;
  pg = target;
  sel = pg * kRowsPerPage;
  requestUpdate();
}

ex::Box VocabularyListActivity::rowBox(const int slot) const { return ex::Box{22, 118 + slot * 114, 436, 106}; }

void VocabularyListActivity::handleTap(const int x, const int y) {
  if (x < 84 && y < 112) {  // back circle
    finish();
    return;
  }
  if (prevBox.w > 0 && prevBox.contains(x, y)) return turnPage(-1);
  if (nextBox.w > 0 && nextBox.contains(x, y)) return turnPage(1);
  for (int slot = 0; slot < kRowsPerPage; ++slot) {
    const int index = pg * kRowsPerPage + slot;
    if (index < count() && rowBox(slot).contains(x, y)) {
      select(index);
      openDefinition(index);
      return;
    }
  }
}

void VocabularyListActivity::loop() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  using B = MappedInputManager::Button;
  if (mappedInput.wasLongPressed(B::Confirm, ENTER_ACTIONS_MODE_MS)) {
    lockConfirm = true;
    showRowActions(sel);
    return;
  }
  if (mappedInput.wasReleased(B::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    if (lockConfirm) {
      lockConfirm = false;
    } else if (!entries.empty()) {
      openDefinition(sel);
    }
    return;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    for (int slot = 0; slot < kRowsPerPage; ++slot) {
      const int index = pg * kRowsPerPage + slot;
      if (index < count() && rowBox(slot).contains(tx, ty)) {
        showRowActions(index);
        return;
      }
    }
    return;
  }
  if (mappedInput.wasScreenTapped(tx, ty)) {
    handleTap(tx, ty);
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) return turnPage(1);
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) return turnPage(-1);
  if (mappedInput.wasReleased(B::PageForward) || mappedInput.wasReleased(B::Right)) return turnPage(1);
  if (mappedInput.wasReleased(B::PageBack) || mappedInput.wasReleased(B::Left)) return turnPage(-1);
  const bool down = mappedInput.wasReleased(B::Down), up = mappedInput.wasReleased(B::Up);
  if ((down || up) && !entries.empty()) {
    focusShown = true;
    select(sel + (down ? 1 : -1));
    requestUpdate();
  }
}

// --- drawing -------------------------------------------------------------------------------------

// Two-line word wrap (second line ellipsised); returns the number of lines used.
static int wrapTwoLines(const GfxRenderer& r, const std::string& text, int width, std::string out[2]) {
  if (r.getTextWidth(ex::F_14_SB, text.c_str()) <= width) {
    out[0] = text;
    return 1;
  }
  size_t cut = 0, pos = 0;
  while ((pos = text.find(' ', pos)) != std::string::npos) {
    if (r.getTextWidth(ex::F_14_SB, text.substr(0, pos).c_str()) > width) break;
    cut = pos;
    ++pos;
  }
  if (cut == 0) {
    out[0] = ex::fit(r, ex::F_14_SB, text.c_str(), width);
    return 1;
  }
  out[0] = text.substr(0, cut);
  out[1] = ex::fit(r, ex::F_14_SB, text.substr(cut + 1).c_str(), width);
  return 2;
}

void VocabularyListActivity::drawRow(const Entry& entry, const ex::Box box, const bool focus) const {
  ex::card(renderer, box, 18, focus);
  const int x = box.x + 16, w = box.w - 32;
  // Word (headword when the looked-up form was a stem) with the page on the right.
  char pageText[16] = {};
  if (entry.page > 0) snprintf(pageText, sizeof(pageText), "p. %u", static_cast<unsigned>(entry.page));
  const int pageW = pageText[0] ? renderer.getTextWidth(ex::F_14_SB, pageText) : 0;
  const std::string word = ex::fit(renderer, ex::F_20_SB, entry.word.c_str(), w - pageW - (pageW ? 12 : 0));
  ex::textCY(renderer, ex::F_20_SB, x, box.y + 25, word.c_str());
  if (pageW) ex::textCY(renderer, ex::F_14_SB, box.x + box.w - 16, box.y + 25, pageText, ex::Align::Right);
  // Short definition: up to two lines.
  std::string lines[2];
  const int n = wrapTwoLines(renderer, entry.snippet.empty() ? std::string("\xE2\x80\x94") : entry.snippet, w, lines);
  ex::textCY(renderer, ex::F_14_SB, x, box.y + 53, lines[0].c_str());
  if (n > 1) ex::textCY(renderer, ex::F_14_SB, x, box.y + 71, lines[1].c_str());
  // Book (and chapter).
  std::string book = entry.title;
  if (!entry.chapter.empty()) book += book.empty() ? entry.chapter : " \xC2\xB7 " + entry.chapter;
  if (book.empty()) book = tr(STR_VOCABULARY);
  ex::textCY(renderer, ex::F_14_SB, x, box.y + 91, ex::fit(renderer, ex::F_14_SB, book.c_str(), w).c_str());
}

void VocabularyListActivity::drawPager() {
  prevBox = nextBox = ex::Box{0, 0, 0, 0};
  const int pages = pageCount();
  if (pages <= 1) return;
  const int cy = 712;
  char t[16];
  snprintf(t, sizeof(t), "%d/%d", pg + 1, pages);
  ex::textCY(renderer, ex::F_14_SB, 240, cy, t, ex::Align::Center);
  if (pg > 0) {
    ex::iconCenter(renderer, ex::Ic::ChevronLeft, 20, 240 - 56, cy);
    prevBox = ex::Box{240 - 100, cy - 24, 80, 48};
  }
  if (pg < pages - 1) {
    ex::iconCenter(renderer, ex::Ic::ChevronRight, 20, 240 + 56, cy);
    nextBox = ex::Box{240 + 20, cy - 24, 80, 48};
  }
}

void VocabularyListActivity::render(RenderLock&&) {
  renderer.clearScreen();
  ex::statusBar(renderer);
  // Header: back circle + title (same as every ElementX sub-page).
  ex::iconCircle(renderer, 41, 77, ex::S(40), ex::Ic::ChevronLeft, 20, false, false);
  ex::textCY(renderer, ex::F_28_SB, 72, 77, tr(STR_VOCABULARY));

  if (entries.empty()) {
    const ex::Box box{22, 140, 436, 150};
    ex::card(renderer, box, 22);
    ex::iconCircle(renderer, 240, 190, ex::S(52), ex::Ic::BookText, 24, false);
    ex::textCY(renderer, ex::F_14_SB, 240, 236, I18N.get(loadFailed ? StrId::STR_VOCABULARY_LOAD_FAILED : StrId::STR_NO_VOCABULARY),
               ex::Align::Center);
  } else {
    for (int slot = 0; slot < kRowsPerPage; ++slot) {
      const int index = pg * kRowsPerPage + slot;
      if (index >= count()) break;
      drawRow(entries[index], rowBox(slot), focusShown && index == sel);
    }
  }
  drawPager();
  if (confirmPopup.processRender(renderer, mappedInput)) return;
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
