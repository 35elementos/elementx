#include "DictionaryDefinitionActivity.h"

#include <BidiUtils.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalMemory.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "ReaderUtils.h"
#include "components/HeaderBackTapTarget.h"
#include "components/UITheme.h"
#include "components/elementx/ExUi.h"
#include "util/DictHtmlPages.h"
#include "util/HtmlToPlainText.h"

namespace {

// Longest measurable/drawable span. Wrapped lines stay under the screen width
// (far below this); only pathological unbreakable tokens are split at this cap.
constexpr size_t MAX_LINE_BYTES = 191;
constexpr float PLAIN_TEXT_LINE_SPACING = 2.0f;
constexpr size_t HEAP_HEADROOM = 8 * 1024;
constexpr unsigned long MESSAGE_DURATION_MS = 1500;
constexpr size_t SELECTION_PAGE_WINDOW = 3;
// ASCII tokens need separators; Han/Kana tokens take at least three bytes.
constexpr size_t MAX_PLAIN_WORDS = (MAX_LINE_BYTES + 1) / 2;

// ElementX popup card geometry. The card is centered in the oriented
// viewable area and leaves the reader page visible around it; its body is
// the definition viewport, so long definitions paginate inside the card.
constexpr int POPUP_CARD_SIDE_MARGIN = 18;
constexpr int POPUP_CARD_MAX_WIDTH = 560;
constexpr int POPUP_CARD_HEIGHT_PERCENT = 54;  // of the viewable height: compact floating card
constexpr int POPUP_CARD_CORNER_RADIUS = 22;
constexpr int POPUP_CARD_BORDER_WIDTH = 1;  // ElementX hairline
constexpr int POPUP_CARD_HEADER_HEIGHT = 54;
constexpr int POPUP_CARD_FOOTER_HEIGHT = 74;
constexpr int POPUP_CARD_PADDING = 18;
constexpr int POPUP_CARD_BODY_TOP_GAP = 8;
constexpr int POPUP_CARD_FOOTER_GAP = 8;
constexpr int POPUP_CARD_FOOTER_BUTTONS = 3;

// Styled-path ceiling: the laid-out Pages keep the whole definition resident
// (TextBlock arenas ≈ text + ~7 bytes/word plus per-line objects), roughly
// doubling the string's footprint while this activity is stacked over the
// reader and word-select. Bigger definitions take the span-based plain-text
// path, which holds no per-page copies.
constexpr size_t MAX_STYLED_HTML_BYTES = 16 * 1024;

}  // namespace

// Heap-owned only while preparing plain selection pages; keep the loop task's stack small.
struct DictionaryDefinitionActivity::PlainSelectionLine {
  std::string text;
  std::vector<std::string> words;
  std::vector<int16_t> positions;
  std::vector<EpdFontFamily::Style> styles;
  std::vector<TextBlock::SourceRange> ranges;
  std::vector<uint16_t> visualOrder;
  std::vector<std::string> visualWords;
  std::vector<TextBlock::SourceRange> visualRanges;
  BlockStyle style;

  void layout(const DictionaryDefinitionActivity& owner, const int fontId, const uint32_t offset) {
    const char* bytes = text.c_str();
    const size_t length = text.size();
    words.clear();
    positions.clear();
    styles.clear();
    ranges.clear();
    size_t i = 0;
    while (i < length) {
      // The headword label marker is a control byte, not text: it must not
      // end up inside a selected word.
      if (bytes[i] == ' ' || bytes[i] == '\t' || bytes[i] == '\r' || bytes[i] == DICTIONARY_PLAIN_HEADWORD_MARKER) {
        ++i;
        continue;
      }
      const size_t start = i;
      auto* ptr = reinterpret_cast<const unsigned char*>(bytes + i);
      uint32_t previous = utf8NextCodepoint(&ptr);
      i = ptr - reinterpret_cast<const unsigned char*>(bytes);
      while (i < length && bytes[i] != ' ' && bytes[i] != '\t' && bytes[i] != '\r' &&
             bytes[i] != DICTIONARY_PLAIN_HEADWORD_MARKER) {
        ptr = reinterpret_cast<const unsigned char*>(bytes + i);
        const uint32_t cp = utf8NextCodepoint(&ptr);
        if (!utf8IsHangul(previous) && !utf8IsHangul(cp) && (utf8IsCjkBreakable(previous) || utf8IsCjkBreakable(cp)) &&
            !utf8IsCombiningMark(cp))
          break;
        previous = cp;
        i = ptr - reinterpret_cast<const unsigned char*>(bytes);
      }
      words.emplace_back(bytes + start, i - start);
      styles.push_back(EpdFontFamily::REGULAR);
      ranges.push_back({static_cast<uint32_t>(offset + start), static_cast<uint32_t>(offset + i)});
    }
    style.isRtl = BidiUtils::detectParagraphLevel(bytes) == 1;
    const bool reordered = BidiUtils::computeVisualWordOrder(words, style.isRtl, visualOrder);
    int x = 0;
    for (size_t n = 0; n < words.size(); ++n) {
      const size_t index = reordered ? visualOrder[n] : n;
      if (n > 0) {
        const size_t previous = reordered ? visualOrder[n - 1] : n - 1;
        const size_t left = std::min(previous, index);
        const size_t right = std::max(previous, index);
        x += right == left + 1 ? owner.measureSpan(fontId, text.c_str() + ranges[left].end - offset,
                                                   ranges[right].start - ranges[left].end)
                               : owner.renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR);
      }
      positions.push_back(x);
      x += owner.renderer.getTextAdvanceX(fontId, words[index].c_str(), EpdFontFamily::REGULAR);
    }
    if (reordered) {
      visualWords.clear();
      visualRanges.clear();
      for (const auto index : visualOrder) {
        visualWords.push_back(std::move(words[index]));
        visualRanges.push_back(ranges[index]);
      }
      words.swap(visualWords);
      ranges.swap(visualRanges);
    }
  }

  std::unique_ptr<TextBlock> pack() const {
    return makeUniqueNoThrow<TextBlock>(words, positions, styles, std::vector<uint8_t>{}, std::vector<uint16_t>{},
                                        style, std::vector<std::string>{}, std::vector<TextBlock::LinkSpan>{}, ranges);
  }
};

// cppcheck-suppress constParameterReference // the lookup state holds the dictionary by non-const reference
bool DictionaryDefinitionActivity::enableLookup(Dictionary& dictionary, std::string&& query) {
  lookup = makeUniqueNoThrow<LookupState>(dictionary);
  if (!lookup) LOG_ERR("DICT", "OOM: lookup history (%u bytes)", static_cast<unsigned>(sizeof(LookupState)));
  if (lookup) lookup->query = std::move(query);
  return lookup != nullptr;
}

void DictionaryDefinitionActivity::setVocabularyContext(VocabularyContext context) {
  vocabularyContext = std::move(context);
  recordVocabulary = true;
}

void DictionaryDefinitionActivity::enablePopup(std::unique_ptr<Page> backgroundPage, int marginLeft, int marginTop,
                                               int fontId) {
  this->backgroundPage = std::move(backgroundPage);
  backgroundMarginLeft = marginLeft;
  backgroundMarginTop = marginTop;
  backgroundFontId = fontId;
  popupMode = true;
}

Rect DictionaryDefinitionActivity::cardRect() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool isLandscape = orientation == GfxRenderer::Orientation::LandscapeClockwise ||
                           orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = isLandscape ? metrics.sideButtonHintsWidth : 0;
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int contentLeft =
      std::max(left, orientation == GfxRenderer::Orientation::LandscapeClockwise ? hintGutterWidth : 0);
  const int contentRight =
      std::max(right, orientation == GfxRenderer::Orientation::LandscapeCounterClockwise ? hintGutterWidth : 0);
  const int viewX = contentLeft;
  const int viewWidth = renderer.getScreenWidth() - contentLeft - contentRight;
  const int viewY = std::max(top, isInverted ? metrics.buttonHintsHeight : 0);
  const int viewHeight = renderer.getScreenHeight() - viewY - std::max(bottom, metrics.buttonHintsHeight);
  const int width = std::min(viewWidth - 2 * POPUP_CARD_SIDE_MARGIN, POPUP_CARD_MAX_WIDTH);
  constexpr int kGap = 14;  // between the word and the card
  const int cardX = viewX + (viewWidth - width) / 2;
  const int below = viewY + viewHeight - (anchorBottom + kGap);
  const int above = anchorTop - kGap - viewY;
  if (anchorTop < 0) {
    const int h = popupH > 0 ? popupH : viewHeight * POPUP_CARD_HEIGHT_PERCENT / 100;
    return Rect(cardX, viewY + (viewHeight - h) / 2, width, h);
  }
  const int h = popupH > 0 ? popupH : std::max(below, above);
  // Below the word when it fits there, above otherwise.
  if (below >= h) return Rect(cardX, anchorBottom + kGap, width, h);
  return Rect(cardX, std::max(viewY, anchorTop - kGap - h), width, h);
}

// Tallest card the screen allows around the word (the larger of the room above and below it).
static int popupMaxHeight(const GfxRenderer& renderer, int viewY, int viewHeight, int anchorTop, int anchorBottom) {
  (void)renderer;
  if (anchorTop < 0) return viewHeight * POPUP_CARD_HEIGHT_PERCENT / 100;
  constexpr int kGap = 14;
  return std::max(viewY + viewHeight - (anchorBottom + kGap), anchorTop - kGap - viewY);
}

bool DictionaryDefinitionActivity::pointInCard(const int x, const int y) const {
  const Rect card = cardRect();
  return x >= card.x && x < card.x + card.width && y >= card.y && y < card.y + card.height;
}

bool DictionaryDefinitionActivity::pointInCardBody(const int x, const int y) const {
  const BodyArea body = bodyArea();
  return x >= body.x && x < body.x + body.width && y >= body.y && y < body.y + body.height;
}

Rect DictionaryDefinitionActivity::cardFooterButtonRect(const int index) const {
  const Rect card = cardRect();
  const int footerY = card.y + card.height - POPUP_CARD_FOOTER_HEIGHT;
  const int innerWidth = card.width - 2 * POPUP_CARD_PADDING;
  const int buttonWidth =
      (innerWidth - (POPUP_CARD_FOOTER_BUTTONS - 1) * POPUP_CARD_FOOTER_GAP) / POPUP_CARD_FOOTER_BUTTONS;
  const int buttonHeight = POPUP_CARD_FOOTER_HEIGHT - POPUP_CARD_BODY_TOP_GAP - POPUP_CARD_PADDING + 10;
  return Rect(card.x + POPUP_CARD_PADDING + index * (buttonWidth + POPUP_CARD_FOOTER_GAP),
              footerY + POPUP_CARD_BODY_TOP_GAP, buttonWidth, buttonHeight);
}

DictionaryDefinitionActivity::CardAction DictionaryDefinitionActivity::cardActionAt(const int x, const int y) const {
  // Icon row, left to right: highlight (Destacar), copy (Copiar), extend the selection (Estender).
  static constexpr CardAction kFooterActions[POPUP_CARD_FOOTER_BUTTONS] = {CardAction::Highlight, CardAction::Copy,
                                                                           CardAction::Extend};
  for (int i = 0; i < POPUP_CARD_FOOTER_BUTTONS; i++) {
    const Rect button = cardFooterButtonRect(i);
    if (x >= button.x && x < button.x + button.width && y >= button.y && y < button.y + button.height) {
      return kFooterActions[i];
    }
  }
  return CardAction::None;
}

// Hide pronunciation lines the definition font cannot render. A lookup can
// hold several entries (Dictionary::lookup combines them): each entry starts
// at the beginning of the text, after a "\x01headword\n" marker line (plain
// text) or after an "<h2>headword</h2>" label (HTML). At each entry start a
// line of the form "PT: /.../ ..." is the pronunciation line — often with a
// second regional variant after the first closing slash ("PT: /.../ · BR:
// /.../"). The whole line is removed, and only when the definition font
// lacks at least one of its non-ASCII codepoints; when the font covers them
// the line stays. A line that cannot be verified (no font, a NUL byte) is
// kept: a missing line is safer than a hang or a wrong cut.
void DictionaryDefinitionActivity::stripUnrenderablePronunciation(std::string& text) const {
  const auto fontIt = renderer.getFontMap().find(SETTINGS.getReaderFontId());
  if (fontIt == renderer.getFontMap().end()) return;  // cannot verify: keep the lines
  // Collect the lines to erase first, then erase back to front so earlier
  // positions stay valid. Raw entries never contain the marker byte or an
  // <h2> tag (verified against the user's dictionary data), so the scan only
  // ever finds labels added by Dictionary::lookup.
  std::vector<std::pair<size_t, size_t>> erase;
  size_t entryStart = 0;
  while (entryStart < text.size()) {
    // Match "XX: /.../" at the entry start.
    size_t i = entryStart;
    while (i < text.size() && ((text[i] >= 'A' && text[i] <= 'Z') || (text[i] >= 'a' && text[i] <= 'z'))) i++;
    const size_t tagLen = i - entryStart;
    const size_t lineEnd = text.find('\n', entryStart);
    const size_t lineLen = lineEnd == std::string::npos ? text.size() - entryStart : lineEnd - entryStart;
    if (tagLen >= 2 && tagLen <= 3 && i + 2 < text.size() && text[i] == ':' && text[i + 1] == ' ' &&
        text[i + 2] == '/') {
      const size_t closeSlash = text.find('/', i + 3);
      if (closeSlash != std::string::npos && closeSlash < entryStart + lineLen) {
        // Check every non-ASCII codepoint on the whole line (all variants).
        const char* cursor = text.data() + entryStart;
        const char* end = text.data() + entryStart + lineLen;
        bool unrenderable = false;
        while (cursor < end) {
          const uint8_t* ptr = reinterpret_cast<const uint8_t*>(cursor);
          const uint32_t cp = utf8NextCodepoint(&ptr);
          if (cp == 0) break;  // NUL byte: utf8NextCodepoint does not advance; keep the line
          cursor = reinterpret_cast<const char*>(ptr);
          if (cp >= 0x80 && !fontIt->second.hasCodepoint(cp, EpdFontFamily::REGULAR)) {
            unrenderable = true;
            break;
          }
        }
        if (unrenderable) erase.emplace_back(entryStart, lineLen + (lineEnd == std::string::npos ? 0 : 1));
      }
    }
    // Advance to the next entry start: after a "\x01headword\n" marker line
    // or after an "</h2>" label, whichever comes first.
    size_t next = std::string::npos;
    const size_t marker = text.find(DICTIONARY_PLAIN_HEADWORD_MARKER, entryStart);
    if (marker != std::string::npos) {
      const size_t markerEnd = text.find('\n', marker);
      if (markerEnd != std::string::npos) next = markerEnd + 1;
    }
    const size_t label = text.find("</h2>", entryStart);
    if (label != std::string::npos) next = std::min(next, label + 5);
    if (next == std::string::npos || next <= entryStart) break;
    entryStart = next;
  }
  for (auto it = erase.rbegin(); it != erase.rend(); ++it) text.erase(it->first, it->second);
}

void DictionaryDefinitionActivity::onEnter() {
  Activity::onEnter();
  if (popupMode) {
    // Lay the definition out for the tallest card the screen allows, then shrink the card to fit (fitPopupHeight).
    const auto& metrics = UITheme::getInstance().getMetrics();
    int top, right, bottom, left;
    renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
    const int viewY = std::max(top, 0);
    const int viewHeight = renderer.getScreenHeight() - viewY - std::max(bottom, metrics.buttonHintsHeight);
    popupMaxH = popupMaxHeight(renderer, viewY, viewHeight, anchorTop, anchorBottom);
    popupH = popupMaxH;
  }
  initialLayoutFailed = !prepareDefinition(content);
  if (popupMode && !initialLayoutFailed) fitPopupHeight();
  if (initialLayoutFailed) {
    content.lines.clear();
    showMessage(StrId::STR_DICT_LOW_MEMORY);
  }
  requestUpdate();
}

// Shrinks the card to the definition when it fits one page; a longer entry keeps the tallest card and its x/y pages.
void DictionaryDefinitionActivity::fitPopupHeight() {
  if (content.totalPages > 1) return;
  const int fontId = SETTINGS.getReaderFontId();
  int natural = 0;
  if (!content.pages.empty()) {
    int maxY = 0;
    for (const auto& el : content.pages[0]->elements) maxY = std::max<int>(maxY, el->yPos);
    natural = maxY + renderer.getLineHeight(fontId) + 4;
  } else {
    natural = static_cast<int>(content.lines.size()) * renderer.getLineHeight(fontId, PLAIN_TEXT_LINE_SPACING);
  }
  const int chrome = POPUP_CARD_HEADER_HEIGHT + POPUP_CARD_BODY_TOP_GAP + POPUP_CARD_FOOTER_HEIGHT + 6;
  popupH = std::clamp(natural + chrome, chrome + 40, popupMaxH);
}

void DictionaryDefinitionActivity::finishWith(const bool highlight, const bool copy, const bool extend) {
  ActivityResult result{DictionaryResult{highlight, copy, extend}};
  setResult(std::move(result));
  finish();
}

bool DictionaryDefinitionActivity::prepareDefinition(Definition& next, const bool forcePlain) {
  stripUnrenderablePronunciation(next.text);
  std::replace(next.text.begin(), next.text.end(), '\0', '\n');
  if (htmlDefinition && !forcePlain && next.text.size() <= MAX_STYLED_HTML_BYTES && layoutHtmlPages(next)) return true;
  if (htmlDefinition) {
    if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
    const auto heap = HalMemory::getDefaultHeap();
    if (heap.largestBlockBytes < next.text.size() + 1 || heap.freeBytes < next.text.size() + HEAP_HEADROOM) {
      LOG_ERR("DICT", "Low heap for plain definition (%u bytes)", static_cast<unsigned>(next.text.size() + 1));
      return false;
    }
    next.text = htmlToPlainText(next.text, DICTIONARY_PLAIN_HEADWORD_MARKER);
  }
  return wrapText(next);
}

void DictionaryDefinitionActivity::onExit() {
  Activity::onExit();
  if (auto* fcm = renderer.getFontCacheManager()) {
    fcm->releaseSdFontCaches();
  }
}

DictionaryDefinitionActivity::BodyArea DictionaryDefinitionActivity::bodyArea() const {
  if (popupMode) {
    // The definition viewport is the card interior, between its header and
    // its action row, so layout and pagination adapt to the card.
    const Rect card = cardRect();
    return {card.x + POPUP_CARD_PADDING, card.y + POPUP_CARD_HEADER_HEIGHT + POPUP_CARD_BODY_TOP_GAP,
            card.width - 2 * POPUP_CARD_PADDING,
            card.height - POPUP_CARD_HEADER_HEIGHT - POPUP_CARD_FOOTER_HEIGHT - POPUP_CARD_BODY_TOP_GAP};
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool isLandscape = orientation == GfxRenderer::Orientation::LandscapeClockwise ||
                           orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = isLandscape ? metrics.sideButtonHintsWidth : 0;
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int contentLeft =
      std::max(left, orientation == GfxRenderer::Orientation::LandscapeClockwise ? hintGutterWidth : 0);
  const int contentRight =
      std::max(right, orientation == GfxRenderer::Orientation::LandscapeCounterClockwise ? hintGutterWidth : 0);
  const int x = contentLeft + metrics.contentSidePadding;
  const int y = std::max(top, isInverted ? metrics.buttonHintsHeight : 0) + metrics.topPadding + metrics.headerHeight +
                metrics.verticalSpacing;
  const int bottomArea = std::max(bottom, metrics.buttonHintsHeight) + metrics.verticalSpacing;
  return {x, y, renderer.getScreenWidth() - contentLeft - contentRight - 2 * metrics.contentSidePadding,
          renderer.getScreenHeight() - y - bottomArea};
}

// Styled path: lay the HTML definition out through the EPUB chapter parser
// into reader-identical Pages. Frees `definition` on success (the page arenas
// own the text); any failure leaves state untouched for the plain-text path.
bool DictionaryDefinitionActivity::layoutHtmlPages(Definition& next) {
  auto& definition = next.text;
  auto& pages = next.pages;
  const BodyArea body = bodyArea();
  if (body.width <= 0 || body.height <= 0) {
    LOG_ERR("DHTML", "Invalid definition viewport: %dx%d", body.width, body.height);
    return false;
  }
  if (!buildDictionaryHtmlPages(renderer, definition, static_cast<uint16_t>(body.width),
                                static_cast<uint16_t>(body.height), pages)) {
    return false;
  }
  definition.clear();
  definition.shrink_to_fit();
  next.totalPages = static_cast<int>(pages.size());
  next.currentPage = 0;
  return true;
}

int DictionaryDefinitionActivity::measureSpan(const int fontId, const char* text, size_t len,
                                              const EpdFontFamily::Style family) const {
  char buf[MAX_LINE_BYTES + 1];
  len = std::min(len, MAX_LINE_BYTES);
  memcpy(buf, text, len);
  buf[len] = '\0';
  return renderer.getTextAdvanceX(fontId, buf, family);
}

bool DictionaryDefinitionActivity::reserveLines(Definition& next, const size_t count) {
  if (next.lines.capacity() >= count) return true;
  const size_t bytes = count * sizeof(Line);
  const auto heap = HalMemory::getDefaultHeap();
  if (heap.largestBlockBytes < bytes || heap.freeBytes < bytes + HEAP_HEADROOM) {
    LOG_ERR("DICT", "Low heap for wrapped lines (%u bytes)", static_cast<unsigned>(bytes));
    return false;
  }
  next.lines.reserve(count);
  return true;
}

bool DictionaryDefinitionActivity::wrapText(Definition& next) {
  auto& definition = next.text;
  auto& lines = next.lines;
  lines.clear();
  if (!reserveLines(next, definition.size() / 32 + 8)) return false;

  const int fontId = SETTINGS.getReaderFontId();
  // SD-card fonts: merge every definition codepoint into the persistent
  // advance table up front. Otherwise each unseen codepoint measured below
  // falls back to an on-demand glyph load from SD (8-slot overflow ring).
  renderer.ensureSdCardFontReady(fontId, definition.c_str(), 0x03 /* REGULAR + BOLD */);

  const BodyArea body = bodyArea();
  const int maxWidth = body.width;
  const int spaceWidth = renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR);
  const int lineHeight = renderer.getLineHeight(fontId, PLAIN_TEXT_LINE_SPACING);
  next.linesPerPage = std::max(1, body.height / lineHeight);

  const char* text = definition.c_str();
  const uint32_t n = static_cast<uint32_t>(definition.size());
  uint32_t lineStart = 0;
  uint32_t lineEnd = 0;  // one past the last token byte on the current line
  int lineWidth = 0;
  bool lineBold = false;

  const auto flushLine = [&](uint32_t nextStart) {
    if (lines.size() == lines.capacity() && !reserveLines(next, lines.capacity() * 2)) return false;
    lines.push_back({lineStart, static_cast<uint16_t>(lineEnd - lineStart), lineBold});
    lineStart = nextStart;
    lineEnd = nextStart;
    lineWidth = 0;
    lineBold = false;
    return true;
  };

  uint32_t i = 0;
  while (i < n) {
    // A marker at the start of a line makes that whole line bold. It stands
    // for a <h2> in the HTML path, and for a synonym's headword label in the
    // plain-text path.
    if (lineEnd == lineStart && i == lineStart && text[i] == DICTIONARY_PLAIN_HEADWORD_MARKER) {
      lineStart = ++i;
      lineEnd = lineStart;
      lineBold = true;
      continue;
    }
    const char c = text[i];
    if (c == '\n' || c == '\0') {
      if (!flushLine(i + 1)) return false;
      i++;
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\r') {
      i++;
      continue;
    }

    // Token: run of non-whitespace bytes, capped at the measure buffer.
    const uint32_t tokenStart = i;
    while (i < n && text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n' && text[i] != '\0' &&
           i - tokenStart < MAX_LINE_BYTES) {
      i++;
    }
    // If the byte cap cut the token mid-UTF-8-sequence, back off to the last
    // complete codepoint so measure/draw never see a partial sequence. A
    // natural stop lands on whitespace or the terminating NUL, never on a
    // continuation byte, so this is a no-op there.
    while (i - tokenStart > 1 && (text[i] & 0xC0) == 0x80) i--;
    const uint32_t tokenLen = i - tokenStart;
    const int tokenWidth =
        measureSpan(fontId, text + tokenStart, tokenLen, lineBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);

    if (lineEnd == lineStart) {
      lineStart = tokenStart;
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    } else if (lineWidth + spaceWidth + tokenWidth <= maxWidth &&
               tokenStart + tokenLen - lineStart <= UINT16_MAX) {  // span len must fit Line::len
      lineEnd = tokenStart + tokenLen;
      lineWidth += spaceWidth + tokenWidth;
    } else {
      if (!flushLine(tokenStart)) return false;
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    }

    // An unbreakable token wider than the screen is now alone on the line
    // (any previous content was flushed above): split it at the widest
    // fitting UTF-8 boundary and carry the remainder forward.
    while (lineWidth > maxWidth && lineEnd - lineStart > 1) {
      const uint32_t len = lineEnd - lineStart;
      uint32_t lastFit = 0;
      for (uint32_t f = 1; f <= len; f++) {
        if (f == len || (text[lineStart + f] & 0xC0) != 0x80) {  // codepoint boundary
          if (measureSpan(fontId, text + lineStart, f, lineBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR) >
              maxWidth)
            break;
          lastFit = f;
        }
      }
      if (lastFit == 0) {
        // Even a single over-wide glyph must make progress; consume its whole
        // UTF-8 sequence rather than splitting it into invalid fragments.
        lastFit = 1;
        while (lastFit < len && (text[lineStart + lastFit] & 0xC0) == 0x80) lastFit++;
      }
      const uint32_t rest = lineStart + lastFit;
      lineEnd = rest;
      if (!flushLine(rest)) return false;
      lineEnd = rest + (len - lastFit);
      lineWidth = measureSpan(fontId, text + lineStart, lineEnd - lineStart,
                              lineBold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    }
  }
  if (lineEnd > lineStart && !flushLine(n)) return false;

  // Trim trailing blank lines so the last page is not empty padding.
  while (!lines.empty() && lines.back().len == 0) lines.pop_back();

  next.totalPages = std::max(1, (static_cast<int>(lines.size()) + next.linesPerPage - 1) / next.linesPerPage);
  next.currentPage = 0;
  return true;
}

void DictionaryDefinitionActivity::showMessage(const StrId nextMessage) {
  message = nextMessage;
  messageTime = millis();
  messageVisible = true;
  requestUpdate();
}

bool DictionaryDefinitionActivity::restoreCurrentDefinition(const bool styled) {
  const int page = content.currentPage;
  auto result = Dictionary::LookupResult::Found;
  if (!lookup->dictionary.lookup(lookup->query.c_str(), content.text, content.headword, &result) ||
      !prepareDefinition(content, !styled) || styled != !content.pages.empty() || page >= content.totalPages) {
    LOG_ERR("DICT", "Cannot recover current definition after failed lookup");
    finish();
    return false;
  }
  content.currentPage = page;
  return true;
}

void DictionaryDefinitionActivity::navigateDefinition(const bool back) {
  {
    RenderLock lock;
    showMessage(StrId::STR_DICT_LOOKING_UP);
  }
  requestUpdateAndWait();

  RenderLock lock;
  messageVisible = false;
  const bool styled = !content.pages.empty();
  // Keep only navigation metadata while inflating and laying out another entry.
  content.releasePayload();
  if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  const auto heap = HalMemory::getInternalHeap();
  LOG_DBG("DICT", "Navigation after release: free=%u largest=%u", static_cast<unsigned>(heap.freeBytes),
          static_cast<unsigned>(heap.largestBlockBytes));
#endif
  Definition next;
  auto result = Dictionary::LookupResult::Found;
  const char* word = back ? lookup->history[lookup->depth - 1].query.c_str() : lookup->pendingWord.c_str();
  const bool found = lookup->dictionary.lookup(word, next.text, next.headword, &result);
  const auto recover = [this, back, styled, &next](const StrId error) {
    lookup->pendingWord.clear();
    next.releasePayload();
    std::string{}.swap(next.headword);
    if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
    if (back) {
      LOG_ERR("DICT", "Cannot restore previous definition; leaving lookup");
      finish();
    } else if (restoreCurrentDefinition(styled)) {
      showMessage(error);
    }
  };
  if (!found) {
    switch (result) {
      case Dictionary::LookupResult::Found:
      case Dictionary::LookupResult::ReadError:
        recover(StrId::STR_DICT_READ_FAILED);
        break;
      case Dictionary::LookupResult::NotFound:
        recover(StrId::STR_DICT_NOT_FOUND);
        break;
      case Dictionary::LookupResult::LowMemory:
        recover(StrId::STR_DICT_LOW_MEMORY);
        break;
      case Dictionary::LookupResult::Decompress:
        recover(StrId::STR_DICT_DECOMPRESS_ERROR);
        break;
    }
    return;
  }
  // Record a chained lookup here, before prepareDefinition: the styled
  // layout takes ownership of the definition text (layoutHtmlPages clears
  // it), so recording after layout would see an empty definition. The
  // trade-off matches the first lookup: a lookup whose layout then fails
  // is still recorded. `word` is the pending word on the forward path;
  // going back only re-views a word already recorded.
  if (!back && recordVocabulary && SETTINGS.vocabularyHistoryEnabled) {
    if (!VocabularyStore::append(vocabularyContext, word, next.headword, next.text,
                                 lookup->dictionary.definitionsAreHtml())) {
      LOG_ERR("VOCAB", "Could not save chained dictionary lookup");
    }
  }
  const bool forcePlain = back && !lookup->history[lookup->depth - 1].styled;
  if (!prepareDefinition(next, forcePlain)) {
    recover(StrId::STR_DICT_LOW_MEMORY);
    return;
  }
  if (back) {
    auto& previous = lookup->history[lookup->depth - 1];
    if (previous.styled != !next.pages.empty()) {
      LOG_ERR("DICT", "Cannot restore definition layout");
      recover(StrId::STR_DICT_RESTORE_FAILED);
      return;
    }
    lookup->query = std::move(previous.query);
    // The stored page was laid out for the card (or for a different font
    // size); the restored definition may have fewer pages — clamp to the
    // last page instead of closing the whole lookup. The stored selection
    // belongs to the old layout, so it is dropped when its page no longer
    // exists: keeping it would re-select words from the wrong page, and the
    // styled path would read past the page list.
    const bool pageClamped = previous.page >= next.totalPages;
    const bool selectionPageClamped = previous.selectionPage >= next.totalPages;
    next.currentPage = std::min(previous.page, next.totalPages - 1);
    next.selectionPage = std::min(previous.selectionPage, next.totalPages - 1);
    next.selection = previous.selection;
    if (pageClamped || selectionPageClamped) next.selection.valid = false;
    --lookup->depth;
  } else {
    auto& previous = lookup->history[lookup->depth++];
    previous.query = std::move(lookup->query);
    lookup->query = std::move(lookup->pendingWord);
    previous.page = content.currentPage;
    previous.selectionPage = content.selectionPage;
    previous.selection = content.selection;
    previous.styled = styled;
  }
  lookup->pendingWord.clear();
  content = std::move(next);
  requestUpdate();
}

bool DictionaryDefinitionActivity::buildPlainSelectionPages() {
  // Only the selection window gets packed word arenas; the definition keeps its cheap line spans.
  const int fontId = SETTINGS.getReaderFontId();
  const int lineHeight = renderer.getLineHeight(fontId, PLAIN_TEXT_LINE_SPACING);
  const int pageCount = std::min<int>(SELECTION_PAGE_WINDOW, content.totalPages - content.selectionPage);
  const size_t scratchBytes =
      sizeof(PlainSelectionLine) + MAX_LINE_BYTES + 1 +
      MAX_PLAIN_WORDS * (2 * sizeof(std::string) + sizeof(int16_t) + sizeof(EpdFontFamily::Style) +
                         2 * sizeof(TextBlock::SourceRange) + sizeof(uint16_t) + 4);
  auto heap = HalMemory::getDefaultHeap();
  if (heap.freeBytes < scratchBytes + HEAP_HEADROOM || heap.largestBlockBytes < scratchBytes) return false;
  auto scratch = makeUniqueNoThrow<PlainSelectionLine>();
  if (!scratch) {
    LOG_ERR("DICT", "OOM: selection scratch (%u bytes)", static_cast<unsigned>(sizeof(PlainSelectionLine)));
    return false;
  }
  scratch->text.reserve(MAX_LINE_BYTES);
  scratch->words.reserve(MAX_PLAIN_WORDS);
  scratch->positions.reserve(MAX_PLAIN_WORDS);
  scratch->styles.reserve(MAX_PLAIN_WORDS);
  scratch->ranges.reserve(MAX_PLAIN_WORDS);
  scratch->visualOrder.reserve(MAX_PLAIN_WORDS);
  scratch->visualWords.reserve(MAX_PLAIN_WORDS);
  scratch->visualRanges.reserve(MAX_PLAIN_WORDS);
  lookup->selectionPages.reserve(SELECTION_PAGE_WINDOW);
  for (int p = 0; p < pageCount; ++p) {
    auto page = makeUniqueNoThrow<Page>();
    if (!page) {
      LOG_ERR("DICT", "OOM: selection page (%u bytes)", static_cast<unsigned>(sizeof(Page)));
      return false;
    }
    const int firstLine = (content.selectionPage + p) * content.linesPerPage;
    const int lastLine = std::min(firstLine + content.linesPerPage, static_cast<int>(content.lines.size()));
    heap = HalMemory::getDefaultHeap();
    const size_t pageBytes = (lastLine - firstLine) * (sizeof(PageLine) + sizeof(std::unique_ptr<PageElement>));
    if (heap.freeBytes < pageBytes + HEAP_HEADROOM || heap.largestBlockBytes < pageBytes) return false;
    page->elements.reserve(lastLine - firstLine);
    for (int row = firstLine; row < lastLine; ++row) {
      const auto& line = content.lines[row];
      if (!line.len) continue;
      const size_t length =
          utf8SafeTruncateBuffer(content.text.c_str() + line.start, std::min<size_t>(line.len, MAX_LINE_BYTES));
      scratch->text.assign(content.text.c_str() + line.start, length);
      heap = HalMemory::getDefaultHeap();
      const size_t lineBytes = length * (sizeof(TextBlock::SourceRange) + 12) + sizeof(TextBlock) + 1024;
      if (heap.freeBytes < lineBytes + HEAP_HEADROOM || heap.largestBlockBytes < lineBytes) return false;
      scratch->layout(*this, fontId, line.start);
      auto block = scratch->pack();
      if (!block || !block->valid()) {
        LOG_ERR("DICT", "OOM: selection line (%u byte budget)", static_cast<unsigned>(lineBytes));
        return false;
      }
      auto element = makeUniqueNoThrow<PageLine>(std::move(block), 0, (row - firstLine) * lineHeight);
      if (!element) {
        LOG_ERR("DICT", "OOM: selection element (%u bytes)", static_cast<unsigned>(sizeof(PageLine)));
        return false;
      }
      page->elements.push_back(std::move(element));
    }
    lookup->selectionPages.push_back(std::move(page));
  }
  return true;
}

void DictionaryDefinitionActivity::startSelection(const int x, const int y) {
  RenderLock lock;
  if (!content.selection.valid || x >= 0) {
    content.selectionPage = content.currentPage;
    content.selection.valid = false;
  }
  std::span<const std::unique_ptr<Page>> pages;
  if (content.pages.empty()) {
    if (!buildPlainSelectionPages()) {
      LOG_ERR("DICT", "Cannot allocate plain definition selection");
      lookup->selectionPages.clear();
      showMessage(StrId::STR_DICT_LOW_MEMORY);
      return;
    }
    pages = lookup->selectionPages;
  } else {
    pages = std::span(content.pages)
                .subspan(content.selectionPage,
                         std::min<size_t>(SELECTION_PAGE_WINDOW, content.pages.size() - content.selectionPage));
  }
  const auto body = bodyArea();
  auto selection =
      makeUniqueNoThrow<ClipSelectionActivity>(renderer, mappedInput, pages, body.x, body.y, content.selection, x, y);
  if (!selection) {
    LOG_ERR("DICT", "OOM: definition selection (%u bytes)", static_cast<unsigned>(sizeof(ClipSelectionActivity)));
    lookup->selectionPages.clear();
    showMessage(StrId::STR_DICT_LOW_MEMORY);
    return;
  }
  startActivityForResult(std::move(selection), [this](const ActivityResult& result) {
    RenderLock lock;
    lookup->selectionPages.clear();
    if (result.isCancelled) return;
    const auto& selected = std::get<ClippingResult>(result.data);
    content.currentPage = content.selectionPage + selected.endPageOffset;
    content.selection = {selected.startPageOffset, selected.endPageOffset, selected.startWordIndex,
                         selected.endWordIndex, true};
    if (lookup->depth == lookup->history.size()) {
      showMessage(StrId::STR_DICT_HISTORY_FULL);
      return;
    }
    const auto heap = HalMemory::getDefaultHeap();
    if (heap.largestBlockBytes < selected.text.size() + 1 || heap.freeBytes < selected.text.size() + HEAP_HEADROOM) {
      LOG_ERR("DICT", "Low heap for lookup text (%u bytes)", static_cast<unsigned>(selected.text.size() + 1));
      showMessage(StrId::STR_DICT_LOW_MEMORY);
      return;
    }
    lookup->pendingWord = selected.text;
  });
}

void DictionaryDefinitionActivity::loop() {
  if (initialLayoutFailed) {
    if (millis() - messageTime >= MESSAGE_DURATION_MS) finish();
    return;
  }
  if (lookup && !lookup->pendingWord.empty()) {
    navigateDefinition(false);
    return;
  }
  if (messageVisible && millis() - messageTime >= MESSAGE_DURATION_MS) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) {
      messageVisible = false;
      requestUpdate();
    }
  }
  if (popupMode) {
    loopPopup();
    return;
  }
  const int totalPages = content.totalPages;
  int sx = 0;
  int sy = 0;
  const bool longPress = lookup && mappedInput.wasScreenLongPress(sx, sy);
  const bool headerLongPress = longPress && HeaderBackTapTarget::containsUnpadded(sx, sy);
  if (headerLongPress || mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (lookup && (headerLongPress || mappedInput.getHeldTime() >= ReaderUtils::GO_BACK_OR_HOME_MS)) {
      ActivityResult result;
      result.isCancelled = true;
      setResult(std::move(result));
      finish();
    } else if (lookup && lookup->depth > 0)
      navigateDefinition(true);
    else
      finish();
    return;
  }
  if (longPress && SETTINGS.isReaderTouchEnabled()) {
    startSelection(sx, sy);
    return;
  }
  if (lookup && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    startSelection();
    return;
  }

  // Page navigation must keep polling input while the render task refreshes the display.
  auto currentPage = std::atomic_ref(content.currentPage);
  // Same tap zones as the reader page turns: left third = previous page,
  // the rest = next. Back is the usual left-edge swipe.
  int tx = 0;
  int ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    if (tx < renderer.getScreenWidth() / 3) {
      if (currentPage > 0) {
        haptic_feedback::touchAction();
        currentPage--;
        content.selection.valid = false;
        requestUpdate();
      }
    } else if (currentPage + 1 < totalPages) {
      haptic_feedback::touchAction();
      currentPage++;
      content.selection.valid = false;
      requestUpdate();
    }
    return;
  }

  buttonNavigator.onNext([this, &currentPage] {
    if (currentPage + 1 < content.totalPages) {
      currentPage++;
      content.selection.valid = false;
      requestUpdate();
    }
  });

  buttonNavigator.onPrevious([this, &currentPage] {
    if (currentPage > 0) {
      currentPage--;
      content.selection.valid = false;
      requestUpdate();
    }
  });
}

// Popup-card input. Back closes (a long hold cancels, like the full screen;
// otherwise a chained lookup goes back in history first). Confirm highlights
// the looked-up passage. Touch: outside the card closes; the footer buttons
// highlight, expand, or close; a tap in the body turns the card's pages; a
// long-press on a word in the body opens the usual word selection, so chained
// lookups keep working from the card.
void DictionaryDefinitionActivity::loopPopup() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (lookup && mappedInput.getHeldTime() >= ReaderUtils::GO_BACK_OR_HOME_MS) {
      ActivityResult result;
      result.isCancelled = true;
      setResult(std::move(result));
      finish();
    } else if (lookup && lookup->depth > 0) {
      navigateDefinition(true);
    } else {
      finish();
    }
    return;
  }
  if ((lookup || notFoundCard) && mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    highlightCurrentPassage();
    return;
  }

  auto currentPage = std::atomic_ref(content.currentPage);
  int tx = 0;
  int ty = 0;
  // Central tap feedback for the footer icon buttons (Destacar / Copiar / Estender).
  bool pressHeld = false;
  {
    int hx = 0, hy = 0;
    const bool held = mappedInput.isScreenTouchHeld(hx, hy);
    press_.update(renderer, held, hx, hy, [this](int x, int y, ex::Box& b, int& rad) {
      for (int i = 0; i < POPUP_CARD_FOOTER_BUTTONS; i++) {
        const Rect button = cardFooterButtonRect(i);
        if (x >= button.x && x < button.x + button.width && y >= button.y && y < button.y + button.height) {
          b = ex::Box{button.x, button.y, button.width, button.height};
          rad = button.height / 2;
          return true;
        }
      }
      return false;
    });
    pressHeld = held;
  }
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    press_.release();
    if (lookup && !notFoundCard && SETTINGS.isReaderTouchEnabled() && pointInCardBody(tx, ty)) {
      startSelection(tx, ty);
    }
    return;
  }
  if (mappedInput.wasScreenTapped(tx, ty)) {
    press_.release();  // the action's repaint replaces the pressed frame
    if (!pointInCard(tx, ty)) {
      finish();
      return;
    }
    switch (cardActionAt(tx, ty)) {
      case CardAction::Highlight:
        highlightCurrentPassage();
        return;
      case CardAction::Copy:
        finishWith(false, true, false);
        return;
      case CardAction::Extend:
        finishWith(false, false, true);
        return;
      case CardAction::None:
        break;
    }
    const Rect card = cardRect();
    if (ty < card.y + POPUP_CARD_HEADER_HEIGHT || ty >= card.y + card.height - POPUP_CARD_FOOTER_HEIGHT) {
      return;  // header/footer taps do nothing (no page turn)
    }
    const int totalPages = content.totalPages;
    if (tx < card.x + card.width / 3) {
      if (currentPage > 0) {
        haptic_feedback::touchAction();
        currentPage--;
        content.selection.valid = false;
        requestUpdate();
      }
    } else if (currentPage + 1 < totalPages) {
      haptic_feedback::touchAction();
      currentPage++;
      content.selection.valid = false;
      requestUpdate();
    }
    return;
  }
  if (!pressHeld && press_.release()) requestUpdate();  // finger slid off the button: drop the pressed frame

  buttonNavigator.onNext([this, &currentPage] {
    if (currentPage + 1 < content.totalPages) {
      currentPage++;
      content.selection.valid = false;
      requestUpdate();
    }
  });

  buttonNavigator.onPrevious([this, &currentPage] {
    if (currentPage > 0) {
      currentPage--;
      content.selection.valid = false;
      requestUpdate();
    }
  });
}

// Expand the same definition to the full-screen viewer. The styled layout
// consumed the definition text, so the current word is looked up again and
// laid out for the full viewport — the same re-lookup the history
// navigation uses. The page index is clamped: the full screen fits more
// lines per page, so the card's page may not exist there. Nothing is
// recorded in the vocabulary: expanding is not a new lookup. On failure the
// card stays exactly as it was.
void DictionaryDefinitionActivity::expandToFullScreen() {
  if (!lookup) return;
  // The loop task runs unlocked while the render task draws under RenderLock:
  // take the lock for the whole expand, exactly as navigateDefinition does,
  // so no render can observe the layout or the background page mid-move.
  // This only calls requestUpdate(), never requestUpdateAndWait(), so there
  // is no deadlock risk.
  RenderLock lock;
  // Free the rebuildable SD font caches first, as navigateDefinition does:
  // the re-lookup and the new layout need the headroom. The old content
  // must stay until the new layout succeeds, so it is not released here.
  if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
  // Lay out for the full screen, not the card: bodyArea() sizes from
  // popupMode, so it must be off before prepareDefinition runs.
  popupMode = false;
  const int savedPage = content.currentPage;
  Definition next;
  auto result = Dictionary::LookupResult::Found;
  const bool found = lookup->dictionary.lookup(lookup->query.c_str(), next.text, next.headword, &result);
  if (!found || !prepareDefinition(next, /*forcePlain=*/false)) {
    // Restore the card exactly as it was.
    popupMode = true;
    showMessage(found ? StrId::STR_DICT_LOW_MEMORY : StrId::STR_DICT_READ_FAILED);
    return;
  }
  next.currentPage = std::min(savedPage, next.totalPages - 1);
  next.selectionPage = 0;
  backgroundPage.reset();
  content = std::move(next);
  requestUpdate();
}

// Ask the reader to highlight the passage this lookup came from. The reader
// owns the selection (word indices, book position); the card only signals
// the intent through the result.
void DictionaryDefinitionActivity::highlightCurrentPassage() {
  ActivityResult result{DictionaryResult{true}};
  setResult(std::move(result));
  finish();
}

// Draws the current page: a styled Page when the HTML layout succeeded,
// otherwise the wrapped line spans (copied into a stack buffer for NUL
// termination). Called twice per render: once in font-cache scan mode, once
// for the real paint.
void DictionaryDefinitionActivity::drawBody(const int fontId, const int x, const int startY,
                                            const int currentPage) const {
  const auto& pages = content.pages;
  const auto& lines = content.lines;
  const auto& definition = content.text;
  const int linesPerPage = content.linesPerPage;
  if (!pages.empty()) {
    pages[currentPage]->render(renderer, fontId, x, startY);
    return;
  }
  const int lineHeight = renderer.getLineHeight(fontId, PLAIN_TEXT_LINE_SPACING);
  char buf[MAX_LINE_BYTES + 1];
  const int firstLine = currentPage * linesPerPage;
  const int lastLine = std::min(firstLine + linesPerPage, static_cast<int>(lines.size()));
  for (int i = firstLine; i < lastLine; i++) {
    if (lines[i].len == 0) continue;
    const size_t len = utf8SafeTruncateBuffer(definition.c_str() + lines[i].start,
                                              std::min(static_cast<size_t>(lines[i].len), MAX_LINE_BYTES));
    memcpy(buf, definition.c_str() + lines[i].start, len);
    buf[len] = '\0';
    renderer.drawText(fontId, x, startY + (i - firstLine) * lineHeight, buf, true,
                      lines[i].bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  }
}

// Popup card: the reader page underneath, the definition in a centered card.
// The card is drawn over a freshly rendered page (not over the stale
// "Looking up" popup), so the background is always the page the lookup
// started from. Fast refresh: the card is transient chrome, like the
// lookup's own busy popup.
void DictionaryDefinitionActivity::renderPopup() {
  const int currentPage = std::atomic_ref(content.currentPage).load();
  const int totalPages = content.totalPages;
  renderer.clearScreen();

  // Background: the reader page the lookup started from.
  if (backgroundPage) {
    auto* fcm = renderer.getFontCacheManager();
    auto scope = fcm->createPrewarmScope();
    backgroundPage->render(renderer, backgroundFontId, backgroundMarginLeft, backgroundMarginTop);
    scope.endScanAndPrewarm();
    backgroundPage->render(renderer, backgroundFontId, backgroundMarginLeft, backgroundMarginTop);
  }

  // Card: ElementX floating card (1 px black hairline, white face, hard shadow).
  const Rect card = cardRect();
  const ex::Box cardBox{card.x, card.y, card.width, card.height};
  ex::hardShadow(renderer, cardBox, POPUP_CARD_CORNER_RADIUS);
  renderer.fillRoundedRect(card.x, card.y, card.width, card.height, POPUP_CARD_CORNER_RADIUS, Color::Black);
  renderer.fillRoundedRect(card.x + POPUP_CARD_BORDER_WIDTH, card.y + POPUP_CARD_BORDER_WIDTH,
                           card.width - 2 * POPUP_CARD_BORDER_WIDTH, card.height - 2 * POPUP_CARD_BORDER_WIDTH,
                           POPUP_CARD_CORNER_RADIUS - POPUP_CARD_BORDER_WIDTH, Color::White);

  // Header: headword (Montserrat 20) on the left, x/y page counter on the right, hairline below.
  char counter[16] = {};
  if (totalPages > 1) {
    snprintf(counter, sizeof(counter), "%d/%d", currentPage + 1, totalPages);
  }
  const int counterWidth = counter[0] ? renderer.getTextWidth(ex::F_14_SB, counter) : 0;
  const int maxHeadwordWidth =
      card.width - 2 * POPUP_CARD_PADDING - counterWidth - (counter[0] ? POPUP_CARD_PADDING : 0);
  // The headword is bounded (a stack-free ex::fit copy per render is fine: page turns only).
  const std::string headword = ex::fit(renderer, ex::F_20_SB, content.headword.c_str(), maxHeadwordWidth);
  const int headerCy = card.y + POPUP_CARD_HEADER_HEIGHT / 2;
  ex::textCY(renderer, ex::F_20_SB, card.x + POPUP_CARD_PADDING, headerCy, headword.c_str());
  if (counter[0]) {
    ex::textCY(renderer, ex::F_14_SB, card.x + card.width - POPUP_CARD_PADDING, headerCy, counter, ex::Align::Right);
  }
  renderer.fillRect(card.x + POPUP_CARD_PADDING, card.y + POPUP_CARD_HEADER_HEIGHT, card.width - 2 * POPUP_CARD_PADDING,
                    1, true);

  // Body: the same layout as the full-screen viewer, inside the card.
  const int fontId = SETTINGS.getReaderFontId();
  const BodyArea body = bodyArea();
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  drawBody(fontId, body.x, body.y, currentPage);  // scan pass: records codepoints only
  scope.endScanAndPrewarm();
  drawBody(fontId, body.x, body.y, currentPage);

  // Footer: hairline, then the icon-only action row: Destacar (primary, filled), Copiar, Estender.
  const int footerY = card.y + card.height - POPUP_CARD_FOOTER_HEIGHT;
  renderer.fillRect(card.x + POPUP_CARD_PADDING, footerY, card.width - 2 * POPUP_CARD_PADDING, 1, true);
  static constexpr ex::Ic kFooterIcons[POPUP_CARD_FOOTER_BUTTONS] = {ex::Ic::Highlighter, ex::Ic::Copy,
                                                                     ex::Ic::MoveH};
  for (int i = 0; i < POPUP_CARD_FOOTER_BUTTONS; i++) {
    const Rect button = cardFooterButtonRect(i);
    const bool primary = i == 0;
    const int radius = button.height / 2;
    renderer.fillRoundedRect(button.x, button.y, button.width, button.height, radius, Color::Black);
    if (!primary) {
      renderer.fillRoundedRect(button.x + 1, button.y + 1, button.width - 2, button.height - 2, radius - 1,
                               Color::White);
    }
    ex::iconCenter(renderer, kFooterIcons[i], 24, button.x + button.width / 2, button.y + button.height / 2, !primary);
  }

  if (messageVisible) {
    GUI.drawPopup(renderer, I18N.get(message));
    return;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void DictionaryDefinitionActivity::render(RenderLock&&) {
  if (popupMode) {
    renderPopup();
    return;
  }
  const int currentPage = std::atomic_ref(content.currentPage).load();
  const int totalPages = content.totalPages;
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto orientation = renderer.getOrientation();
  const bool isLandscapeCw = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool isLandscapeCcw = orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const bool isInverted = orientation == GfxRenderer::Orientation::PortraitInverted;
  const int hintGutterWidth = (isLandscapeCw || isLandscapeCcw) ? metrics.sideButtonHintsWidth : 0;
  const int contentX = isLandscapeCw ? hintGutterWidth : 0;
  const int contentWidth = renderer.getScreenWidth() - hintGutterWidth;
  const int contentY = isInverted ? metrics.buttonHintsHeight : 0;

  char counter[16] = {};
  if (totalPages > 1) {
    snprintf(counter, sizeof(counter), "%d/%d", currentPage + 1, totalPages);
  }
  GUI.drawHeader(renderer, Rect{contentX, contentY + metrics.topPadding, contentWidth, metrics.headerHeight},
                 content.headword.c_str(), counter[0] ? counter : nullptr);

  // Body: two-pass draw inside a prewarm scope (same pattern as the reader's
  // renderContents) so SD-card font glyphs load from SD in one batch instead
  // of one on-demand overflow read per character on every page turn.
  const int fontId = SETTINGS.getReaderFontId();
  const BodyArea body = bodyArea();
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  drawBody(fontId, body.x, body.y, currentPage);  // scan pass: records codepoints only
  scope.endScanAndPrewarm();
  drawBody(fontId, body.x, body.y, currentPage);

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), lookup ? tr(STR_LOOKUP) : "", (currentPage > 0 ? "<" : ""),
                                            (currentPage + 1 < totalPages ? ">" : ""));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  if (messageVisible) {
    GUI.drawPopup(renderer, I18N.get(message));
    return;
  }
  renderer.displayBuffer();
}
