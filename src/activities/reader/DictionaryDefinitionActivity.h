#pragma once

#include "components/elementx/ExUi.h"

#include <Epub/Page.h>
#include <I18n.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ClipSelectionActivity.h"
#include "activities/Activity.h"
#include "util/ButtonNavigator.h"
#include "util/Dictionary.h"
#include "vocabulary/VocabularyStore.h"

// Paged viewer for one dictionary definition. HTML definitions are laid out
// through the EPUB chapter parser into styled Pages; anything else (plain
// text, or HTML too damaged to parse) is word-wrapped once on entry and each
// page renders spans of the original string, so no per-line copies are held.
class DictionaryDefinitionActivity final : public Activity {
 public:
  explicit DictionaryDefinitionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string headword,
                                        std::string definition, bool htmlDefinition = false)
      : Activity("DictionaryDefinition", renderer, mappedInput),
        content{.headword = std::move(headword), .text = std::move(definition)},
        htmlDefinition(htmlDefinition) {}

  bool enableLookup(Dictionary& dictionary, std::string&& query);

  // ElementX popup card: show this definition as a card over the reader page
  // instead of a full-screen activity. The reader page is moved in so the
  // card renders over it; without a background page the activity stays
  // full-screen (vocabulary, highlights, clippings, plugins). The lookup
  // history, chained lookups and vocabulary recording work the same in both
  // modes; "View all" expands the same definition to full screen.
  void enablePopup(std::unique_ptr<Page> backgroundPage, int marginLeft, int marginTop, int fontId);

  // Book context for the vocabulary history, from the lookup that opened
  // this definition. Chained lookups (a word followed inside a definition)
  // are recorded with the same book context.
  void setVocabularyContext(VocabularyContext context);

  // Popup card placement: screen rows (px) of the looked-up word; the card sits below it, or above when there is
  // not enough room below. -1 = no anchor (centred).
  void setAnchor(int top, int bottom) {
    anchorTop = top;
    anchorBottom = bottom;
  }
  // The word has no definition (or no dictionary is installed): same card, "Sem definicao" line, same icon row.
  void setNotFoundCard() { notFoundCard = true; }

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  ex::PressTracker press_;  // instant pressed-state feedback for the footer icon buttons
  // One wrapped display line: a byte span of `definition`. Wrapping keeps
  // lines under the screen width, so uint16_t length is ample.
  struct PlainSelectionLine;

  struct Line {
    uint32_t start;
    uint16_t len;
    bool bold;
  };

  // Usable body-text area between the header and the button hints.
  struct BodyArea {
    int x;
    int y;
    int width;
    int height;
  };

  BodyArea bodyArea() const;

  struct Definition {
    std::string headword;
    std::string text;
    std::vector<std::unique_ptr<Page>> pages;
    std::vector<Line> lines;
    int currentPage = 0;
    int totalPages = 1;
    int linesPerPage = 1;
    int selectionPage = 0;
    ClipSelectionActivity::Selection selection;

    void releasePayload() {
      std::string{}.swap(text);
      std::vector<std::unique_ptr<Page>>{}.swap(pages);
      std::vector<Line>{}.swap(lines);
    }
  };

  // Replay the original query: the displayed headword may be a stem or synonym.
  struct HistoryEntry {
    std::string query;
    int page = 0;
    int selectionPage = 0;
    ClipSelectionActivity::Selection selection;
    bool styled = false;
  };

  struct LookupState {
    explicit LookupState(Dictionary& dictionary) : dictionary(dictionary) {}
    Dictionary& dictionary;  // Owned by the retained DictionaryWordSelectActivity parent.
    std::array<HistoryEntry, 16> history;
    size_t depth = 0;
    std::string query;
    std::string pendingWord;
    std::vector<std::unique_ptr<Page>> selectionPages;
  };

  bool prepareDefinition(Definition& next, bool forcePlain = false);
  bool layoutHtmlPages(Definition& next);
  bool wrapText(Definition& next);
  bool reserveLines(Definition& next, size_t count);
  int measureSpan(int fontId, const char* text, size_t len, EpdFontFamily::Style family = EpdFontFamily::REGULAR) const;
  void drawBody(int fontId, int x, int startY, int currentPage) const;
  void startSelection(int x = -1, int y = -1);
  bool buildPlainSelectionPages();
  void navigateDefinition(bool back);
  bool restoreCurrentDefinition(bool styled);
  void showMessage(StrId message);

  // Popup-card geometry and actions (popup mode only). The card is centered
  // in the oriented viewable area; the body is laid out inside it, so long
  // definitions paginate within the card.
  Rect cardRect() const;
  bool pointInCard(int x, int y) const;
  bool pointInCardBody(int x, int y) const;
  enum class CardAction : uint8_t { None, Highlight, Copy, Extend };
  void fitPopupHeight();
  void finishWith(bool highlight, bool copy, bool extend);
  CardAction cardActionAt(int x, int y) const;
  Rect cardFooterButtonRect(int index) const;
  void renderPopup();
  void loopPopup();
  void expandToFullScreen();
  void highlightCurrentPassage();
  // reader-dict puts the pronunciation on the definition's first line
  // ("PT: /tɾi.ɡu.nu.mɨ.ˈtɾi.ɐ/"). When the definition font cannot render
  // one of its IPA codepoints the line would show as replacement diamonds,
  // so it is hidden instead of inventing a pronunciation. Only the leading
  // line is touched, and only when coverage is actually missing.
  void stripUnrenderablePronunciation(std::string& text) const;

  Definition content;
  const bool htmlDefinition;
  std::unique_ptr<LookupState> lookup;
  VocabularyContext vocabularyContext;
  bool recordVocabulary = false;
  StrId message = StrId::STR_DICT_NOT_FOUND;
  unsigned long messageTime = 0;
  bool messageVisible = false;
  bool initialLayoutFailed = false;
  ButtonNavigator buttonNavigator;

  // Popup-card mode (see enablePopup). The background page is owned here
  // only while the card is up; expanding to full screen releases it.
  bool popupMode = false;
  std::unique_ptr<Page> backgroundPage;
  int backgroundMarginLeft = 0;
  int backgroundMarginTop = 0;
  int backgroundFontId = 0;
  int anchorTop = -1;
  int anchorBottom = -1;
  bool notFoundCard = false;
  int popupMaxH = 0;  // tallest card the screen allows around the word
  int popupH = 0;     // card height fitted to the definition (0 until laid out)
};
