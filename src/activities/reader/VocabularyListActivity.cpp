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
#include <functional>

#include "DictionaryDefinitionActivity.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/TaskWatchdog.h"
#include "vocabulary/VocabularyStore.h"

namespace fui = freeink::ui;

namespace {

constexpr int ENTER_ACTIONS_MODE_MS = 700;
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

}  // namespace

VocabularyListActivity::VocabularyListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("VocabularyList", renderer, mappedInput, /*wantsTouchLongPress=*/true) {}

void VocabularyListActivity::onEnter() {
  UiListActivity::onEnter();
  loadFailed = !loadEntries();
  rebuildRowItems();
}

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

void VocabularyListActivity::rebuildRowItems() {
  entrySubtitles.clear();
  rowItems.clear();
  entrySubtitles.reserve(entries.size());
  rowItems.reserve(entries.size());
  for (const auto& entry : entries) {
    std::string subtitle;
    if (entry.headword != entry.word) subtitle += entry.headword + " · ";
    if (!entry.title.empty()) {
      subtitle += entry.title;
      if (!entry.chapter.empty()) subtitle += " — " + entry.chapter;
      if (entry.page > 0) subtitle += " · " + std::string(tr(STR_PAGE_ABBR)) + " " + std::to_string(entry.page);
    } else if (!entry.chapter.empty()) {
      subtitle += entry.chapter;
    }
    // Cap the composed subtitle: it duplicates the stored fields, and the
    // cap keeps the list's worst-case heap bounded (see loadEntries).
    if (subtitle.size() > 192) {
      subtitle.assign(subtitle.data(), utf8SafeTruncateBuffer(subtitle.data(), 192));
    }
    entrySubtitles.push_back(std::move(subtitle));

    fui::ListItem item;
    item.label = entry.word.c_str();
    item.subtitle = entrySubtitles.back().c_str();
    item.icon = listIconFor(UIIcon::Book, 32);  // subtitle rows carry the larger icon
    item.actionValue = static_cast<int16_t>(rowItems.size());
    rowItems.push_back(item);
  }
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

void VocabularyListActivity::openDefinition(const int index) {
  if (index < 0 || index >= listCount()) return;
  std::string definition;
  if (!readDefinitionAt(entries[index].fileOffset, definition)) {
    LOG_ERR("VOCAB", "Cannot re-read definition for entry %d", index);
    const char* options[] = {tr(STR_OK_BUTTON)};
    confirmPopup.showMessage("", tr(STR_VOCABULARY_LOAD_FAILED), options, 1, 0, [this](int) { requestUpdate(); });
    requestUpdate();
    return;
  }
  app.clearTapFlash();
  auto activity = makeUniqueNoThrow<DictionaryDefinitionActivity>(renderer, mappedInput, entries[index].headword,
                                                                  std::move(definition), /*htmlDefinition=*/false);
  if (!activity) {
    LOG_ERR("VOCAB", "OOM: definition activity");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
}

void VocabularyListActivity::activateIndex(const int index) {
  if (confirmPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  openDefinition(index);
}

void VocabularyListActivity::onRowLongPress(const int index) {
  if (confirmPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  showRowActions(index);
}

bool VocabularyListActivity::handleCustomInput() {
  if (confirmPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  return false;
}

bool VocabularyListActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, ENTER_ACTIONS_MODE_MS)) {
    showRowActions(nav.selected);
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openDefinition(nav.selected);
    return true;
  }
  return false;
}

void VocabularyListActivity::showRowActions(const int index) {
  if (entries.empty() || confirmPopup.isActive()) return;
  if (index < 0 || index >= listCount()) return;
  const StrId options[] = {StrId::STR_OPEN, StrId::STR_EXPORT_MARKDOWN, StrId::STR_EXPORT_ANKI};
  confirmPopup.show(StrId::STR_VOCABULARY, options, 3, 0, [this](const int idx) {
    if (idx == 0) {
      openDefinition(nav.selected);
    } else if (idx == 1) {
      exportMarkdown();
    } else if (idx == 2) {
      exportAnki();
    }
    requestUpdate();
  });
  requestUpdate();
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

void VocabularyListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content: the safe area minus the title band render() paints.
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  if (entries.empty()) {
    // A failed load is not an empty history: say so instead of showing the
    // empty state. (tr() takes a literal key; a runtime StrId goes through
    // I18N.get().)
    screen.centeredText(I18N.get(loadFailed ? StrId::STR_VOCABULARY_LOAD_FAILED : StrId::STR_NO_VOCABULARY),
                        screen.theme().bodyText);
    return;
  }

  // This hint names a physical button, so omit it on touch boards.
  if (!mappedInput.hasTouch()) {
    const int helpLineHeight = renderer.getLineHeight(SMALL_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(helpLineHeight + metrics.verticalSpacing));
    GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, helpLineHeight},
                     tr(STR_HOLD_OPEN_FOR_ACTIONS));
  }

  fui::ListProps props;
  props.items = rowItems.data();
  props.count = static_cast<uint16_t>(rowItems.size());
  props.action = ACTION_ROW;
  // Tap opens; long-press shows word actions (physical buttons stay in loop()).
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  screen.list(props);
}

void VocabularyListActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto pageWidth = renderer.getScreenWidth();
  const auto orientation = renderer.getOrientation();
  // Landscape orientation: reserve a horizontal gutter for button hints.
  const bool isLandscapeCw = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool isLandscapeCcw = orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  // Inverted portrait: reserve vertical space for hints at the top.
  const bool isPortraitInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = (isLandscapeCw || isLandscapeCcw) ? 40 : 0;
  // Landscape CW places hints on the left edge; CCW keeps them on the right.
  const int contentX = isLandscapeCw ? hintGutterWidth : 0;
  const int contentWidth = pageWidth - hintGutterWidth;
  const int contentY = isPortraitInverted ? 50 : 0;

  // Manual centering to honor content gutters.
  const int titleX =
      contentX + (contentWidth - renderer.getTextWidth(UI_12_FONT_ID, tr(STR_VOCABULARY), EpdFontFamily::BOLD)) / 2;
  renderer.drawText(UI_12_FONT_ID, titleX, 15 + contentY, tr(STR_VOCABULARY), true, EpdFontFamily::BOLD);

  renderUi();

  if (confirmPopup.processRender(renderer, mappedInput)) return;

  const auto confirmLabel = entries.size() > 0 ? tr(STR_SELECT) : "";
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabel, tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
