#include "EpubReaderActivity.h"

#include "util/ReflowTiming.h"

#include <BlePageTurner.h>
#include <Epub/Page.h>
#include <Epub/blocks/TextBlock.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_system.h>

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <limits>

#include "../../util/BookmarkFile.h"
#include "BookmarkEntry.h"
#include "ChapterBuildGate.h"
#include "ClipSelectionActivity.h"
#include "ClippingStore.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "DictionaryWordSelectActivity.h"
#include "EpubReaderBookmarksActivity.h"
#include "EpubReaderChapterSelectionActivity.h"
#include "EpubReaderClippingListActivity.h"
#include "EpubReaderFootnoteSelectActivity.h"
#include "EpubReaderPercentSelectionActivity.h"
#include "EpubReaderUtils.h"
#include "KOReaderCredentialStore.h"
#include "KOReaderSyncActivity.h"
#include "MappedInputManager.h"
#include "ProgressMapper.h"
#include "QrDisplayActivity.h"
#include "ReaderActivity.h"
#include "ReaderFontSizes.h"
#include "ReaderLineSpacing.h"
#include "ReaderCornerHit.h"
#include "ReaderSheets.h"
#include "ReaderStylePresets.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "activities/util/FrontlightPanelActivity.h"
#include "ReaderUtils.h"
#include "RecentBooksStore.h"
#include "SdCardFont.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/settings/TextSettingsActivity.h"
#include "clippings/ClippingText.h"
#include "clippings/ClippingsManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/DictionaryRegistry.h"
#include "util/BookmarkUtil.h"
#include "util/ButtonNavigator.h"
#include "util/ScreenshotUtil.h"
#include "vocabulary/VocabularyStore.h"

namespace {
// The X4 Pro and X4 Classic carry the X4's panel but sit outside isXteinkDevice()
// (that helper also gates power management). Overlay refresh choices are per-panel:
// this family runs the grayscale anti-aliasing pass, so chrome painted over a
// fresh page needs the HALF ghost-cleanup and closing re-renders the page.
bool xteinkClassPanel() {
  return gpio.isXteinkDevice() || BoardConfig::isX4Pro() || BoardConfig::isX4Classic() || BoardConfig::isEegoA4();
}

constexpr int PAGE_TURN_RATES[] = {1, 1, 3, 6, 12};
constexpr float bookmarkProgressEpsilon = 0.0001f;
constexpr int CLIP_SELECTION_PAGE_WINDOW = 3;

// Word i's font: headings and CSS font-size runs can differ from the section font.
int clippingWordFont(const GfxRenderer& renderer, const int fontId, const TextBlock& block, const uint16_t i) {
  return TextBlock::renderFontId(renderer, block.wordFontId(i, fontId), fontId);
}

Rect clippingWordRect(const GfxRenderer& renderer, const int fontId, const PageLine& line, const uint16_t i,
                      const int top, const int left, const int wordWidth) {
  const auto& block = line.getBlock();
  const int wordFont = clippingWordFont(renderer, fontId, *block, i);
  const char* text = block->wordText(i);
  const auto style = static_cast<EpdFontFamily::Style>(block->wordStyle(i) & ~EpdFontFamily::UNDERLINE);
  const int skipX =
      clippingText::hasEmSpacePrefix(text) ? renderer.getTextAdvanceX(wordFont, "\xe2\x80\x83", style) : 0;
  int width = wordWidth - skipX;
  if (i + 1 < block->wordCount() && block->wordXpos(i + 1) > block->wordXpos(i)) {
    width = std::min(width, static_cast<int>(block->wordXpos(i + 1) - block->wordXpos(i) - skipX));
  }
  const int lineFont = TextBlock::renderFontId(renderer, block->blockFontId(fontId), fontId);
  return Rect{left + line.xPos + block->wordXpos(i) + skipX,
              top + line.yPos + block->getRubyShift(renderer.getFontAscenderSize(lineFont)) +
                  block->wordYOffset(renderer, fontId, i),
              width, renderer.getLineHeight(wordFont)};
}

int clampPercent(int percent) {
  if (percent < 0) {
    return 0;
  }
  if (percent > 100) {
    return 100;
  }
  return percent;
}

constexpr char READ_FOLDER[] = "/read";

bool isInReadFolder(const std::string& path) {
  constexpr size_t n = sizeof(READ_FOLDER) - 1;
  return path.size() > n && path.compare(0, n, READ_FOLDER) == 0 && path[n] == '/';
}

struct ProgressRange {
  float start;
  float end;
};

ProgressRange getPageProgressRange(const std::shared_ptr<Epub>& epub, const int spineIndex, const int page,
                                   const int pageCount) {
  if (pageCount <= 1) {
    return {epub->calculateProgress(spineIndex, 0.0f), epub->calculateProgress(spineIndex, 1.0f)};
  }

  const float step = 1.0f / static_cast<float>(pageCount - 1);
  const float anchor = std::clamp(static_cast<float>(page) * step, 0.0f, 1.0f);
  const float start = std::max(0.0f, anchor - (step * 0.5f));
  const float end = std::min(1.0f, anchor + (step * 0.5f));
  return {epub->calculateProgress(spineIndex, start), epub->calculateProgress(spineIndex, end)};
}

bool bookmarkMatchesProgress(const BookmarkEntry& bookmark, const int spineIndex, const int page, const int pageCount,
                             const ProgressRange& pageRange) {
  if (bookmark.computedSpineIndex == spineIndex && bookmark.computedChapterPageCount == pageCount &&
      bookmark.computedChapterProgress == page) {
    return true;
  }

  const float bookmarkProgress = std::clamp(bookmark.percentage, 0.0f, 1.0f);
  return bookmarkProgress + bookmarkProgressEpsilon >= pageRange.start &&
         bookmarkProgress - bookmarkProgressEpsilon <= pageRange.end;
}

std::string buildReadFolderDestination(const std::string& srcPath) {
  const size_t lastSlash = srcPath.rfind('/');
  const std::string filename = (lastSlash != std::string::npos) ? srcPath.substr(lastSlash + 1) : srcPath;

  Storage.mkdir(READ_FOLDER);
  std::string dstPath = std::string(READ_FOLDER) + "/" + filename;
  if (!Storage.exists(dstPath.c_str())) {
    return dstPath;
  }

  const size_t dotPos = filename.rfind('.');
  const std::string base = (dotPos != std::string::npos) ? filename.substr(0, dotPos) : filename;
  const std::string ext = (dotPos != std::string::npos) ? filename.substr(dotPos) : "";
  int suffix = 2;
  do {
    dstPath = std::string(READ_FOLDER) + "/" + base + " (" + std::to_string(suffix) + ")" + ext;
    suffix++;
  } while (Storage.exists(dstPath.c_str()) && suffix < 100);
  return dstPath;
}

void moveFinishedBookToReadFolder(const std::string& srcPath, const std::string& dstPath,
                                  const std::string& oldCachePath) {
  LOG_INF("ERS", "Moving finished epub: %s -> %s", srcPath.c_str(), dstPath.c_str());
  if (!ClippingStore::moveBook(srcPath, dstPath)) {
    LOG_ERR("ERS", "Failed to move finished book and clippings to '/Read' folder");
    return;
  }

  // Protected-book sidecars travel with the book; a protected book separated
  // from its key no longer opens, so a failed move rolls everything back.
  static constexpr const char* SIDECARS[] = {".key", ".rights"};
  for (size_t i = 0; i < std::size(SIDECARS); i++) {
    const std::string from = srcPath + SIDECARS[i];
    if (!Storage.exists(from.c_str())) continue;
    const std::string to = dstPath + SIDECARS[i];
    if (Storage.rename(from.c_str(), to.c_str())) continue;
    LOG_ERR("ERS", "Failed to move sidecar %s -> %s", from.c_str(), to.c_str());
    for (size_t j = 0; j < i; j++) {
      Storage.rename((dstPath + SIDECARS[j]).c_str(), (srcPath + SIDECARS[j]).c_str());
    }
    if (!Storage.rename(dstPath.c_str(), srcPath.c_str())) {
      LOG_ERR("ERS", "Failed to restore epub after sidecar move failure: %s -> %s", dstPath.c_str(), srcPath.c_str());
    }
    return;
  }

  const std::string newCachePath = "/.crosspoint/epub_" + std::to_string(std::hash<std::string>{}(dstPath));
  bool cacheMoved = false;
  if (!oldCachePath.empty() && Storage.exists(oldCachePath.c_str())) {
    cacheMoved = Storage.rename(oldCachePath.c_str(), newCachePath.c_str());
    if (!cacheMoved) {
      LOG_ERR("ERS", "Failed to rename cache dir %s -> %s (non-fatal)", oldCachePath.c_str(), newCachePath.c_str());
    }
  }

  RECENT_BOOKS.updatePath(srcPath, dstPath, oldCachePath, cacheMoved ? newCachePath : oldCachePath);
  if (APP_STATE.openEpubPath == srcPath) {
    APP_STATE.openEpubPath = dstPath;
    APP_STATE.saveToFile();
  }
}

// A button contact is closed right now. Reads the Xteink ADC ladder, power pin, and T5S3 expander
// key only; on other boards a press stops the build once the loop has debounced it.
bool buttonContactClosed() { return gpio.rawInputActive(); }

}  // namespace

EpubReaderActivity::~EpubReaderActivity() {
  ImageBlock::setExtractor(nullptr, nullptr);
  // ActivityManager destroys activities with its RenderLock already held;
  // taking another here self-deadlocks (renderingMutex is non-recursive).
  settleOverlayRefresh();
  discardOverlayPage();  // free the overlay's page snapshot if one is held
  if (textApplyPending) SETTINGS.saveToFile();  // a Fonte change still inside its debounce window
  // A radio still stopped for this book's build may start again in the next one.
  if (radioReleasedForBuild.load()) bleturner::afterPaint();

  if (footnoteDepth > 0 && epub) saveLinkStack();

  section.reset();
  CLIPPINGS.unload();
  if (pendingReadFolderMove && epub) {
    const std::string srcPath = epub->getPath();
    const std::string oldCachePath = epub->getCachePath();
    const std::string dstPath = buildReadFolderDestination(srcPath);
    epub.reset();
    moveFinishedBookToReadFolder(srcPath, dstPath, oldCachePath);
  } else {
    epub.reset();
  }
}

bool EpubReaderActivity::loadBook() {
  auto loadedEpub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
  if (!loadedEpub) {
    LOG_ERR("ERS", "Failed to allocate EPUB object");
    return false;
  }

  const bool uncached = !Storage.exists((loadedEpub->getCachePath() + "/book.bin").c_str());
  if (uncached) {
    disableFastInitialRefresh();
    GUI.drawPopup(renderer, tr(STR_INDEXING));
  }

  bool loaded;
  {
    std::optional<GfxRenderer::FrameBufferLoan> loan;
    if (uncached) loan.emplace(renderer);
    loaded = loadedEpub->load(true, SETTINGS.embeddedStyle == 0);
  }
  if (!loaded) {
    // Surfaced by handleLoadFailure() as a dialog; loadedEpub dies with this
    // scope, so carry the reason out in a member.
    loadProtectionError = loadedEpub->getProtectionError();
    LOG_ERR("ERS", "Failed to load EPUB%s%s", loadProtectionError.empty() ? "" : ": ", loadProtectionError.c_str());
    return false;
  }
  epub = std::move(loadedEpub);

  ImageBlock::clearRenderFailures();
  ImageBlock::setExtractor(epub.get(), [](void* ctx, const char* src, const char* dest) {
    return static_cast<Epub*>(ctx)->extractItemToFile(src, dest);
  });

  epub->setupCacheDir();

  HalFile f;
  if (Storage.openFileForRead("ERS", epub->getCachePath() + "/progress.bin", f)) {
    uint8_t data[10];
    int dataSize = f.read(data, sizeof(data));
    if (dataSize == 4 || dataSize == 6 || dataSize == 10) {
      currentSpineIndex = data[0] + (data[1] << 8);
      nextPageNumber = data[2] + (data[3] << 8);
      if (nextPageNumber == UINT16_MAX) {
        LOG_DBG("ERS", "Ignoring stale last-page sentinel from progress cache");
        nextPageNumber = 0;
      }
      cachedSpineIndex = currentSpineIndex;
      LOG_DBG("ERS", "Loaded cache: %d, %d", currentSpineIndex, nextPageNumber);
    }
    if (dataSize == 6) {
      cachedChapterTotalPageCount = data[4] + (data[5] << 8);
    } else if (dataSize == 10) {
      cachedChapterTotalPageCount = data[4] + (data[5] << 8);
      cachedVisibleTextOffset = static_cast<uint32_t>(data[6]) | (static_cast<uint32_t>(data[7]) << 8) |
                                (static_cast<uint32_t>(data[8]) << 16) | (static_cast<uint32_t>(data[9]) << 24);
    }
  }

  if (currentSpineIndex == 0) {
    int textSpineIndex = epub->getSpineIndexForTextReference();
    if (textSpineIndex != 0) {
      currentSpineIndex = textSpineIndex;
      cachedVisibleTextOffset.reset();
      LOG_DBG("ERS", "Opened for first time, navigating to text reference at index %d", textSpineIndex);
    }
  }

  loadLinkStack();
  loadCachedBookmarks();
  if (!CLIPPINGS.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub")) {
    LOG_ERR("CLIP", "Failed to load clippings for %s", epub->getPath().c_str());
  }
  return true;
}

ChapterPosition EpubReaderActivity::chapterPosition() const {
  if (section) return {section->currentPage, section->estimatedTotalPages()};
  return {nextPageNumber, cachedChapterTotalPageCount};
}

int EpubReaderActivity::bookPercentFor(const ChapterPosition& position) const {
  if (!epub || epub->getBookSize() == 0 || !position.hasTotal()) return 0;
  // The page index can run past the chapter's estimated total while it is still
  // building, so the fraction is clamped before the cast.
  const float fraction = epub->calculateProgress(currentSpineIndex, position.chapterFraction());
  return static_cast<int>(std::clamp(fraction, 0.0f, 1.0f) * 100.0f + 0.5f);
}

void EpubReaderActivity::openReaderMenu() {
  pendingManualTurn = 0;
  if (usesToolbarMenu() && !landscapeReader()) {
    // Reached from a child activity's result handler (footnotes, bookmarks,
    // go-to-percent... cancelled back to the menu), so the framebuffer holds
    // that screen, not the page: re-render the page and let renderBook() put
    // the toolbar on top. The in-reader fast path is openOverlay().
    overlay = Overlay::Menu;
    sheets.kind = rs::Kind::Menu;
    sheets.focus = mappedInput.hasTouch() ? -1 : 0;
    discardOverlayPage();
    requestUpdate();
    return;
  }
  openReaderMenuList();
}

// The classic full-screen list menu.
void EpubReaderActivity::openReaderMenuList() {
  pendingManualTurn = 0;
  // Child screens (chapter list, text settings) release the section to free its
  // pagination buffers; chapterPosition() covers that with the cached position.
  const ChapterPosition position = chapterPosition();
  const int bookProgressPercent = bookPercentFor(position);
  // The menu edits a copy of the auto page-turn rate: seed it with the live
  // one (off when automatic turning is not currently running) so the row
  // shows the active rate instead of always opening on Off.
  const uint8_t currentTurnOption = automaticPageTurnActive ? static_cast<uint8_t>(autoTurnOption) : 0;

  startActivityForResult(
      std::make_unique<EpubReaderMenuActivity>(renderer, mappedInput, epub->getTitle(), position.displayPage(),
                                               position.totalPages, bookProgressPercent, SETTINGS.orientation,
                                               currentTurnOption, !currentPageFootnotes.empty(),
                                               !cachedBookmarks.empty(), CLIPPINGS.hasClippings(), selectedMenuAction),
      [this, currentTurnOption](const ActivityResult& result) {
        const auto& menu = std::get<MenuResult>(result.data);

        if (SETTINGS.orientation != menu.orientation) {
          applyOrientation(menu.orientation);
        }

        // Apply the rate only when it changed: re-opening
        // the menu for anything else used to report Off and
        // silently stop automatic turning on close. When it
        // did not change, the menu still ate wall-clock
        // time, so restart the interval instead of turning
        // the page the instant the menu closes.
        if (menu.pageTurnOption != currentTurnOption) {
          toggleAutoPageTurn(menu.pageTurnOption);
        } else if (automaticPageTurnActive) {
          lastPageTurnTime = millis();
        }
        if (!result.isCancelled) {
          onReaderMenuConfirm(static_cast<EpubReaderMenuActivity::MenuAction>(menu.action));
        }
      });
}

// Runs on the render task, under its lock, right before every chapter build. The page turner's
// radio holds about 50 KB while it runs, and no heap figure taken before a build tells whether the
// build fits next to it (X3: with the radio up, 55 KB free and a 47 KB block, a 6 KB chapter ran
// out of memory). So the radio stops for every build and starts again once the chapter is built
// and its page is shown. A radio that did not stop within the module's 3 s, or a start still
// settling, usually lets go soon after: the build waits up to BUILD_ROOM_WAIT_MS more, then is
// refused rather than run next to it. The stop finishes on the main loop (the module's tick) and
// the start on its own task; neither needs the render lock this task holds.
bool EpubReaderActivity::makeRoomForChapterBuild() {
  bool asked = false;
  const auto roomMade = [this, &asked] {
    // The first ask stops the radio. A later one asks again only once a start that was still
    // settling has left the radio up.
    if (!radioReleasedForBuild.load() && (!asked || !bleturner::status().starting)) {
      radioReleasedForBuild = bleturner::beforeChapterBuild() != bleturner::BuildRelease::NotHeld;
    }
    asked = true;
    return chapterBuildMayRun(bleturner::status());
  };
  const auto nowMs = [] { return static_cast<uint32_t>(millis()); };
  const auto nap = [](const uint32_t ms) { delay(ms); };
  if (waitForBuildRoom(roomMade, nowMs, nap, BUILD_ROOM_WAIT_MS, BUILD_ROOM_STEP_MS)) return true;
  LOG_ERR("ERS", "Bluetooth radio still holds the heap after %u ms; chapter build refused",
          static_cast<unsigned>(BUILD_ROOM_WAIT_MS));
  return false;
}

bool EpubReaderActivity::buildTickHeapGate() {
  const size_t freeHeap = ESP.getFreeHeap();
  const size_t maxBlock = ESP.getMaxAllocHeap();
  buildHeapPaused = freeHeap < BACKGROUND_BUILD_MIN_FREE_HEAP || maxBlock < BACKGROUND_BUILD_MIN_MAX_ALLOC;
  return !buildHeapPaused;
}

void EpubReaderActivity::showReflowDot() {
  if (!renderer.hasFrameBuffer()) return;
  const int x = renderer.getScreenWidth() / 2, y = renderer.getScreenHeight() - 9;
  renderer.fillRoundedRect(x - 6, y - 6, 12, 12, 6, Color::White);
  renderer.fillRoundedRect(x - 4, y - 4, 8, 8, 4, Color::Black);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void EpubReaderActivity::showBuildPopup(GfxRenderer& renderer, int& pagesUntilFullRefresh) {
  if (!buildPopupPending || !renderer.hasFrameBuffer()) return;
  GUI.drawPopup(renderer, tr(STR_INDEXING));
  pagesUntilFullRefresh = 1;
  buildPopupPending = false;
}

// Debounced state of every button. Covers the frame between a raw release and its debounced
// release edge, which would otherwise run a build step before the page turn.
bool EpubReaderActivity::anyButtonPressed() const {
  using Button = MappedInputManager::Button;
  for (const Button button :
       {Button::Back, Button::Confirm, Button::Left, Button::Right, Button::Up, Button::Down, Button::Power}) {
    if (mappedInput.isPressed(button)) return true;
  }
  return false;
}

// The quick bar is about to be painted over the page. A background build step lends the framebuffer and hands it
// back white; the page redraw it queued would otherwise be taken over by the bar, which would then be painted over
// a blank buffer while the glass still shows the page (the bar looked see-through). Put the page back first.
void EpubReaderActivity::prepareForOverlay() {
  if (section && pageBufferStale && appliedOrientation == SETTINGS.orientation) requestUpdateAndWait();
}

void EpubReaderActivity::backgroundBuildTick() {
  RenderLock lock(RenderLock::Mode::Try);
  // Not under an open toolbar or panel: those repaint straight onto the page in the framebuffer.
  if (!lock.ownsLock() || overlay != Overlay::None || !backgroundBuildWanted()) return;
  // A button is down or a page turn is queued: the next loop frames act on it first.
  if (buttonContactClosed() || anyButtonPressed() || pendingManualTurn != 0 || !buildTickHeapGate()) return;
  // A build step can lend the framebuffer (image probes), which hands it back white while the
  // panel still shows the page; redraw so nothing is later painted over the blank buffer.
  const uint32_t loansBefore = renderer.frameBufferLoanCount();
  const bool built = section->buildSomeMore(BACKGROUND_BUILD_PAGES_PER_TICK, &buttonContactClosed);
  if (renderer.frameBufferLoanCount() != loansBefore) {
    pageBufferStale = true;
    requestUpdate();
  }
  if (!built) {
    LOG_ERR("ERS", "Background section build failed");
    backgroundBuildFailedSpine = currentSpineIndex;
    nextPageNumber = section->currentPage;
    section.reset();
    requestUpdate();
  } else if (section->isBuildComplete() && applyDeferredReposition()) {
    requestUpdate();
  }
}

void EpubReaderActivity::openDictionaryWordSelect() {
  if (SETTINGS.dictionaryName[0] == '\0') {
    // ElementX: with exactly one dictionary on the card there is nothing to choose; use it right away.
    std::vector<DictionaryEntry> found;
    DictionaryRegistry::discover(found);
    if (found.size() == 1) {
      strncpy(SETTINGS.dictionaryName, found[0].name.c_str(), sizeof(SETTINGS.dictionaryName) - 1);
      SETTINGS.dictionaryName[sizeof(SETTINGS.dictionaryName) - 1] = '\0';
      SETTINGS.saveToFile();
    }
  }
  if (SETTINGS.dictionaryName[0] == '\0') {
    showDictionaryMessage = true;
    dictionaryMessageTime = millis();
    requestUpdate();
    return;
  }
  startClipSelection(-1, -1, ClipSelectionActivity::Mode::Lookup);
}

void EpubReaderActivity::startClipSelection(const int initialX, const int initialY,
                                            const ClipSelectionActivity::Mode mode, const bool extendFromWord) {
  if (!section || !epub || section->currentPage < 0 || section->currentPage >= section->pageCount) return;

  const int pageNumber = section->currentPage;
  const uint16_t pageCount = section->pageCount;
  const uint16_t spineIndex = static_cast<uint16_t>(currentSpineIndex);
  std::vector<std::unique_ptr<Page>> pages;
  pages.reserve(CLIP_SELECTION_PAGE_WINDOW);
  for (int pageOffset = 0; pageOffset < CLIP_SELECTION_PAGE_WINDOW && pageNumber + pageOffset < pageCount;
       ++pageOffset) {
    auto page = section->loadPage(pageNumber + pageOffset);
    if (!page) break;
    if (pageOffset == 0 && initialX >= 0 && CLIPPINGS.hasClippings()) {
      RenderLock lock;
      const int clippingIndex = clippingAtPoint(*page, initialX, initialY);
      if (clippingIndex >= 0) {
        const bool removed = CLIPPINGS.removeClippingAt(static_cast<size_t>(clippingIndex));
        if (!removed) LOG_ERR("CLIP", "Failed to delete highlighted clipping %d", clippingIndex);
        clippingMessage = removed ? StrId::STR_CLIPPING_REMOVED : StrId::STR_CLIPPING_DELETE_FAILED;
        showClippingMessage = true;
        clippingMessageTime = millis();
        requestUpdate();
        return;
      }
    }
    pages.push_back(std::move(page));
  }
  if (pages.empty()) {
    LOG_ERR("CLIP", "Failed to load page %d for clipping selection", pageNumber);
    requestUpdate();
    return;
  }

  if (buildViewportWidth == 0 || buildViewportHeight == 0) {
    LOG_ERR("CLIP", "Cannot anchor clipping before the reader viewport is initialized");
    requestUpdate();
    return;
  }
  const uint32_t layoutSignature =
      readerRenderSpecSignature(SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight));

  int marginTop, marginRight, marginBottom, marginLeft;
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
  marginTop = rs::kTextTop;
  marginLeft = rs::sideMarginPx(SETTINGS.screenMargin);

  std::string chapterTitle;
  const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (tocIndex >= 0) chapterTitle = epub->getTocItem(tocIndex).title;
  std::string bookTitle = epub->getTitle();
  std::string author = epub->getAuthor();

  auto activity = makeUniqueNoThrow<ClipSelectionActivity>(renderer, mappedInput, std::move(pages), marginLeft,
                                                           marginTop, initialX, initialY, mode);
  if (activity && extendFromWord) activity->setExtendFromWord();
  if (!activity) {
    LOG_ERR("CLIP", "Failed to allocate clipping selection activity");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(activity), [this, initialX, initialY, spineIndex, pageNumber, pageCount, layoutSignature,
                                               bookTitle = std::move(bookTitle), author = std::move(author),
                                               chapterTitle = std::move(chapterTitle)](const ActivityResult& result) {
    // Returning from word/clip selection restarts the auto-turn interval:
    // the loop was suspended while the child was up, and the selection may
    // have moved the page.
    lastPageTurnTime = millis();
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    const auto& clipping = std::get<ClippingResult>(result.data);
    const uint16_t startPage = static_cast<uint16_t>(pageNumber + clipping.startPageOffset);
    const uint16_t endPage = static_cast<uint16_t>(pageNumber + clipping.endPageOffset);
    if (section && currentSpineIndex == spineIndex && endPage < section->pageCount) {
      section->currentPage = endPage;
      currentPageVisibleOffset = section->getVisibleTextOffsetForPage(endPage);
    }
    if (clipping.action == ClippingResult::Action::Bookmark) {
      addBookmark();
      showBookmarkMessage = true;
      bookmarkMessageTime = millis();
      requestUpdate();
      return;
    }
    if (clipping.action == ClippingResult::Action::Lookup) {
      auto page = section ? section->loadPage(section->currentPage) : nullptr;
      if (!page) {
        LOG_ERR("CLIP", "Failed to load lookup page");
        requestUpdate();
        return;
      }
      int top, right, bottom, left;
      renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
      // Book context for the vocabulary history. Only built when recording
      // is on: the series comes from the EPUB sync metadata, and loading it
      // opens the EPUB ZIP and parses the OPF, which would stall every
      // lookup otherwise.
      VocabularyContext vocabulary;
      if (SETTINGS.vocabularyHistoryEnabled) {
        vocabulary.title = bookTitle;
        vocabulary.author = author;
        vocabulary.chapter = chapterTitle;
        vocabulary.page = startPage + 1;
        vocabulary.spine = spineIndex;
        vocabulary.startOffset = clipping.startOffset;
        if (epub) {
          if (cachedSyncMetadataPath != epub->getPath()) {
            cachedSyncMetadata.reset();
            Epub::SyncMetadata metadata;
            if (epub->loadSyncMetadata(metadata)) cachedSyncMetadata = std::move(metadata);
            cachedSyncMetadataPath = epub->getPath();
          }
          if (cachedSyncMetadata) {
            vocabulary.series = cachedSyncMetadata->series;
            vocabulary.seriesIndex = cachedSyncMetadata->seriesIndex;
          }
        }
      }
      auto lookup = makeUniqueNoThrow<DictionaryWordSelectActivity>(
          renderer, mappedInput, std::move(page), rs::sideMarginPx(SETTINGS.screenMargin), rs::kTextTop,
          clipping.text, std::move(vocabulary));
      if (!lookup) {
        LOG_ERR("CLIP", "OOM: dictionary lookup activity");
        requestUpdate();
        return;
      }
      lookup->setAnchor(clipping.anchorTop, clipping.anchorBottom);
      startActivityForResult(std::move(lookup), [this, clipping, spineIndex, pageNumber, pageCount, layoutSignature,
                                                 bookTitle, author, chapterTitle, initialX, initialY](const ActivityResult& result) {
        // Returning from the dictionary restarts the auto-turn interval:
        // the loop was suspended while the definition was on screen.
        lastPageTurnTime = millis();
        if (const auto* dr = std::get_if<DictionaryResult>(&result.data); dr && dr->copyRequested) {
          const bool ok = Storage.writeFile("/Clipboard.txt", String(clipping.text.c_str()));
          clippingMessage = ok ? StrId::STR_COPIED : StrId::STR_COPY_FAILED;
          showClippingMessage = true;
          clippingMessageTime = millis();
          requestUpdate();
          return;
        }
        if (const auto* dr = std::get_if<DictionaryResult>(&result.data); dr && dr->extendRequested) {
          startClipSelection(initialX, initialY, ClipSelectionActivity::Mode::Clip, /*extendFromWord=*/true);
          return;
        }
        if (const auto* dictResult = std::get_if<DictionaryResult>(&result.data);
            dictResult && dictResult->highlightRequested) {
          // ElementX: the definition popup asked to highlight the passage
          // this lookup came from. Same highlight as the Clip branch
          // below; the selection is captured by value because this
          // lambda outlives the ClipSelection result handler.
          const uint16_t startPage = static_cast<uint16_t>(pageNumber + clipping.startPageOffset);
          const uint16_t endPage = static_cast<uint16_t>(pageNumber + clipping.endPageOffset);
          if (section && currentSpineIndex == spineIndex && endPage < section->pageCount) {
            section->currentPage = endPage;
            currentPageVisibleOffset = section->getVisibleTextOffsetForPage(endPage);
          }
          const uint16_t paragraphIndex =
              section ? section->getParagraphIndexForPage(startPage).value_or(UINT16_MAX) : UINT16_MAX;
          const auto addResult =
              CLIPPINGS.addClipping(spineIndex, startPage, endPage, pageCount, clipping.startWordIndex,
                                    clipping.endWordIndex, clipping.wordCount, chapterTitle.c_str(), paragraphIndex,
                                    clipping.text, layoutSignature, clipping.startOffset, clipping.endOffset);
          bool exported = false;
          if (addResult == ClippingStore::AddResult::Added) {
            exported = ClippingsManager::saveClipping(bookTitle, author, chapterTitle, startPage + 1, clipping.text);
          }
          clippingMessage = addResult == ClippingStore::AddResult::LimitReached ? StrId::STR_CLIPPING_LIMIT_REACHED
                            : exported                                          ? StrId::STR_CLIPPING_SAVED
                            : addResult == ClippingStore::AddResult::Added      ? StrId::STR_CLIPPING_EXPORT_FAILED
                                                                                : StrId::STR_CLIPPING_FAILED;
          showClippingMessage = true;
          clippingMessageTime = millis();
          requestUpdate();
          return;
        }
        if (!result.isCancelled && !mappedInput.hasTouch()) openDictionaryWordSelect();
      });
      return;
    }
    const uint16_t paragraphIndex =
        section ? section->getParagraphIndexForPage(startPage).value_or(UINT16_MAX) : UINT16_MAX;
    const auto addResult = CLIPPINGS.addClipping(
        spineIndex, startPage, endPage, pageCount, clipping.startWordIndex, clipping.endWordIndex, clipping.wordCount,
        chapterTitle.c_str(), paragraphIndex, clipping.text, layoutSignature, clipping.startOffset, clipping.endOffset);
    bool exported = false;
    if (addResult == ClippingStore::AddResult::Added) {
      exported = ClippingsManager::saveClipping(bookTitle, author, chapterTitle, startPage + 1, clipping.text);
    }
    clippingMessage = addResult == ClippingStore::AddResult::LimitReached ? StrId::STR_CLIPPING_LIMIT_REACHED
                      : exported                                          ? StrId::STR_CLIPPING_SAVED
                      : addResult == ClippingStore::AddResult::Added      ? StrId::STR_CLIPPING_EXPORT_FAILED
                                                                          : StrId::STR_CLIPPING_FAILED;
    showClippingMessage = true;
    clippingMessageTime = millis();
    requestUpdate();
  });
}

void EpubReaderActivity::openFootnoteSelect(const bool reopenMenuOnCancel) {
  if (!section || currentPageFootnotes.empty()) return;
  if (currentPageFootnotes.size() == 1) {
    navigateToHref(currentPageFootnotes[0].href, true);
    return;
  }

  auto page = section->loadPage(section->currentPage);
  if (!page) return;

  int orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft;
  renderer.getOrientedViewableTRBL(&orientedMarginTop, &orientedMarginRight, &orientedMarginBottom,
                                   &orientedMarginLeft);
  orientedMarginTop = rs::kTextTop;
  orientedMarginLeft = rs::sideMarginPx(SETTINGS.screenMargin);
  auto selector = makeUniqueNoThrow<EpubReaderFootnoteSelectActivity>(renderer, mappedInput, std::move(page),
                                                                      orientedMarginLeft, orientedMarginTop);
  if (!selector) {
    LOG_ERR("ERA", "OOM: EpubReaderFootnoteSelectActivity");
    return;
  }
  startActivityForResult(std::move(selector), [this, reopenMenuOnCancel](const ActivityResult& result) {
    if (result.isCancelled) {
      if (reopenMenuOnCancel) {
        openReaderMenu();
      } else {
        requestUpdate();
      }
      return;
    }
    const auto& footnoteResult = std::get<FootnoteResult>(result.data);
    navigateToHref(footnoteResult.href, true);
    requestUpdate();
  });
}

void EpubReaderActivity::openClippings() {
  if (!CLIPPINGS.hasClippings()) {
    requestUpdate();
    return;
  }
  auto list = makeUniqueNoThrow<EpubReaderClippingListActivity>(renderer, mappedInput);
  if (!list) {
    LOG_ERR("CLIP", "OOM: clipping list");
    return;
  }
  startActivityForResult(std::move(list), [this](const ActivityResult& result) {
    // Returning from the clippings list restarts the auto-turn interval:
    // the loop was suspended while the list was on screen.
    lastPageTurnTime = millis();
    if (!result.isCancelled) {
      if (const auto* progress = std::get_if<ProgressChangeResult>(&result.data)) {
        applyProgressChange(*progress);
        return;
      }
    }
    requestUpdate();
  });
}

void EpubReaderActivity::loop() {
  if (loadFailurePopup.isActive()) {
    loadFailurePopup.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  if (!epub) {
    finish();
    return;
  }

  rememberBookOnceRendered();

  // The radio stopped for a chapter build: once the render task has let go of the lock, that page
  // is on screen; once the build tick below has finished the chapter, no parser is left alive and
  // the radio may start again.
  if (radioReleasedForBuild.load()) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock() && !(section && section->isBuilding())) {
      radioReleasedForBuild = false;
      bleturner::afterPaint();
    }
  }

  // The remote linked, or failed to, after the status bar showed its note: paint the page again.
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock() && linkNoteTitle.repaint(bleturner::linkNote())) requestUpdate();
  }

  // Someone else turned the screen while this reader was stacked (the control
  // center's orientation tile). Reflow before the next render, or the page
  // would be drawn with a layout built for the previous frame size.
  if (appliedOrientation != SETTINGS.orientation) {
    applyOrientation(SETTINGS.orientation);
    requestUpdate();
    return;
  }

  constexpr unsigned long IDLE_PREWARM_DEBOUNCE_MS = 400;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock() && section && !section->isBuilding() && renderer.hasFrameBuffer() &&
        lastRenderCompleteMs != 0 && millis() - lastRenderCompleteMs > IDLE_PREWARM_DEBOUNCE_MS &&
        ESP.getFreeHeap() > RENDER_MIN_FREE_HEAP && ESP.getMaxAllocHeap() > BACKGROUND_BUILD_MIN_MAX_ALLOC &&
        (idlePrewarmSpine != currentSpineIndex || idlePrewarmPage != section->currentPage)) {
      idlePrewarmSpine = currentSpineIndex;
      idlePrewarmPage = section->currentPage;
      const int nextPage = section->currentPage + 1;
      if (nextPage < static_cast<int>(section->pageCount)) {
        if (const auto p = section->loadPage(nextPage)) {
          if (auto* fcm = renderer.getFontCacheManager()) {
            const auto t0 = millis();
            auto scope = fcm->createPrewarmScope();
            p->render(renderer, SETTINGS.getReaderFontId(), 0, 0);
            scope.endScanAndPrewarm();
            LOG_DBG("ERS", "Idle prewarm: page %d in %lums", nextPage, millis() - t0);
          }
        }
      }
    }
  }

  {
    RenderLock lock(RenderLock::Mode::Try);
    // Never next to the radio: once the reader reaches the watermark, the build starts in
    // renderBook(), which stops the radio first.
    if (lock.ownsLock() && section && !section->isBuilding() && section->isPartial() && buildViewportWidth > 0 &&
        !partialRebuildStartFailed && !bleturner::holdsHeap() &&
        section->currentPage + PARTIAL_REBUILD_START_MARGIN >= static_cast<int>(section->pageCount)) {
      const ReaderRenderSpec buildSpec = SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight);
      if (!section->startBuild(buildSpec)) {
        partialRebuildStartFailed = true;
        LOG_ERR("ERS", "Failed to start deferred partial extension build");
      } else {
        LOG_DBG("ERS", "Reader near partial watermark (%d/%d), resuming extension build", section->currentPage,
                section->pageCount);
      }
    }
  }

  const bool atEndOfBook = currentSpineIndex > 0 && currentSpineIndex >= epub->getSpineItemsCount();
  clearEndOfBookOptionsIfNeeded();

  if (SETTINGS.removeReadBooksFromRecents) {
    if (atEndOfBook && !recentsEntryRemoved) {
      recentsEntryRemoved = RECENT_BOOKS.removeByPath(epub->getPath());
    } else if (!atEndOfBook && recentsEntryRemoved) {
      RECENT_BOOKS.addBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), epub->getThumbBmpPath());
      recentsEntryRemoved = false;
    }
  }

  if (atEndOfBook) {
    pendingReadFolderMove = SETTINGS.moveFinishedToReadFolder && !isInReadFolder(epub->getPath());
  } else {
    pendingReadFolderMove = false;
  }

  // Pinch / edge drags run before the tap + swipe classifiers so a recognized gesture never also turns the page.
  if (overlay == Overlay::None && handleReaderGestures()) {
    // A pinch / edge drag is not a pause in reading: hold the auto-turn interval so it cannot fire on the lift.
    lastPageTurnTime = millis();
    return;
  }

  const auto touch =
      ReaderUtils::detectTouchPageTurn(renderer, mappedInput, ReaderUtils::isRtlBookLanguage(epub->getLanguage()));

  if (showBookmarkMessage && (millis() - bookmarkMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showBookmarkMessage = false;
    requestUpdate();
  }

  if (showTouchMessage && (millis() - touchMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showTouchMessage = false;
    requestUpdate();
  }

  if (showDictionaryMessage && (millis() - dictionaryMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showDictionaryMessage = false;
    requestUpdate();
  }

  if (showFontDamagedMessage && (millis() - fontDamagedMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showFontDamagedMessage = false;
    requestUpdate();
  }

  // The toolbar reader menu owns all input while shown, ahead of the automatic page turn
  // below: the More panel's rate popup switches automatic turning on and leaves the panel
  // open, so the timer must neither flip the page under it nor eat the panel's next
  // Confirm/Back release.
  if (overlay != Overlay::None) {
    // ElementX: the mapped touch toggle still fires while the toolbar/More
    // panel is up; other mapped actions are dropped while the panel is open
    // (each merged action lives for a single frame, so it cannot wait for
    // the panel to close). The merged action is a single frame, so check it
    // here or the press is lost.
    if (ReaderUtils::mergedButtonAction(mappedInput) == HomeButtonAction::ToggleTouch && handleButtonMapAction()) {
      return;
    }
    if (usesToolbarMenu()) {
      // Hold the interval at zero elapsed so closing the panel starts a fresh one.
      lastPageTurnTime = millis();
      handleOverlayInput();
      return;
    }
    // The style was switched off while an overlay was up (Settings reached via
    // the More panel); fall back to the clean page.
    overlay = Overlay::None;
    discardOverlayPage();
    requestUpdate();
    return;
  }

  int selectionX = 0;
  int selectionY = 0;
  if (!atEndOfBook && SETTINGS.isReaderTouchEnabled() && mappedInput.wasScreenLongPress(selectionX, selectionY)) {
    automaticPageTurnActive = false;
    pendingManualTurn = 0;
    startClipSelection(selectionX, selectionY);
    return;
  }

  // The edge light drag (brightness / warmth) runs once, in handleReaderGestures().
  // ReaderMenu is intentionally absent: opening the reader menu pauses the
  // turn instead of stopping it (the second switch below opens the menu on
  // this same tick; the classic menu restarts the interval on close and the
  // toolbar holds it while it is up). The other actions navigate away or
  // change the content, so they still stop the turn outright.
  // The merged action is a single frame: capture it once so the auto-turn
  // block below can skip this tick for ReaderMenu -- otherwise the turn
  // could consume the tick (page turn, render lock, no section) and the
  // menu would never open.
  const HomeButtonAction mergedAction = ReaderUtils::mergedButtonAction(mappedInput);
  switch (mergedAction) {
    case HomeButtonAction::Bookmark:
    case HomeButtonAction::Sync:
    case HomeButtonAction::Dictionary:
    case HomeButtonAction::Footnotes:
    case HomeButtonAction::CreateClipping:
    case HomeButtonAction::FontSizeUp:
    case HomeButtonAction::FontSizeDown:
    case HomeButtonAction::SkipChapter:
      automaticPageTurnActive = false;
      break;
    default:
      break;
  }

  if (automaticPageTurnActive && mergedAction == HomeButtonAction::ToggleTouch) {
    // Hold the interval like the ReaderMenu does, so a toggle fired just
    // before the interval elapsed does not turn the page on the next tick.
    lastPageTurnTime = millis();
  }

  if (automaticPageTurnActive && mergedAction != HomeButtonAction::ReaderMenu &&
      mergedAction != HomeButtonAction::ToggleTouch) {
    const bool touchOpensMenu = ReaderUtils::isTouchMenuGesture(renderer, mappedInput);
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      // Back leaves the reader: a hard stop, not a pause.
      automaticPageTurnActive = false;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || touchOpensMenu) {
      // The reader menu opens below on this tick (Confirm release / centre
      // tap): hold the interval so no page turns under the opening gesture
      // and let the menu pause the turn -- the toolbar holds the interval
      // while it is up, the classic menu restarts it when it closes. The
      // menu-open code below vibrates for a touch menu gesture, so this
      // branch must not vibrate as well.
      lastPageTurnTime = millis();
    } else {
      if (!section) {
        requestUpdate();
        return;
      }

      if (RenderLock::peek()) {
        lastPageTurnTime = millis();
        return;
      }

      const unsigned long elapsed = millis() - lastPageTurnTime;
      if (elapsed >= pageTurnDuration) {
        // The loop was suspended for more than a whole interval (a menu
        // child, the dictionary, a section build): restart the interval
        // instead of turning the page the instant the reader comes back.
        if (elapsed >= 2 * pageTurnDuration) {
          lastPageTurnTime = millis();
        } else {
          const bool succeeded = pageTurn(true);
          notePageTurn(true, succeeded);
          requestUpdate();
          return;
        }
      }
    }
  }

  if (showClippingMessage && (millis() - clippingMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showClippingMessage = false;
    requestUpdate();
  }

  // While the end-of-book suggestion menu is up it owns Confirm/Back/navigation, so it
  // gets this tick's input first and the long-press shortcuts below stay inert behind it
  // -- a hold there must not drop a bookmark onto the suggestion screen or paint the
  // dictionary word picker over it. Anything the menu does not handle (long-press Back to
  // the file browser, say) still falls through to the regular handlers.
  if (handleEndOfBookMenu()) {
    return;
  }
  const bool endOfBookMenuOpen = endOfBookMenuActive();

  // ElementX button map: font-size and chapter-skip actions from the home
  // key, the L+R chord, or the side buttons. Handled before the confirm and
  // menu switches so a hold never also turns a page.
  if (handleButtonMapAction()) {
    return;
  }

  const unsigned long confirmHoldMs = confirmLongPressThreshold();
  // wasLongPressed() suppresses the release that follows it, so leave it unpolled while
  // the end-of-book menu owns Confirm -- otherwise the menu never sees that release.
  const bool confirmLongPressed = !endOfBookMenuOpen && confirmHoldMs != 0 &&
                                  mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, confirmHoldMs);
  const bool confirmReleased = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  if (confirmLongPressed) {
    switch (SETTINGS.longPressMenuFunction) {
      case CrossPointSettings::LP_MENU_BOOKMARK:
        addBookmark();
        showBookmarkMessage = true;
        bookmarkMessageTime = millis();
        requestUpdate();
        break;
      case CrossPointSettings::LP_MENU_KOSYNC:
        if (launchKOReaderSync()) {
          return;
        }
        break;
      case CrossPointSettings::LP_MENU_DICTIONARY:
        openDictionaryWordSelect();
        return;
      case CrossPointSettings::LP_MENU_CREATE_CLIPPING:
        startClipSelection();
        return;
      case CrossPointSettings::LP_MENU_FOOTNOTES:
        if (footnoteDepth > 0) {
          restoreSavedPosition();
        } else {
          openFootnoteSelect(false);
        }
        return;
      case CrossPointSettings::LP_MENU_READER_MENU:
        // Full classic list menu (bookmarks list, go to %, clippings, sync, ...): the physical-key route to the
        // items the ElementX tap menu does not carry.
        openReaderMenuList();
        return;
      case CrossPointSettings::LP_MENU_DISABLED:
      default:
        break;
    }
  }

  if (!endOfBookMenuOpen) {
    switch (ReaderUtils::mergedButtonAction(mappedInput)) {
      case HomeButtonAction::Bookmark:
        if (!showBookmarkMessage) {
          addBookmark();
          showBookmarkMessage = true;
          bookmarkMessageTime = millis();
          requestUpdate();
        }
        return;
      case HomeButtonAction::Sync:
        launchKOReaderSync();
        return;
      case HomeButtonAction::Dictionary:
        if (!showDictionaryMessage) openDictionaryWordSelect();
        return;
      case HomeButtonAction::CreateClipping:
        startClipSelection();
        return;
      case HomeButtonAction::ReaderMenu:
        if (usesToolbarMenu() && section)
          openOverlay(Overlay::Menu);
        else
          openReaderMenu();
        return;
      case HomeButtonAction::Back:
        // A mapped Back action (home-key tap, chord, or side button) behaves
        // like a short Back press: footnote first, then home / file browser.
        // handleBackNavigation() below would do the same from the Button::Back
        // wiring, but this switch runs first and must not fall through to it.
        if (footnoteDepth > 0) {
          restoreSavedPosition();
        } else if (SETTINGS.backShortToFileBrowser) {
          activityManager.goToFileBrowser(bookPath.c_str());
        } else {
          onGoHome();
        }
        return;
      default:
        break;
    }
  }

  // Link taps take priority over the reader-menu and page-turn zones.
  if (!atEndOfBook && !currentPageLinks.empty() && SETTINGS.isReaderTouchEnabled() && mappedInput.hasTouch()) {
    int touchX = 0;
    int touchY = 0;
    if (mappedInput.wasScreenTapped(touchX, touchY)) {
      const auto* link = gesture::classifyTap(renderer.getScreenWidth(), renderer.getScreenHeight(), touchX, touchY) ==
                                 gesture::Zone::CornerBookmark
                             ? nullptr  // the bookmark corner outranks links
                             : EpubReaderUtils::linkAtPoint(currentPageLinks, touchX, touchY, currentPageLinkMarginLeft,
                                                            currentPageLinkMarginTop);
      if (link) {
        // A tap in the centre menu zone is also the menu gesture: the turn
        // used to stop on it (and the tap was swallowed), so keep the stop
        // even though the tap now navigates.
        if (ReaderUtils::isTouchMenuGesture(renderer, mappedInput)) automaticPageTurnActive = false;
        navigateToHref(link->href, true);
        haptic_feedback::touchAction();
        return;
      }
    }
  }

  // Bookmark corner (top right) and the bottom swipe-up (opens the Fonte sheet).
  if (usesToolbarMenu() && section && SETTINGS.touchReaderControls && mappedInput.hasTouch()) {
    int cx = 0, cy = 0;
    if (mappedInput.wasScreenTapped(cx, cy)) {
      const int w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
      const gesture::Zone zone = gesture::classifyTap(w, h, cx, cy);
      if (zone == gesture::Zone::CornerBookmark) {
        haptic_feedback::touchAction();
        addBookmark();
        return;
      }
    }
    // Text sheet: vertical swipe up from the bottom band (taps down there are plain page turns now).
    if (mappedInput.wasBottomSheetSwipe()) {
      haptic_feedback::touchAction();
      pendingManualTurn = 0;
      openOverlay(Overlay::Text);
      return;
    }
  }
  const bool touchMenu = ReaderUtils::isTouchMenuGesture(renderer, mappedInput);
  if (confirmReleased || touchMenu) {
    if (touchMenu) haptic_feedback::touchAction();
    // Toolbar style: the page is on screen and in the framebuffer, so paint the
    // toolbar over it (one refresh) instead of pushing a full-screen menu.
    if (usesToolbarMenu() && section) {
      pendingManualTurn = 0;
      openOverlay(Overlay::Menu);
    } else {
      openReaderMenu();
    }
    return;  // no build step before the menu shows
  }

  if (footnoteDepth > 0 && mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::GO_BACK_OR_HOME_MS) {
    restoreSavedPosition();
    return;
  }

  if (handleBackNavigation()) {
    return;
  }

  if (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING &&
      mappedInput.wasReleased(MappedInputManager::Button::Power) &&
      !mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    startClipSelection();
    return;
  }

  if ((!endOfBookMenuOpen && ReaderUtils::mergedButtonAction(mappedInput) == HomeButtonAction::Footnotes) ||
      (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FOOTNOTES &&
       mappedInput.wasReleased(MappedInputManager::Button::Power) &&
       !mappedInput.wasReleased(MappedInputManager::Button::Down))) {
    if (footnoteDepth > 0) {
      restoreSavedPosition();
    } else {
      openFootnoteSelect(false);
    }
    return;
  }

  constexpr unsigned long kMinManualTurnGapMs = 200;
  const bool turnGuardActive = RenderLock::peek() || (millis() - lastPageTurnTime) < kMinManualTurnGapMs;
  if (pendingManualTurn != 0 && !turnGuardActive) {
    if (!section) {
      pendingManualTurn = 0;
      return;
    }
    const bool forward = pendingManualTurn > 0;
    pendingManualTurn = 0;
    const bool succeeded = pageTurn(forward);
    notePageTurn(forward, succeeded);
    if (succeeded && pendingManualTurnTouch) haptic_feedback::touchAction();
    pendingManualTurnTouch = false;
    requestUpdate();
    return;
  }

  auto [prevTriggered, nextTriggered, fromTilt] =
      ReaderUtils::detectPageTurn(mappedInput, !SETTINGS.sideButtonMapActive());
  prevTriggered = prevTriggered || touch.prev;
  nextTriggered = nextTriggered || touch.next;
  if (!prevTriggered && !nextTriggered) {
    // Nothing to act on in this frame: build more of the chapter.
    backgroundBuildTick();
    return;
  }

  if (handleEndOfBookPageTurn(prevTriggered, nextTriggered)) {
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Power) &&
      mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    return;
  }

  const unsigned long heldMs = (touch.prev || touch.next) ? touch.heldMs : mappedInput.getHeldTime();
  const bool longPress = !fromTilt && heldMs >= ReaderUtils::SKIP_HOLD_MS;
  // With the ElementX map active the hold actions come from
  // handleButtonMapAction() above; these legacy branches only run when the
  // map is off (every map entry at Ignore).
  if (longPress && !SETTINGS.sideButtonMapActive() && SETTINGS.longPressButtonBehavior == SETTINGS.CHAPTER_SKIP) {
    const bool succeeded = skipPages(nextTriggered ? 1 : -1);
    notePageTurn(false, succeeded);
    if (succeeded && (touch.prev || touch.next)) haptic_feedback::touchAction(true);
    requestUpdate();
    return;
  }

  if (longPress && !SETTINGS.sideButtonMapActive() && SETTINGS.longPressButtonBehavior == SETTINGS.ORIENTATION_CHANGE) {
    const uint8_t newOrientation =
        nextTriggered ? (SETTINGS.orientation - 1 + SETTINGS.ORIENTATION_COUNT) % SETTINGS.ORIENTATION_COUNT
                      : (SETTINGS.orientation + 1) % SETTINGS.ORIENTATION_COUNT;
    applyOrientation(newOrientation);
    if (touch.prev || touch.next) haptic_feedback::touchAction(true);
    requestUpdate();
    return;
  }

  if (!section) {
    requestUpdate();
    return;
  }

  if (turnGuardActive) {
    pendingManualTurn = prevTriggered ? -1 : 1;
    pendingManualTurnTouch = touch.prev || touch.next;
    return;
  }

  const bool succeeded = pageTurn(!prevTriggered);
  notePageTurn(!prevTriggered, succeeded);
  if (succeeded && (touch.prev || touch.next)) haptic_feedback::touchAction();
  requestUpdate();
}

void EpubReaderActivity::jumpToPercent(int percent) {
  if (!epub) return;
  const size_t bookSize = epub->getBookSize();
  if (bookSize == 0) return;

  percent = clampPercent(percent);

  size_t targetSize =
      (bookSize / 100) * static_cast<size_t>(percent) + (bookSize % 100) * static_cast<size_t>(percent) / 100;
  if (percent >= 100) targetSize = bookSize - 1;

  const int spineCount = epub->getSpineItemsCount();
  if (spineCount == 0) return;

  int targetSpineIndex = spineCount - 1;
  size_t prevCumulative = 0;

  const int found = epub->getSpineIndexForSize(targetSize);
  if (found >= 0) {
    targetSpineIndex = found;
    prevCumulative = (found > 0) ? epub->getCumulativeSpineItemSize(found - 1) : 0;
  }

  const size_t cumulative = epub->getCumulativeSpineItemSize(targetSpineIndex);
  const size_t spineSize = (cumulative > prevCumulative) ? (cumulative - prevCumulative) : 0;
  pendingSpineProgress =
      (spineSize == 0) ? 0.0f : static_cast<float>(targetSize - prevCumulative) / static_cast<float>(spineSize);
  pendingSpineProgress = std::clamp(pendingSpineProgress, 0.0f, 1.0f);

  {
    RenderLock lock;
    clearDeferredReposition();
    currentSpineIndex = targetSpineIndex;
    nextPageNumber = 0;
    pendingPercentJump = true;
    section.reset();
  }
  // Restart the auto-turn interval after the jump.
  lastPageTurnTime = millis();
  requestUpdate();
}

void EpubReaderActivity::applyProgressChange(const ProgressChangeResult& sync) {
  if (sync.hasVisibleTextOffset && sync.spineIndex >= 0 && sync.spineIndex < epub->getSpineItemsCount()) {
    RenderLock lock;
    clearDeferredReposition();
    const auto page = section && currentSpineIndex == sync.spineIndex
                          ? section->getPageForVisibleTextOffset(sync.visibleTextOffset)
                          : std::nullopt;
    if (page) {
      section->currentPage = *page;
    } else {
      currentSpineIndex = sync.spineIndex;
      pendingOffsetJump = sync.visibleTextOffset;
      nextPageNumber = std::max(0, sync.page);
      section.reset();
    }
    // Restart the auto-turn interval after the jump.
    lastPageTurnTime = millis();
    requestUpdate();
    return;
  }

  int targetSpineIndex = sync.spineIndex;
  int targetPage = sync.page;
  const int activeTotalPages = section ? section->estimatedTotalPages() : 0;
  const bool cachedPageMatchesActiveSection = section && sync.totalPages > 0 && currentSpineIndex == sync.spineIndex &&
                                              sync.page >= 0 && sync.page < sync.totalPages &&
                                              activeTotalPages == sync.totalPages;

  if (!cachedPageMatchesActiveSection && sync.hasSavedProgress) {
    const int totalPages = section ? section->estimatedTotalPages() : cachedChapterTotalPageCount;
    CrossPointPosition fallback =
        ProgressMapper::toCrossPoint(epub, {sync.xpath, sync.percentage}, renderer, currentSpineIndex, totalPages);
    targetSpineIndex = fallback.spineIndex;
    targetPage = fallback.pageNumber;
  }

  RenderLock lock;
  clearDeferredReposition();

  if (currentSpineIndex != targetSpineIndex) {
    currentSpineIndex = targetSpineIndex;
    nextPageNumber = targetPage;
    section.reset();
  } else if (section && section->currentPage != targetPage) {
    const int clampedTargetPage = std::max(0, targetPage);
    section->currentPage = clampedTargetPage;
  } else if (!section) {
    nextPageNumber = targetPage;
  }
  // Restart the auto-turn interval after the jump.
  lastPageTurnTime = millis();
  requestUpdate();
}

int EpubReaderActivity::currentTocIndex() const {
  if (!epub) return 0;
  if (section) return std::max(0, section->getTocIndexForPage(section->currentPage));
  // Child screens may have released the section; its saved anchor map remains readable.
  Section cachedSection(epub, currentSpineIndex, renderer);
  return std::max(0, cachedSection.getTocIndexForPage(nextPageNumber));
}

void EpubReaderActivity::onReaderMenuConfirm(EpubReaderMenuActivity::MenuAction action) {
  auto progressChangeResultHandler = [this](const ActivityResult& result) {
    loadCachedBookmarks();
    if (result.isCancelled) {
      openReaderMenu();
    } else {
      const auto& sync = std::get<ProgressChangeResult>(result.data);

      applyProgressChange(sync);
    }
  };

  switch (action) {
    case EpubReaderMenuActivity::MenuAction::SELECT_CHAPTER: {
      int tocIndex;
      // Release the section while the chapter list is up (mirrors the
      // TEXT_SETTINGS path): picking a chapter resets it anyway, and its
      // tens-of-KB footprint is the difference between the chapter list
      // holding its CJK glyph arena (RAM-only repaints) and re-reading
      // glyphs from SD on every row step. Cancel restores via the same
      // cached-position rebuild TEXT_SETTINGS uses.
      {
        RenderLock lock;
        tocIndex = currentTocIndex();
        if (section) {
          rememberCurrentContentOffset();
          cachedSpineIndex = currentSpineIndex;
          cachedChapterTotalPageCount = section->pageCount;
          nextPageNumber = section->currentPage;
        }
        section.reset();
      }
      startActivityForResult(
          std::make_unique<EpubReaderChapterSelectionActivity>(renderer, mappedInput, epub, tocIndex),
          [this](const ActivityResult& result) {
            if (result.isCancelled) {
              openReaderMenu();
              return;
            }
            const auto& chapterResult = std::get<ChapterResult>(result.data);
            RenderLock lock;
            clearDeferredReposition();
            currentSpineIndex = chapterResult.spineIndex;
            pendingAnchor = chapterResult.anchor;
            nextPageNumber = 0;
            section.reset();
            // Restart the auto-turn interval after the jump.
            lastPageTurnTime = millis();
            requestUpdate();
          });
      break;
    }
    case EpubReaderMenuActivity::MenuAction::FOOTNOTES: {
      openFootnoteSelect(true);
      break;
    }
    case EpubReaderMenuActivity::MenuAction::TEXT_SETTINGS: {
      startActivityForResult(std::make_unique<TextSettingsActivity>(renderer, mappedInput, &sdFontSystem.registry(),
                                                                    TextSettingsActivity::Tab::Family),
                             [this](const ActivityResult&) {
                               {
                                 RenderLock lock;
                                 if (section) {
                                   rememberCurrentContentOffset();
                                   cachedSpineIndex = currentSpineIndex;
                                   cachedChapterTotalPageCount = section->pageCount;
                                   nextPageNumber = section->currentPage;
                                 }
                                 section.reset();
                               }
                               openReaderMenu();
                             });
      break;
    }
    case EpubReaderMenuActivity::MenuAction::BLUETOOTH:
    case EpubReaderMenuActivity::MenuAction::NIGHT_MODE:
      // Handled in-place by EpubReaderMenuActivity so its On/Off value updates
      // without closing the menu.
      break;
    case EpubReaderMenuActivity::MenuAction::FRONTLIGHT:
      // Handled in-place by EpubReaderMenuActivity using the live frontlight HAL.
      break;
    case EpubReaderMenuActivity::MenuAction::GO_TO_PERCENT: {
      const int initialPercent = bookPercentFor(chapterPosition());
      startActivityForResult(
          std::make_unique<EpubReaderPercentSelectionActivity>(renderer, mappedInput, initialPercent),
          [this](const ActivityResult& result) {
            if (result.isCancelled) {
              openReaderMenu();
            } else {
              jumpToPercent(std::get<PercentResult>(result.data).percent);
            }
          });
      break;
    }
    case EpubReaderMenuActivity::MenuAction::DICTIONARY: {
      openDictionaryWordSelect();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::DISPLAY_QR: {
      if (section && section->currentPage >= 0 && section->currentPage < section->pageCount) {
        std::string fullText = section->getTextFromSectionFile();
        if (!fullText.empty()) {
          startActivityForResult(std::make_unique<QrDisplayActivity>(renderer, mappedInput, fullText),
                                 [this](const ActivityResult&) { openReaderMenu(); });
          break;
        }
      }
      requestUpdate();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::GO_HOME: {
      onGoHome();
      return;
    }
    case EpubReaderMenuActivity::MenuAction::DELETE_CACHE: {
      {
        RenderLock lock;
        if (epub && section) {
          uint16_t backupSpine = currentSpineIndex;
          uint16_t backupPage = section->currentPage;
          uint16_t backupPageCount = section->pageCount;
          section.reset();
          epub->clearCache();
          epub->setupCacheDir();
          if (!saveProgress(backupSpine, backupPage, backupPageCount)) {
            LOG_ERR("ERS", "Failed to save progress before cache clear");
          }
        }
      }
      onGoHome();
      return;
    }
    case EpubReaderMenuActivity::MenuAction::SCREENSHOT: {
      {
        RenderLock lock;
        pendingScreenshot = true;
      }
      requestUpdate();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::SYNC: {
      launchKOReaderSync();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::BOOKMARKS: {
      startActivityForResult(
          std::make_unique<EpubReaderBookmarksActivity>(renderer, mappedInput, epub, epub->getPath()),
          progressChangeResultHandler);
      break;
    }
    case EpubReaderMenuActivity::MenuAction::SAVE_CLIPPING: {
      startClipSelection();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::VIEW_CLIPPINGS: {
      openClippings();
      break;
    }
    case EpubReaderMenuActivity::MenuAction::TOGGLE_BOOKMARK: {
      addBookmark();
      break;
    }
  }
}

unsigned long EpubReaderActivity::confirmLongPressThreshold() const {
  // The setting is hidden on these boards, so a stale stored value must not act.
  if (BoardConfig::hasTouch()) return 0;
  switch (SETTINGS.longPressMenuFunction) {
    case CrossPointSettings::LP_MENU_BOOKMARK:
    case CrossPointSettings::LP_MENU_DICTIONARY:
    case CrossPointSettings::LP_MENU_CREATE_CLIPPING:
    case CrossPointSettings::LP_MENU_FOOTNOTES:
      return ReaderUtils::BOOKMARK_HOLD_MS;
    case CrossPointSettings::LP_MENU_KOSYNC:
      return KOREADER_STORE.hasCredentials() ? ReaderUtils::GO_HOME_MS : 0;
    case CrossPointSettings::LP_MENU_READER_MENU:
    case CrossPointSettings::LP_MENU_DISABLED:
    default:
      return 0;
  }
}

bool EpubReaderActivity::launchKOReaderSync() {
  flushReaderSession();

  // Without a KOReader server the sync activity only brings the device online
  // and drains that outbox; a failed join exits back to the reader with the
  // events still queued.
  if (!KOREADER_STORE.hasCredentials()) {
    activityManager.replaceActivity(std::make_unique<KOReaderSyncActivity>(
        renderer, mappedInput, epub->getPath(), getCurrentPosition(), SavedProgressPosition{}, "",
        /*pluginEventsOnly=*/true));
    return true;
  }

  RenderLock renderLock;

  const int currentPage = section ? section->currentPage : nextPageNumber;
  const int totalPages = section ? section->estimatedTotalPages() : cachedChapterTotalPageCount;

  CrossPointPosition localPos = getCurrentPosition();
  SavedProgressPosition localKoPos;
  const int tocIdx = epub->getTocIndexForSpineIndex(currentSpineIndex);
  std::string localChapterName = (tocIdx >= 0) ? epub->getTocItem(tocIdx).title : "";
  const std::string savedEpubPath = epub->getPath();

  if (!saveProgress(currentSpineIndex, currentPage, totalPages)) {
    LOG_ERR("KOSync", "Aborting sync because current progress could not be saved");
    pendingSyncSaveError = true;
    requestUpdate();
    return true;
  }

  LOG_DBG("KOSync", "Releasing epub for sync (heap before: %u)", (unsigned)ESP.getFreeHeap());
  {
    if (section) {
      nextPageNumber = section->currentPage;
    }
    discardOverlayPage();
    ImageBlock::releaseRenderCache();
    ImageBlock::setExtractor(nullptr, nullptr);
    section.reset();
    if (auto* fcm = renderer.getFontCacheManager()) {
      fcm->releaseSdFontCaches();
    }
    // No rendering may run while the chapter mapper borrows the framebuffer.
    {
      GfxRenderer::FrameBufferLoan loan(renderer);
      localKoPos = ProgressMapper::toSavedProgress(epub, localPos);
    }
    // The destructor can no longer save the back-stack once epub is gone.
    if (footnoteDepth > 0) saveLinkStack();
    epub.reset();
  }
  LOG_DBG("KOSync", "Epub released (heap after: %u)", (unsigned)ESP.getFreeHeap());

  activityManager.replaceActivity(std::make_unique<KOReaderSyncActivity>(
      renderer, mappedInput, savedEpubPath, localPos, std::move(localKoPos), std::move(localChapterName)));
  return true;
}

void EpubReaderActivity::applyInitialOrientation() {
  ReaderActivity::applyInitialOrientation();
  appliedOrientation = SETTINGS.orientation;
}

void EpubReaderActivity::applyOrientation(const uint8_t orientation) {
  // Also runs when SETTINGS already holds the new value but this layout was
  // built for the old one — that is what an external change looks like here.
  if (SETTINGS.orientation == orientation && appliedOrientation == orientation) {
    return;
  }

  RenderLock lock(*this);
  if (section) {
    rememberCurrentContentOffset();
    cachedSpineIndex = currentSpineIndex;
    cachedChapterTotalPageCount = section->pageCount;
    nextPageNumber = section->currentPage;
  }

  if (SETTINGS.orientation != orientation) {
    SETTINGS.orientation = orientation;
    SETTINGS.saveToFile();
  }
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
  appliedOrientation = orientation;
  section.reset();
}

void EpubReaderActivity::toggleAutoPageTurn(const uint8_t selectedPageTurnOption) {
  // Single writer of the stored rate: the classic menu and the More panel
  // both read it back, so the two menu styles can no longer disagree. Clamped
  // to a valid index -- the menu indexes its rate labels with this value.
  autoTurnOption = selectedPageTurnOption < std::size(PAGE_TURN_RATES) ? selectedPageTurnOption : 0;
  if (selectedPageTurnOption == 0 || selectedPageTurnOption >= std::size(PAGE_TURN_RATES)) {
    automaticPageTurnActive = false;
    return;
  }

  lastPageTurnTime = millis();
  pageTurnDuration = (1UL * 60 * 1000) / PAGE_TURN_RATES[selectedPageTurnOption];
  automaticPageTurnActive = true;

  const uint8_t statusBarHeight = UITheme::getInstance().getStatusBarHeight();
  if (statusBarHeight == 0 || statusBarHeight == UITheme::getInstance().getProgressBarHeight()) {
    RenderLock lock;
    if (section) {
      rememberCurrentContentOffset();
      cachedSpineIndex = currentSpineIndex;
      cachedChapterTotalPageCount = section->pageCount;
      nextPageNumber = section->currentPage;
    }
    section.reset();
  }
}

bool EpubReaderActivity::pageTurn(bool isForwardTurn) {
  if (!section) return false;
  // A "Bluetooth failed" note has been read: the page this turn paints shows the title again.
  bleturner::acknowledgeLinkNote();
  {
    RenderLock lock;
    clearDeferredReposition();
  }
  if (isForwardTurn) {
    if (section->currentPage < section->pageCount - 1 || section->isBuilding()) {
      section->currentPage++;
      lastPageTurnTime = millis();
      return true;
    } else if (currentSpineIndex + 1 < epub->getSpineItemsCount()) {
      RenderLock lock;
      nextPageNumber = 0;
      currentSpineIndex++;
      section.reset();
      lastPageTurnTime = millis();
      return true;
    } else {
      currentSpineIndex = epub->getSpineItemsCount();
      lastPageTurnTime = millis();
      return true;
    }
  } else {
    if (section->currentPage > 0) {
      section->currentPage--;
      lastPageTurnTime = millis();
      return true;
    } else if (currentSpineIndex > 0) {
      RenderLock lock;
      nextPageNumber = 0;
      pendingPageJump = std::numeric_limits<uint16_t>::max();
      currentSpineIndex--;
      section.reset();
      lastPageTurnTime = millis();
      return true;
    }
  }
  return false;
}

bool EpubReaderActivity::skipPages(int amount) {
  if (!section) return false;
  // A chapter skip restarts the auto-turn interval: the loop caller already
  // stops the turn, but a remote skip does not, so the jump must not be
  // followed by an immediate turn on return.
  lastPageTurnTime = millis();
  bleturner::acknowledgeLinkNote();
  if (amount > 0) {
    RenderLock lock;
    nextPageNumber = 0;
    currentSpineIndex++;
    section.reset();
    return true;
  } else {
    if (section->currentPage > 0) {
      section->currentPage = 0;
      return true;
    } else if (currentSpineIndex > 0) {
      RenderLock lock;
      nextPageNumber = 0;
      currentSpineIndex--;
      section.reset();
      return true;
    }
  }
  return false;
}

// Failed protected open: show the standard option dialog (wrapped message)
// instead of silently falling back to the previous screen. Exact error
// strings are set by openProtectedBook (ContentProtection.cpp).
bool EpubReaderActivity::handleLoadFailure() {
  if (loadProtectionError.empty()) return false;
  const std::string& perr = loadProtectionError;
  StrId msg = StrId::STR_DRM_PROTECTED_FILE;
  bool offerSync = false;
  if (perr == "access expired") {
    msg = StrId::STR_LOAN_EXPIRED;
  } else if (perr == "loan date unverified") {
    msg = StrId::STR_LOAN_TIME_UNVERIFIED;
    offerSync = true;
  }
  const char* options[2] = {I18N.get(offerSync ? StrId::STR_CLOCK_SYNC_NOW : StrId::STR_OK_BUTTON),
                            I18N.get(StrId::STR_OK_BUTTON)};
  loadFailurePopup.showMessage("", I18N.get(msg), options, offerSync ? 2 : 1, 0, [this, offerSync](const int index) {
    if (offerSync && index == 0) {
      beginLoanTimeSync();
      return;
    }
    finish();
  });
  requestUpdate();
  return true;  // stay alive; the popup's Back dismiss lands in loop()'s !epub finish
}

void EpubReaderActivity::beginLoanTimeSync() {
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    LOG_ERR("ERS", "OOM: Wi-Fi selection for loan time sync");
    finish();
    return;
  }
  startActivityForResult(std::move(wifi), [this](const ActivityResult& result) {
    if (result.isCancelled || WiFi.status() != WL_CONNECTED) {
      finish();
      return;
    }
    GUI.drawPopup(renderer, tr(STR_SYNCING_TIME));
    const bool synced = trustedtime::syncNow(5000);
    WiFi.disconnect(false);
    delay(30);
    if (!synced) {
      // Reopening would hit the same unverified-time refusal: offer a retry.
      const char* options[2] = {I18N.get(StrId::STR_RETRY), I18N.get(StrId::STR_OK_BUTTON)};
      loadFailurePopup.showMessage("", I18N.get(StrId::STR_CLOCK_SYNC_FAIL), options, 2, 0, [this](const int index) {
        if (index == 0) {
          beginLoanTimeSync();
          return;
        }
        finish();
      });
      requestUpdate();
      return;
    }
    APP_STATE.openEpubPath = bookPath;
    APP_STATE.saveToFile();
    // Reboot straight back into this book with a clean heap (no-op on touch
    // boards, which fall through to the in-place relaunch below).
    silentRestartToReader();
    activityManager.goToReader(bookPath);
  });
}

void EpubReaderActivity::render(RenderLock&& lock) {
  if (loadFailurePopup.isActive()) {
    renderer.clearScreen();
    loadFailurePopup.processRender(renderer, mappedInput);
    return;
  }
  // Girar just changed the orientation: leave the screen as it is (the quick bar with Girar inked) until loop()
  // has applied the new frame; it requests the next render itself. Drawing now would flash the old layout.
  if (epub && appliedOrientation != SETTINGS.orientation) return;
  ReaderActivity::render(std::move(lock));
}

bool EpubReaderActivity::remoteShortcut(const bool readerMenu) {
  if (!section) return false;
  if (!readerMenu) {
    // Clip selection is a manual action: stop the turn outright.
    automaticPageTurnActive = false;
    startClipSelection();
  } else {
    // Opening the menu only pauses the turn (see loop()): it stays active
    // through the menu and resumes with a fresh interval on close. Hold the
    // interval now so no page turns under the opening menu.
    lastPageTurnTime = millis();
    if (usesToolbarMenu()) {
      openOverlay(Overlay::Menu);
    } else {
      openReaderMenu();
    }
  }
  return true;
}

bool EpubReaderActivity::isAtEndOfBook() const { return epub && currentSpineIndex >= epub->getSpineItemsCount(); }

void EpubReaderActivity::onReturnFromEndOfBook() {
  if (epub && epub->getSpineItemsCount() > 0) {
    currentSpineIndex = epub->getSpineItemsCount() - 1;
    nextPageNumber = 0;
    pendingPageJump = std::numeric_limits<uint16_t>::max();
  }
}

// A started build runs to the end of the chapter, one bounded step per idle loop frame, so the
// parser and its page LUT are freed soon (and a radio stopped for the build comes back with no
// parser alive). Not while the radio holds the heap, and not in a spine whose background build
// failed.
bool EpubReaderActivity::backgroundBuildWanted() const {
  return section && section->isBuilding() && !bleturner::holdsHeap() && currentSpineIndex != backgroundBuildFailedSpine;
}

bool EpubReaderActivity::skipLoopDelay() {
  // The main loop holds the render lock while querying this hint. It keeps yielding while a button
  // is down: a press that starts inside a long build step gets its second debounce sample ~5 ms
  // after the step instead of after a 10 ms sleep.
  return overlay == Overlay::None && !buildHeapPaused && backgroundBuildWanted();
}

void EpubReaderActivity::renderBook() {
  currentPageLinks.clear();
  if (!epub) return;
  // A radio start in flight takes ~50 KB while the stack comes up: the page waits for it rather than
  // take the heap beside it (X3: abort() in a page restore at free 22,676 B). About 20 ms, once a visit.
  bleturner::settleStart();
  // Runs under the render task's RenderLock; catches every requestUpdate()
  // exit from the overlay while its deferred chrome refresh is still pending.
  settleOverlayRefresh();

  const auto showPendingSyncSaveError = [this]() {
    if (!pendingSyncSaveError) return;
    pendingSyncSaveError = false;
    GUI.drawPopup(renderer, tr(STR_SAVE_PROGRESS_FAILED));
  };

  const auto showBuildError = [this](const char* message = nullptr) {
    // ElementX: the error screen replaces the page, so the card is gone
    // from the glass — drop the state with it instead of letting a later
    // render repaint it.
    renderer.clearScreen();
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    GUI.drawPopup(renderer, message ? message : tr(STR_INDEX_FAILED));
    automaticPageTurnActive = false;
  };

  if (currentSpineIndex < 0) currentSpineIndex = 0;
  if (currentSpineIndex > epub->getSpineItemsCount()) currentSpineIndex = epub->getSpineItemsCount();

  if (currentSpineIndex == epub->getSpineItemsCount()) {
    return;
  }

  int orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft;
  renderer.getOrientedViewableTRBL(&orientedMarginTop, &orientedMarginRight, &orientedMarginBottom,
                                   &orientedMarginLeft);
  // ElementX page geometry (docs/design/SPEC.md 4): text block from y62, margins Estreita/Normal/Larga, footer band below.
  orientedMarginTop = rs::kTextTop;
  orientedMarginLeft = rs::sideMarginPx(SETTINGS.screenMargin);
  orientedMarginRight = rs::sideMarginPx(SETTINGS.screenMargin);
  orientedMarginBottom = rs::kTextBottomMargin;

  uint16_t viewportWidth, viewportHeight;
  currentViewport(viewportWidth, viewportHeight);
  buildViewportWidth = viewportWidth;
  buildViewportHeight = viewportHeight;

  const ReaderRenderSpec renderSpec = SETTINGS.readerRenderSpec(viewportWidth, viewportHeight);

  if (!section) {
    const auto filepath = epub->getSpineItem(currentSpineIndex).href;
    LOG_DBG("ERS", "Loading file: %s, index: %d", filepath.c_str(), currentSpineIndex);
    if (reflowtiming::marks.active) reflowtiming::marks.renderStart = millis();
    section = std::unique_ptr<Section>(new Section(epub, currentSpineIndex, renderer));
    partialRebuildStartFailed = false;
    sectionSettingsKey = textSettingsKey();

    // Resize / style change: no "Indexando" popup (it also forced a HALF refresh flash). The page is laid out up to
    // the reading position, the rest of the chapter builds lazily in backgroundBuildTick(); a 10 px dot in the
    // footer is the only hint while the first page is being laid out.
    if (styleReflowPending && overlay == Overlay::None) showReflowDot();
    const bool cacheLoaded = section->loadSectionFile(renderSpec);
    if (reflowtiming::marks.active) {
      reflowtiming::marks.loaded = millis();
      reflowtiming::marks.cacheHit = cacheLoaded;
    }
    // A layout loaded from the cache after a style change (a size used before, see Section stash slots) still
    // opens at the reading position: keep the visible-text offset remembered by applyReaderTextSettings().
    if (cacheLoaded && !styleReflowPending) {
      cachedChapterTotalPageCount = 0;
      cachedVisibleTextOffset.reset();
    }
    const bool cacheComplete = cacheLoaded && !section->isPartial();
    const bool explicitOffsetJump = pendingOffsetJump.has_value();
    const std::optional<uint32_t> offsetJump =
        explicitOffsetJump ? pendingOffsetJump
        : (pendingPageJump.has_value() || !pendingAnchor.empty() || currentSpineIndex != cachedSpineIndex)
            ? std::nullopt
            : cachedVisibleTextOffset;
    if (!cacheComplete) {
      if (section->isPartial()) {
        LOG_DBG("ERS", "Partial cache found (%d pages), resuming build...", section->pageCount);
      } else {
        LOG_DBG("ERS", "Cache not found, building...");
      }

      const bool needsFullBuild = pendingPercentJump;
      if (needsFullBuild) {
        GUI.drawPopup(renderer, tr(STR_INDEXING));
        pagesUntilFullRefresh = 1;
        const auto popupFn = [this]() {
          if (renderer.hasFrameBuffer()) GUI.drawPopup(renderer, tr(STR_INDEXING));
        };
        if (!makeRoomForChapterBuild()) {
          section.reset();
          showBuildError(tr(STR_BT_BUILD_REFUSED));
          return;
        }
        GfxRenderer::FrameBufferLoan loan(renderer);
        if (!section->createSectionFile(renderSpec, popupFn)) {
          LOG_ERR("ERS", "Failed to persist page data to SD");
          section.reset();
          loan.end();
          showBuildError();
          return;
        }
        loan.end();
      } else {
        const int target = pendingPageJump.has_value() ? *pendingPageJump : (nextPageNumber < 0 ? 0 : nextPageNumber);
        const bool anchorJump = !pendingAnchor.empty();

        if (section->isPartial() &&
            (anchorJump ? section->getPageForAnchor(pendingAnchor).has_value()
                        : target + PARTIAL_REBUILD_START_MARGIN < static_cast<int>(section->pageCount))) {
          LOG_DBG("ERS", "Partial covers target %d of %d; deferring extension build", target, section->pageCount);
        } else {
          const size_t spineBytes =
              epub->getCumulativeSpineItemSize(currentSpineIndex) -
              (currentSpineIndex > 0 ? epub->getCumulativeSpineItemSize(currentSpineIndex - 1) : 0);
          const bool willInflate = !section->hasHtmlCache();
          bool showPopup;
          if (anchorJump) {
            showPopup = !section->findAnchor(pendingAnchor).has_value() && spineBytes > BUILD_POPUP_BYTE_THRESHOLD;
          } else {
            const bool targetAvailable = target < static_cast<int>(section->pageCount);
            showPopup = !targetAvailable && ((spineBytes > BUILD_POPUP_BYTE_THRESHOLD && willInflate) ||
                                             target > BUILD_POPUP_PAGE_THRESHOLD);
          }
          if (overlay != Overlay::None || styleReflowPending) showPopup = false;  // no popup over the sheet / after a resize
          if (showPopup) {
            GUI.drawPopup(renderer, tr(STR_INDEXING));
            pagesUntilFullRefresh = 1;
          }
          buildPopupPending = !showPopup && overlay == Overlay::None && !styleReflowPending;
          // Section (re)builds are the heap-hungriest path (per-word
          // allocations for the whole section). Under TTF heap pressure, shed
          // every rebuildable font cache first — dropped glyphs re-fault on
          // demand after the build. Skipped for cpfont/builtin reading: the
          // release drops the persistent advance table and mini tables, which
          // would force SD metric re-reads on every fresh chapter for no gain.
          if (!renderer.getTtfFonts().empty()) {
            if (auto* fcm = renderer.getFontCacheManager()) {
              fcm->releaseSdFontCaches();
            }
          }
          if (!makeRoomForChapterBuild()) {
            section.reset();
            buildPopupPending = false;
            showBuildError(tr(STR_BT_BUILD_REFUSED));
            return;
          }
          LOG_DBG("ERS", "Heap before section build: %u (max block %u)", (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getMaxAllocHeap());
          const unsigned long buildStartMs = millis();
          bool started;
          {
            GfxRenderer::FrameBufferLoan loan(renderer);
            started = section->startBuild(renderSpec, [this] { showBuildPopup(renderer, pagesUntilFullRefresh); });
          }
          if (!started) {
            LOG_ERR("ERS", "Failed to start section build");
            section.reset();
            buildPopupPending = false;
            showBuildError();
            return;
          }
          while (!section->isBuildComplete() &&
                 (anchorJump               ? !section->findAnchor(pendingAnchor)
                  : offsetJump.has_value() ? !section->buildReachedVisibleTextOffset(*offsetJump)
                                           : static_cast<int>(section->pageCount) <= target)) {
            if (buildPopupPending && millis() - buildStartMs >= BUILD_POPUP_DEADLINE_MS) {
              showBuildPopup(renderer, pagesUntilFullRefresh);
            }
            if (!section->buildSomeMore(BUILD_PAGES_PER_CHUNK)) {
              LOG_ERR("ERS", "Failed during incremental section build");
              section.reset();
              buildPopupPending = false;
              showBuildError();
              return;
            }
          }
          buildPopupPending = false;
        }
      }
    } else {
      LOG_DBG("ERS", "Cache found, skipping build...");
    }

    if (pendingPageJump.has_value()) {
      section->currentPage = *pendingPageJump;
      pendingPageJump.reset();
    } else {
      section->currentPage = nextPageNumber;
      if (section->currentPage < 0) section->currentPage = 0;
    }

    if (offsetJump.has_value()) {
      if (const auto offsetPage = section->getPageForVisibleTextOffset(*offsetJump)) {
        section->currentPage = *offsetPage;
        clearDeferredReposition();
      }
    }
    if (explicitOffsetJump) {
      clearDeferredReposition();
    }
    pendingOffsetJump.reset();

    if (!pendingAnchor.empty()) {
      const auto page = section->findAnchor(pendingAnchor);
      if (page) {
        section->currentPage = *page;
        LOG_DBG("ERS", "Resolved anchor '%s' to page %d", pendingAnchor.c_str(), *page);
      }
      pendingAnchor.clear();
    }

    if (pendingPercentJump && section->pageCount > 0) {
      int newPage = static_cast<int>(pendingSpineProgress * static_cast<float>(section->pageCount));
      if (newPage >= section->pageCount) newPage = section->pageCount - 1;
      section->currentPage = newPage;
      pendingPercentJump = false;
    }
  }

  // The two loops below build on until the page to show exists.
  if ((section->isPartial() || section->isBuilding()) && section->currentPage >= static_cast<int>(section->pageCount) &&
      !makeRoomForChapterBuild()) {
    section.reset();
    showBuildError(tr(STR_BT_BUILD_REFUSED));
    return;
  }
  if (section->isPartial() && section->currentPage >= static_cast<int>(section->pageCount) && !styleReflowPending) {
    GUI.drawPopup(renderer, tr(STR_INDEXING));
    pagesUntilFullRefresh = 1;
  }
  while (section->isPartial() && section->currentPage >= static_cast<int>(section->pageCount)) {
    if (!section->isBuilding() && !section->startBuild(renderSpec)) {
      LOG_ERR("ERS", "Failed to start partial extension build");
      section.reset();
      showBuildError();
      return;
    }
    while (!section->isBuildComplete() && section->currentPage >= static_cast<int>(section->pageCount)) {
      if (!section->buildSomeMore(BUILD_PAGES_PER_CHUNK)) {
        LOG_ERR("ERS", "Failed during incremental section build");
        section.reset();
        showBuildError();
        return;
      }
    }
  }
  styleReflowPending = false;
  if (reflowtiming::marks.active && reflowtiming::marks.built == 0) {
    reflowtiming::marks.built = millis();
    reflowtiming::marks.pages = section->pageCount;
  }
  if (section->isBuilding()) {
    while (!section->isBuildComplete() && section->currentPage >= static_cast<int>(section->pageCount)) {
      if (!section->buildSomeMore(BUILD_PAGES_PER_CHUNK)) {
        LOG_ERR("ERS", "Failed during incremental section build");
        section.reset();
        showBuildError();
        return;
      }
    }
  }

  if (!section->isBuilding() && section->pageCount > 0 &&
      section->currentPage >= static_cast<int>(section->pageCount)) {
    section->currentPage = section->pageCount - 1;
  }

  applyDeferredReposition();

  renderer.clearScreen();

  if (section->pageCount == 0) {
    LOG_DBG("ERS", "No pages to render");
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_EMPTY_CHAPTER), true, EpdFontFamily::BOLD);
    renderStatusBar();
    renderer.displayBuffer();
    pageBufferStale = false;
    automaticPageTurnActive = false;
    showPendingSyncSaveError();
    return;
  }

  if (section->currentPage < 0 || section->currentPage >= section->pageCount) {
    LOG_DBG("ERS", "Page out of bounds: %d (max %d)", section->currentPage, section->pageCount);
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_OUT_OF_BOUNDS), true, EpdFontFamily::BOLD);
    renderStatusBar();
    renderer.displayBuffer();
    automaticPageTurnActive = false;
    showPendingSyncSaveError();
    return;
  }

  updateBookmarkFlag();

  {
    auto p = section->loadPage(section->currentPage);
    if (!p) {
      LOG_ERR("ERS", "Failed to load page from SD - clearing section cache");
      automaticPageTurnActive = false;
      const bool giveUp = ++pageLoadRetryCount > MAX_PAGE_LOAD_RETRIES;
      section->abandonBuild();
      section->clearCache();
      section.reset();
      if (giveUp) {
        LOG_ERR("ERS", "Page load retry limit reached, aborting");
        pageLoadRetryCount = 0;
        renderer.clearScreen();
        renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
        renderer.displayBuffer();
        showPendingSyncSaveError();
        return;
      }
      requestUpdate();
      showPendingSyncSaveError();
      return;
    }
    pageLoadRetryCount = 0;

    currentPageVisibleOffset = p->visibleTextOffset;
    currentPageFootnotes = std::move(p->footnotes);
    currentPageLinks = std::move(p->links);
    currentPageLinkMarginLeft = orientedMarginLeft;
    currentPageLinkMarginTop = orientedMarginTop;

    // The overlay and non-tiled grayscale renderer share the renderer's single
    // stored-BW slot. Release the old page snapshot before renderContents()
    // needs that slot, then snapshot the newly rendered page below.
    discardOverlayPage();
    edgeIndicatorUp = false;  // a fresh page replaces any edge-drag value pill

    const auto start = millis();
    renderContents(std::move(p), orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft);
    if (reflowtiming::marks.active) reflowtiming::marks.drawn = millis();
    LOG_DBG("ERS", "Rendered page in %dms", millis() - start);
    lastRenderCompleteMs = millis();
    markPageRendered();
  }

  if (currentSpineIndex != lastSavedSpineIndex || section->currentPage != lastSavedPage ||
      section->pageCount != lastSavedPageCount) {
    if (saveProgress(currentSpineIndex, section->currentPage, section->estimatedTotalPages())) {
      lastSavedSpineIndex = currentSpineIndex;
      lastSavedPage = section->currentPage;
      lastSavedPageCount = section->estimatedTotalPages();
    }
  }

  if (reflowtiming::marks.active) reflowtiming::marks.progress = millis();
  showPendingSyncSaveError();

  if (pendingScreenshot) {
    pendingScreenshot = false;
    ScreenshotUtil::takeScreenshot(renderer);
  }

  if (showBookmarkMessage) {
    GUI.drawPopup(renderer, bookmarkRemoved ? tr(STR_BOOKMARK_REMOVED) : tr(STR_BOOKMARK_ADDED));
  }

  if (showTouchMessage) {
    // tr() only takes a bare key, so resolve the key first like the
    // clipping message does with I18N.get().
    const StrId message = touchMessageShowsEnabled ? StrId::STR_TOUCH_ENABLED : StrId::STR_TOUCH_DISABLED;
    GUI.drawPopup(renderer, I18N.get(message));
  }

  if (showDictionaryMessage) {
    GUI.drawPopup(renderer, tr(STR_DICT_NO_DICT_SET));
  }

  // Glyphs of a damaged .cpfont draw as blanks; say why, once per loaded font.
  if (SdCardFont::takeCorruptGlyphNotice()) {
    showFontDamagedMessage = true;
    fontDamagedMessageTime = millis();
  }
  if (showFontDamagedMessage) {
    GUI.drawPopup(renderer, tr(STR_FONT_DAMAGED));
  }

  if (showClippingMessage) {
    GUI.drawPopup(renderer, I18N.get(clippingMessage));
  }

  pageBufferStale = false;  // the page is back in the framebuffer

  // Toolbar menu: overlay the toolbar / panel on top of the freshly rendered page.
  if (overlay != Overlay::None && usesToolbarMenu()) {
    // The page just re-rendered under the overlay: refresh the snapshot that
    // backs panel->toolbar restores (any previous copy is stale).
    overlayPageStored = renderer.storeBwBuffer();
    renderOverlay();
    // An open option picker rides on top of the freshly drawn panel.
    if (overlayPopup.isActive()) overlayPopup.render(renderer);
    // FAST, same as openOverlay: HALF's inverting pass flashes the sheet
    // (white, in night mode) on every repaint under an open panel. Any AA
    // residue a FAST differential leaves under the chrome has not shown in
    // practice; restore a HALF cleanup here if text ever visibly ghosts
    // through the sheet (see #2190 for the mechanism).
    pushOverlayRefresh();
  }
  if (reflowtiming::marks.active && reflowtiming::marks.drawn != 0) reflowtiming::finish(millis());
}

void EpubReaderActivity::onEndOfBookRendered() {
  automaticPageTurnActive = false;
  if (pendingSyncSaveError) {
    pendingSyncSaveError = false;
    GUI.drawPopup(renderer, tr(STR_SAVE_PROGRESS_FAILED));
  }
}

bool EpubReaderActivity::applyDeferredReposition() {
  if ((!cachedVisibleTextOffset.has_value() && cachedChapterTotalPageCount == 0) || !section || section->isBuilding()) {
    return false;
  }
  bool changed = false;
  if (currentSpineIndex == cachedSpineIndex) {
    int newPage = section->currentPage;
    bool mappedOffset = false;
    if (cachedVisibleTextOffset.has_value()) {
      if (const auto offsetPage = section->getPageForVisibleTextOffset(*cachedVisibleTextOffset)) {
        newPage = *offsetPage;
        mappedOffset = true;
      }
    }
    if (!mappedOffset && cachedChapterTotalPageCount > 0 && section->pageCount != cachedChapterTotalPageCount) {
      const float progress = static_cast<float>(section->currentPage) / static_cast<float>(cachedChapterTotalPageCount);
      newPage = static_cast<int>(progress * static_cast<float>(section->pageCount));
    }
    if (newPage < 0) newPage = 0;
    if (section->pageCount > 0 && newPage >= static_cast<int>(section->pageCount)) {
      newPage = section->pageCount - 1;
    }
    if (newPage != section->currentPage) {
      section->currentPage = newPage;
      changed = true;
    }
  }
  clearDeferredReposition();
  return changed;
}

void EpubReaderActivity::clearDeferredReposition() {
  cachedChapterTotalPageCount = 0;
  cachedVisibleTextOffset.reset();
}

bool EpubReaderActivity::saveProgress(int spineIndex, int currentPage, int pageCount) {
  std::optional<uint32_t> offset;
  if (section && spineIndex == currentSpineIndex && currentPage >= 0 && currentPage < section->pageCount) {
    offset = (currentPage == section->currentPage && currentPageVisibleOffset.has_value())
                 ? currentPageVisibleOffset
                 : section->getVisibleTextOffsetForPage(static_cast<uint16_t>(currentPage));
  }
  return EpubReaderUtils::saveProgress(*epub, spineIndex, currentPage, pageCount, offset);
}

void EpubReaderActivity::rememberCurrentContentOffset() {
  cachedVisibleTextOffset.reset();
  if (section && section->currentPage >= 0 && section->currentPage < section->pageCount) {
    cachedVisibleTextOffset = section->getVisibleTextOffsetForPage(static_cast<uint16_t>(section->currentPage));
  }
}

void EpubReaderActivity::renderContents(std::unique_ptr<Page> page, const int orientedMarginTop,
                                        const int orientedMarginRight, const int orientedMarginBottom,
                                        const int orientedMarginLeft) {
  const auto t0 = millis();
  const int fontId = SETTINGS.getReaderFontId();
  ImageBlock::clearRenderFailures();

  struct PxcSlotGuard {
    ~PxcSlotGuard() { ImageBlock::releaseRenderCache(); }
  } pxcSlotGuard;

  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  page->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
  // Scan the status bar too: a CJK book/chapter title redirected to the SD
  // fallback font joins the page's single batch prewarm instead of triggering
  // its own SD pass after the scope ends.
  renderStatusBar();
  scope.endScanAndPrewarm();
  const auto tPrewarm = millis();

  // Black & White images: the page turns as plain B/W, images dither in the
  // B/W pass and text keeps its usual anti-aliasing.
  const bool imageGrayscale = SETTINGS.imageRendering != CrossPointSettings::IMAGES_DISPLAY_BW;
  struct DitherScope {
    GfxRenderer& renderer;
    ~DitherScope() { renderer.setDitherImagesInBw(false); }
  } ditherScope{renderer};
  renderer.setDitherImagesInBw(!imageGrayscale);
  const bool pageHasImages = imageGrayscale && page->hasImages();
  const bool pageHasImagesNeedingDecode = pageHasImages && page->hasImagesNeedingDecode();
  const bool manualRefreshPending = forcedRefreshPending;
  forcedRefreshPending = false;
  const bool cleanImageBasePending = manualRefreshPending || pagesUntilFullRefresh <= 1;
  const bool needsTextGrayscale = SETTINGS.textAntiAliasing;
  const bool needsAnyGrayscale = needsTextGrayscale || (pageHasImages && !BoardConfig::isEegoA4());
  const bool absoluteImageGrayscale = pageHasImages && !gpio.deviceIsX3() &&
                                      display.getController() == HalDisplay::Controller::UC8279 &&
                                      renderer.grayscaleCapabilities(HalDisplay::GrayscaleMode::Absolute).supported();
  const auto grayscale = renderer.grayscaleCapabilities(absoluteImageGrayscale ? HalDisplay::GrayscaleMode::Absolute
                                                                               : HalDisplay::GrayscaleMode::Overlay);
  const bool tiledGrayscale = needsAnyGrayscale && grayscale.stripUploads;
  // Paper Mono only (no other panel combines): defer the B/W base activation so
  // the gray planes join it in a single waveform. Displaying the base
  // separately makes the gray pass re-drive the whole text body — a visible
  // flash on every AA page.
  const bool combinedGrayscaleBase =
      tiledGrayscale && !pageHasImages && grayscale.base == HalDisplay::GrayscaleBase::Combined;
  const bool overlapRefresh = tiledGrayscale && grayscale.asyncBase && !pageHasImages;
  auto renderGrayscalePass = [&]() {
    // A4 gray planes replace the full page, including its clipping highlights.
    if (BoardConfig::isEegoA4()) drawClippingHighlights(*page, fontId, orientedMarginTop, orientedMarginLeft);
    if (absoluteImageGrayscale || needsTextGrayscale) {
      page->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
    } else {
      page->renderImages(renderer, fontId, orientedMarginLeft, orientedMarginTop);
    }
    // A4 replaces the whole frame with its gray planes, including the status bar.
    if (absoluteImageGrayscale || BoardConfig::isEegoA4()) renderStatusBar();
  };

  if (pageHasImagesNeedingDecode) {
    page->renderWithImagePlaceholders(renderer, fontId, orientedMarginLeft, orientedMarginTop);
    renderStatusBar();
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    renderer.clearScreen();
  }

  drawClippingHighlights(*page, fontId, orientedMarginTop, orientedMarginLeft);
  page->render(renderer, fontId, orientedMarginLeft, orientedMarginTop);
  renderStatusBar();
  const auto tBwRender = millis();

  // A sheet is open over this page (Fonte re-pagination, bookmark toggle ...): renderBook() paints the chrome onto
  // this frame and pushes ONE FAST refresh. Skipping the page's own refresh here is what keeps the sheet from
  // flashing away and back; the anti-aliased text pass is redone when the sheet closes.
  if (overlay != Overlay::None && usesToolbarMenu()) {
    return;
  }

  if (absoluteImageGrayscale) {
    const auto baseMode = cleanImageBasePending ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
    if (!renderer.displayGrayscaleBase(HalDisplay::GrayscaleMode::Absolute, baseMode)) {
      LOG_ERR("ERS", "Could not start absolute image page; displaying B/W");
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
      return;
    }
    LOG_DBG("ERS", "UC8279 image page: absolute quality waveform");
    pagesUntilFullRefresh = 1;
  } else if (pageHasImages) {
    // Image pages use one base refresh before the grayscale pass. FAST leaves
    // the panel receptive to the gray waveform; pending cleanup still honors
    // the scheduled/manual HALF refresh.
    renderer.displayBuffer(cleanImageBasePending ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    pagesUntilFullRefresh = 1;
  } else if (combinedGrayscaleBase) {
    // Stash the base without activating; displayGrayBuffer() below commits
    // base + grays as one waveform.
    ReaderUtils::displayBaseWithRefreshCycle(renderer, pagesUntilFullRefresh);
  } else if (needsAnyGrayscale) {
    if (pagesUntilFullRefresh <= 1) {
      // A cleanup refresh settles X3 correctly only when its grayscale
      // preconditioning waveform runs before the gray planes are written.
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      renderer.preconditionGrayscale();
      pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    } else if (overlapRefresh) {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, /*async=*/true);
    } else {
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      pagesUntilFullRefresh--;
    }
  } else {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
  }
  const auto tDisplay = millis();

  if (tiledGrayscale) {
    constexpr int STRIP_ROWS = 80;
    const int gh = renderer.getDisplayHeight();
    const int gwBytes = renderer.getDisplayWidthBytes();
    const size_t planeBytes = static_cast<size_t>(gwBytes) * gh;

    auto renderPlaneToBuffer = [&](const bool lsbPlane, uint8_t* buf) {
      renderer.setRenderMode(lsbPlane ? GfxRenderer::GRAYSCALE_LSB : GfxRenderer::GRAYSCALE_MSB);
      for (int y = 0; y < gh; y += STRIP_ROWS) {
        const int rows = (gh - y < STRIP_ROWS) ? (gh - y) : STRIP_ROWS;
        renderer.beginStripTarget(buf + static_cast<size_t>(y) * gwBytes, y, rows);
        renderer.clearScreen(0x00);
        renderGrayscalePass();
        renderer.endStripTarget();
      }
    };

    constexpr size_t PLANE_BUF_HEADROOM = 60000;
    constexpr size_t PLANE_BUF_MAX_ALLOC_RESERVE = 16 * 1024;
    const auto planeBufFits = [planeBytes] {
      return ESP.getFreeHeap() >= planeBytes + PLANE_BUF_HEADROOM &&
             ESP.getMaxAllocHeap() >= planeBytes + PLANE_BUF_MAX_ALLOC_RESERVE;
    };
    auto lsbPlaneBuf = (overlapRefresh && planeBufFits()) ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;
    auto msbPlaneBuf = (lsbPlaneBuf && planeBufFits()) ? makeUniqueNoThrow<uint8_t[]>(planeBytes) : nullptr;

    if (lsbPlaneBuf) {
      renderPlaneToBuffer(true, lsbPlaneBuf.get());
      if (msbPlaneBuf) renderPlaneToBuffer(false, msbPlaneBuf.get());
      const auto tGrayRender = millis();

      renderer.waitRefreshComplete();
      const auto tWait = millis();

      renderer.writeGrayscalePlaneStrip(true, lsbPlaneBuf.get(), 0, gh);
      if (msbPlaneBuf) {
        renderer.writeGrayscalePlaneStrip(false, msbPlaneBuf.get(), 0, gh);
      } else {
        renderPlaneToBuffer(false, lsbPlaneBuf.get());
        renderer.writeGrayscalePlaneStrip(false, lsbPlaneBuf.get(), 0, gh);
      }
      const auto tGrayWrite = millis();

      renderer.setRenderMode(GfxRenderer::BW);
      renderer.displayGrayBuffer();
      const auto tGrayDisplay = millis();

      renderer.cleanupGrayscaleWithFrameBuffer();
      const auto tEnd = millis();

      LOG_DBG("ERS",
              "Page render (tiled async): prewarm=%lums bw_render=%lums display=%lums gray_render=%lums "
              "wait=%lums gray_write=%lums gray_display=%lums cleanup=%lums total=%lums (planes buffered: %d)",
              tPrewarm - t0, tBwRender - tPrewarm, tDisplay - tBwRender, tGrayRender - tDisplay, tWait - tGrayRender,
              tGrayWrite - tWait, tGrayDisplay - tGrayWrite, tEnd - tGrayDisplay, tEnd - t0, msbPlaneBuf ? 2 : 1);
    } else {
      auto scratch = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(gwBytes) * STRIP_ROWS);
      renderer.waitRefreshComplete();
      if (!scratch) {
        LOG_ERR("ERS", "OOM: grayscale strip scratch (%d bytes); skipping AA this page", gwBytes * STRIP_ROWS);
        if (overlapRefresh || combinedGrayscaleBase) {
          // The BW refresh ran the shadow-free async path, so controller RAM's
          // differential baseline was never rebuilt. Even with AA skipped it must
          // be re-synced from the intact BW framebuffer, or the next differential
          // update diffs against stale contents. On the combined-base path the
          // base activation is still deferred; this cleanup commits it so the
          // page reaches the panel even without its grays.
          renderer.cleanupGrayscaleWithFrameBuffer();
        }
      } else {
        renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
        for (int y = 0; y < gh; y += STRIP_ROWS) {
          const int rows = (gh - y < STRIP_ROWS) ? (gh - y) : STRIP_ROWS;
          renderer.beginStripTarget(scratch.get(), y, rows);
          renderer.clearScreen(0x00);
          renderGrayscalePass();
          renderer.endStripTarget();
          renderer.writeGrayscalePlaneStrip(true, scratch.get(), y, rows);
        }
        const auto tGrayLsb = millis();

        renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
        for (int y = 0; y < gh; y += STRIP_ROWS) {
          const int rows = (gh - y < STRIP_ROWS) ? (gh - y) : STRIP_ROWS;
          renderer.beginStripTarget(scratch.get(), y, rows);
          renderer.clearScreen(0x00);
          renderGrayscalePass();
          renderer.endStripTarget();
          renderer.writeGrayscalePlaneStrip(false, scratch.get(), y, rows);
        }
        const auto tGrayMsb = millis();

        renderer.setRenderMode(GfxRenderer::BW);
        renderer.displayGrayBuffer();
        const auto tGrayDisplay = millis();

        renderer.cleanupGrayscaleWithFrameBuffer();
        const auto tCleanup = millis();

        const auto tEnd = millis();
        LOG_DBG("ERS",
                "Page render (tiled): prewarm=%lums bw_render=%lums display=%lums gray_lsb=%lums "
                "gray_msb=%lums gray_display=%lums cleanup=%lums total=%lums",
                tPrewarm - t0, tBwRender - tPrewarm, tDisplay - tBwRender, tGrayLsb - tDisplay, tGrayMsb - tGrayLsb,
                tGrayDisplay - tGrayMsb, tCleanup - tGrayDisplay, tEnd - t0);
      }
    }
  } else {
    if (needsAnyGrayscale) {
      if (!renderer.storeBwBuffer()) {
        LOG_ERR("ERS", "Failed to store BW buffer for grayscale render; skipping grayscale this page");
        if (absoluteImageGrayscale) renderer.setRenderMode(GfxRenderer::BW);
        return;
      }
      const auto tBwStore = millis();

      renderer.clearScreen(absoluteImageGrayscale ? 0xFF : 0x00);
      renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
      renderGrayscalePass();
      renderer.copyGrayscaleLsbBuffers();
      const auto tGrayLsb = millis();

      renderer.clearScreen(absoluteImageGrayscale ? 0xFF : 0x00);
      renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
      renderGrayscalePass();
      renderer.copyGrayscaleMsbBuffers();
      const auto tGrayMsb = millis();

      renderer.displayGrayBuffer();
      const auto tGrayDisplay = millis();
      renderer.setRenderMode(GfxRenderer::BW);
      renderer.restoreBwBuffer();
      const auto tBwRestore = millis();

      const auto tEnd = millis();
      LOG_DBG("ERS",
              "Page render: prewarm=%lums bw_render=%lums display=%lums bw_store=%lums "
              "gray_lsb=%lums gray_msb=%lums gray_display=%lums bw_restore=%lums total=%lums",
              tPrewarm - t0, tBwRender - tPrewarm, tDisplay - tBwRender, tBwStore - tDisplay, tGrayLsb - tBwStore,
              tGrayMsb - tGrayLsb, tGrayDisplay - tGrayMsb, tBwRestore - tGrayDisplay, tEnd - t0);
    } else {
      const auto tEnd = millis();
      LOG_DBG("ERS", "Page render: prewarm=%lums bw_render=%lums display=%lums total=%lums", tPrewarm - t0,
              tBwRender - tPrewarm, tDisplay - tBwRender, tEnd - t0);
    }
  }
}

int EpubReaderActivity::clippingAtPoint(const Page& page, const int x, const int y) const {
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int fontId = SETTINGS.getReaderFontId();
  const uint32_t signature =
      readerRenderSpecSignature(SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight));
  uint16_t wordIndex = 0;
  for (const auto& element : page.elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto& line = static_cast<const PageLine&>(*element);
    const auto& block = line.getBlock();
    if (!block || !block->valid()) continue;
    for (uint16_t i = 0; i < block->wordCount(); ++i) {
      const char* text = block->wordText(i);
      if (!clippingText::hasVisibleText(text)) continue;
      const auto style = static_cast<EpdFontFamily::Style>(block->wordStyle(i) & ~EpdFontFamily::UNDERLINE);
      const int width = renderer.getTextAdvanceX(clippingWordFont(renderer, fontId, *block, i), text, style,
                                                 block->getBlockStyle().characterSpacing);
      if (width <= 0) continue;
      const uint16_t index = wordIndex++;
      const Rect rect =
          clippingWordRect(renderer, fontId, line, i, rs::kTextTop, rs::sideMarginPx(SETTINGS.screenMargin), width);
      if (x < rect.x || x >= rect.x + rect.width || y < rect.y || y >= rect.y + rect.height) continue;
      const auto range = block->wordSourceRange(i);
      for (size_t j = 0; j < CLIPPINGS.clippingCount(); ++j) {
        if (clippingContainsWord(*CLIPPINGS.clippingAt(j), currentSpineIndex, section->currentPage, section->pageCount,
                                 signature, index, range.start, range.end))
          return static_cast<int>(j);
      }
    }
  }
  return -1;
}

void EpubReaderActivity::drawClippingHighlights(const Page& page, const int fontId, const int orientedMarginTop,
                                                const int orientedMarginLeft) const {
  if (!section || !CLIPPINGS.hasClippings() || section->currentPage < 0 || section->currentPage >= section->pageCount) {
    return;
  }

  size_t chapterClippings = 0;
  for (size_t i = 0; i < CLIPPINGS.clippingCount(); ++i) {
    if (CLIPPINGS.clippingAt(i)->spineIndex == currentSpineIndex) ++chapterClippings;
  }
  if (!chapterClippings) return;

  const auto started = millis();
  size_t highlightedWords = 0;
  const uint16_t currentPage = static_cast<uint16_t>(section->currentPage);
  const uint32_t layoutSignature =
      readerRenderSpecSignature(SETTINGS.readerRenderSpec(buildViewportWidth, buildViewportHeight));
  const auto isHighlighted = [&](const uint16_t wordIndex, const TextBlock::SourceRange range) {
    // ponytail: scan at most 256 C3 / 1024 S3 clippings per word; index by chapter if this becomes slow.
    for (size_t index = 0; index < CLIPPINGS.clippingCount(); ++index) {
      const Clipping& clipping = *CLIPPINGS.clippingAt(index);
      if (clippingContainsWord(clipping, static_cast<uint16_t>(currentSpineIndex), currentPage, section->pageCount,
                               layoutSignature, wordIndex, range.start, range.end))
        return true;
    }
    return false;
  };

  // Highlight style: a solid 2 px black underline under each highlighted segment. A dither fill over 1-bit text
  // is noisy and can nick glyph pixels (this pass runs after the text), the underline keeps text crisp black.
  const auto fillHighlight = [&](const int x, const int y, const int width, const int height) {
    const int uy = y + height - 2;
    if (BoardConfig::isEegoA4() && renderer.getRenderMode() != GfxRenderer::BW) {
      // Gray planes start at zero and use set bits for ink, opposite to B/W.
      for (int py = uy; py < uy + 2; ++py) {
        for (int px = x; px < x + width; ++px) renderer.drawPixel(px, py, false);
      }
    } else {
      renderer.fillRect(x, uy, width, 2, true);
    }
  };

  uint16_t pageWordIndex = 0;
  for (const auto& element : page.elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto& line = static_cast<const PageLine&>(*element);
    const auto& block = line.getBlock();
    if (!block || !block->valid()) continue;
    bool hasPreviousHighlight = false;
    int previousHighlightX = 0;
    int previousHighlightWidth = 0;
    for (uint16_t i = 0; i < block->wordCount(); ++i) {
      const char* text = block->wordText(i);
      if (!clippingText::hasVisibleText(text)) continue;
      const auto style = static_cast<EpdFontFamily::Style>(block->wordStyle(i) & ~EpdFontFamily::UNDERLINE);
      int width = renderer.getTextAdvanceX(clippingWordFont(renderer, fontId, *block, i), text, style,
                                           block->getBlockStyle().characterSpacing);
      if (width <= 0) continue;
      const uint16_t wordIndex = pageWordIndex++;
      if (!isHighlighted(wordIndex, block->wordSourceRange(i))) {
        hasPreviousHighlight = false;
        continue;
      }

      const Rect rect = clippingWordRect(renderer, fontId, line, i, orientedMarginTop, orientedMarginLeft, width);
      const int x = rect.x;
      const int y = rect.y;
      width = rect.width;
      if (width > 0) {
        const int highlightRight = x + width;
        const int previousHighlightRight = previousHighlightX + previousHighlightWidth;
        if (hasPreviousHighlight && previousHighlightRight < x) {
          fillHighlight(previousHighlightRight, y, x - previousHighlightRight, renderer.getLineHeight(fontId));
        } else if (hasPreviousHighlight && highlightRight < previousHighlightX) {
          fillHighlight(highlightRight, y, previousHighlightX - highlightRight, renderer.getLineHeight(fontId));
        }
        fillHighlight(x, y, width, renderer.getLineHeight(fontId));
        previousHighlightX = x;
        previousHighlightWidth = width;
        hasPreviousHighlight = true;
        ++highlightedWords;
      } else {
        hasPreviousHighlight = false;
      }
    }
  }
  LOG_DBG("CLIP", "Highlight pass: chapter_clips=%u highlighted_words=%u time=%lums",
          static_cast<unsigned>(chapterClippings), static_cast<unsigned>(highlightedWords), millis() - started);
}

void EpubReaderActivity::renderStatusBar() const {
  // ElementX footer: chapter - title left, time centre, battery right; Kindle-style bookmark ribbon top right.
  std::string title = tr(STR_UNNAMED);
  if (epub) {
    const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
    if (tocIndex != -1) title = epub->getTocItem(tocIndex).title;
  }
  rs::drawFooter(renderer, title.c_str(), SETTINGS.screenInverted != 0);
  if (currentPageBookmarked) rs::drawRibbon(renderer, false);
}

// ---------------------------------------------------------------------------
// Toolbar reader menu
// ---------------------------------------------------------------------------


bool EpubReaderActivity::landscapeReader() const { return renderer.getScreenWidth() > renderer.getScreenHeight(); }

bool EpubReaderActivity::usesToolbarMenu() const {
  // Both board classes drive the same chrome: touch through the FreeInkUI tap
  // targets, buttons through the focused-tool pill and the panel cursor.
  return SETTINGS.readerMenuStyle == CrossPointSettings::READER_MENU_TOOLBAR;
}

std::string EpubReaderActivity::currentChapterTitle() const {
  if (!epub) return "";
  const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (tocIndex != -1) {
    return epub->getTocItem(tocIndex).title;
  }
  return tr(STR_UNNAMED);
}

void EpubReaderActivity::discardOverlayPage() {
  if (!overlayPageStored) return;
  renderer.discardStoredBwBuffer();
  overlayPageStored = false;
}

// Push freshly painted overlay chrome. Where the panel supports it the refresh
// is fired deferred: the loop keeps polling input while the waveform runs, so
// the chrome answers taps and buttons the moment it is visible instead of only
// after a blocking displayBuffer() returns. Caller must hold the RenderLock.
void EpubReaderActivity::pushOverlayRefresh() {
  if (renderer.supportsAsyncRefresh()) {
    renderer.displayBufferAsync(HalDisplay::FAST_REFRESH);
    overlayRefreshPending = true;
  } else {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
}

// Wait out a pending deferred overlay refresh and reseed the panel's
// differential baseline from the framebuffer: the shadow-free async path skips
// the post-refresh resync, so without this the next FAST diff would run
// against the frame from before the chrome and leave stale pixels on the
// glass. Caller must hold the RenderLock.
void EpubReaderActivity::settleOverlayRefresh() {
  if (!overlayRefreshPending) return;
  overlayRefreshPending = false;
  renderer.cleanupGrayscaleWithFrameBuffer();  // waits, then reseeds the baseline
}

// ---------------------------------------------------------------------------
// ElementX tap menu + sheets: ReaderSheets.cpp draws and hit-tests, this section drives them.
// ---------------------------------------------------------------------------

namespace {
constexpr int kAutoSeconds[] = {0, 15, 30, 45, 60};

// Lower-cases ASCII and folds the Latin-1 accented letters Portuguese uses, keeping a byte map back to `src`.
std::string foldWithMap(const std::string& src, std::vector<uint16_t>* map) {
  std::string out;
  out.reserve(src.size());
  for (size_t i = 0; i < src.size();) {
    const unsigned char c = static_cast<unsigned char>(src[i]);
    char f = 0;
    size_t len = 1;
    if (c < 0x80) {
      f = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c);
    } else if (c == 0xC3 && i + 1 < src.size()) {
      len = 2;
      const unsigned char d = static_cast<unsigned char>(src[i + 1]);
      const unsigned char l = (d >= 0x80 && d <= 0x9E) ? static_cast<unsigned char>(d + 0x20) : d;
      if (l >= 0xA0 && l <= 0xA5) f = 'a';
      else if (l == 0xA7) f = 'c';
      else if (l >= 0xA8 && l <= 0xAB) f = 'e';
      else if (l >= 0xAC && l <= 0xAF) f = 'i';
      else if (l >= 0xB2 && l <= 0xB6) f = 'o';
      else if (l >= 0xB9 && l <= 0xBC) f = 'u';
      else f = '?';
    } else {
      while (i + len < src.size() && (static_cast<unsigned char>(src[i + len]) & 0xC0) == 0x80) len++;
      f = '?';
    }
    out.push_back(f);
    if (map) map->push_back(static_cast<uint16_t>(std::min<size_t>(i, 65535)));
    i += len;
  }
  return out;
}
}  // namespace

namespace {
// Fonte sheet order of the card families (indices into the registry): the clean sans faces first, then the serifs,
// then anything else the card holds, in registry order.
template <class Families>
std::vector<int> sheetFamilyOrder(const Families& families) {
  static const char* const kPreferred[] = {"Inter", "Montserrat", "Garamond", "Libron"};
  std::vector<int> order;
  for (const char* name : kPreferred)
    for (size_t i = 0; i < families.size(); i++)
      if (families[i].name == name) order.push_back(static_cast<int>(i));
  for (size_t i = 0; i < families.size(); i++)
    if (families[i].name != NOTO_EXTENSION_FAMILY &&
        std::find(order.begin(), order.end(), static_cast<int>(i)) == order.end())
      order.push_back(static_cast<int>(i));
  return order;
}
}  // namespace

void EpubReaderActivity::fillSheetData() {
  auto& d = sdata;
  d.bookmarked = currentPageBookmarked;
  // Fonte
  // First chip: the built-in Noto Sans (the default, fastest layout); then the card's optional families.
  d.fonts.clear();
  const auto& families = sdFontSystem.registry().getFamilies();
  constexpr int base = 1;
  d.fonts.push_back(I18N.get(StrId::STR_NOTO_SANS));
  d.fontIdx = 0;
  const auto order = sheetFamilyOrder(families);
  for (size_t k = 0; k < order.size(); k++) {
    const auto& fam = families[order[k]];
    d.fonts.push_back(fam.name);
    if (SETTINGS.sdFontFamilyName[0] != '\0' && fam.name == SETTINGS.sdFontFamilyName) {
      d.fontIdx = static_cast<int>(k) + base;
    }
  }
  d.busy = sheetBusy;
  const auto points = readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName);
  const int pt = snapToNearestPointSize(points, SETTINGS.fontPointSize);
  d.sizeDeci = pt * 10;
  d.sizePct = pt * 100 / CrossPointSettings::DEFAULT_FONT_POINT_SIZE;
  d.spacing = SETTINGS.lineSpacing <= CrossPointSettings::LINE_SPACING_120
                  ? 0
                  : (SETTINGS.lineSpacing < CrossPointSettings::LINE_SPACING_160 ? 1 : 2);
  // Alinhamento segment: Esquerda | Centro | Justificado.
  d.align = SETTINGS.paragraphAlignment == CrossPointSettings::LEFT_ALIGN
                ? 0
                : (SETTINGS.paragraphAlignment == CrossPointSettings::CENTER_ALIGN ? 1 : 2);
  d.margin = rs::marginIndex(SETTINGS.screenMargin);
  d.bionic = SETTINGS.bionicReadingEnabled != 0 || SETTINGS.focusReadingEnabled != 0;
  // Active style preset: built-ins match on size + spacing + margins, "Meu estilo" also on the font family.
  d.myValid = SETTINGS.myStyleValid != 0;
  d.preset = -1;
  {
    const int spIdx = rs::spacingIndex(SETTINGS.lineSpacing), mgIdx = rs::marginIdx(SETTINGS.screenMargin);
    // Built-in presets set only the size, so they match on size alone.
    for (int i = 0; i < rs::kStylePresetCount && d.preset < 0; i++) {
      const rs::StylePreset& pr = rs::kStylePresets[i];
      const int want = snapToNearestPointSize(points, static_cast<uint8_t>(CrossPointSettings::DEFAULT_FONT_POINT_SIZE * pr.pct / 100));
      if (want == pt) d.preset = i;
    }
    if (d.preset < 0 && d.myValid && strcmp(SETTINGS.myStyleFont, SETTINGS.sdFontFamilyName) == 0 &&
        snapToNearestPointSize(points, SETTINGS.myStylePoint) == pt &&
        rs::spacingIndex(SETTINGS.myStyleSpacing) == spIdx && rs::marginIdx(SETTINGS.myStyleMargin) == mgIdx)
      d.preset = rs::kMyStyle;
  }
  d.autoIdx = 0;
  if (automaticPageTurnActive) {
    for (size_t i = 1; i < std::size(kAutoSeconds); i++)
      if (kAutoSeconds[i] * 1000UL == pageTurnDuration) d.autoIdx = static_cast<int>(i);
  }
  d.rot = SETTINGS.orientation % CrossPointSettings::ORIENTATION_COUNT;
  d.rotAuto = false;
  // Luz
  d.lightOn = Frontlight.isOn();
  d.dark = SETTINGS.screenInverted != 0;
  d.brightness = std::max<int>(1, Frontlight.brightness());
  d.warmth = Frontlight.warmth();
  // Capitulos
  d.bookTitle = epub ? epub->getTitle() : "";
  d.chapCount = epub ? epub->getTocItemsCount() : 0;
  d.chapCur = std::max(0, currentTocIndex());
  {
    const int cp = section ? section->estimatedTotalPages() : 0;
    const float prog = cp > 0 ? static_cast<float>(section->currentPage + 1) / static_cast<float>(cp) : 0.0f;
    d.bookPct = epub ? clampPercent(static_cast<int>(epub->calculateProgress(currentSpineIndex, prog) * 100.0f + 0.5f)) : 0;
  }
  d.chapRow = [this](int i) {
    rs::ChapRow row;
    const auto item = epub->getTocItem(i);
    row.title = item.title;
    const int spine = epub->getSpineIndexForTocIndex(i);
    row.pct = spine >= 0 ? clampPercent(static_cast<int>(epub->calculateProgress(spine, 0.0f) * 100.0f + 0.5f)) : 0;
    return row;
  };
  // Buscar
  d.query = searchQuery;
  d.searched = searchDone;
  d.results = searchRows;
}

void EpubReaderActivity::openOverlay(Overlay target) {
  // Owner report: the tap menu and its Luz / Capitulos / Buscar sheets are laid out for portrait, so in landscape
  // they opened off-screen and a centre tap seemed to do nothing. There the classic full-screen menu (it follows the
  // orientation) stands in for them; the Fonte sheet has its own landscape layout and stays.
  if (target != Overlay::Text && target != Overlay::None && landscapeReader()) {
    if (overlay != Overlay::None) closeOverlayToPage();
    openReaderMenuList();
    return;
  }
  mappedInput.resetHomeButtonInput();
  // Leaving the Fonte sheet with a change still waiting for its debounce: apply it now (the page is re-built below).
  if (textApplyPending && target != Overlay::Text) commitPendingText(true);
  const Overlay previous = overlay;
  overlay = target;
  sheets.scroll = 0;
  sheets.focus = mappedInput.hasTouch() ? -1 : 0;
  sheets.goPct = -1;
  sheets.resultPage = 0;
  sheets.textPage = 0;
  switch (target) {
    case Overlay::Menu: sheets.kind = rs::Kind::Menu; break;
    case Overlay::Text: sheets.kind = rs::Kind::Text; break;
    case Overlay::Light: sheets.kind = rs::Kind::Light; break;
    case Overlay::Chapters:
      sheets.kind = rs::Kind::Chapters;
      sheets.chapPage = std::max(0, currentTocIndex()) / rs::Sheets::kChapsPerPage;
      break;
    case Overlay::Search: sheets.kind = rs::Kind::Search; break;
    default: sheets.kind = rs::Kind::None; break;
  }
  sheetDragging = false;
  if (target == Overlay::Text) {
    fillSheetData();
    const int n = static_cast<int>(sdata.fonts.size());
    sheets.chipScroll = n > rs::Sheets::kChipsOneRow
                            ? std::clamp(std::max(0, sdata.fontIdx) / rs::Sheets::kChipsPerPage * rs::Sheets::kChipsPerPage, 0,
                                         n - rs::Sheets::kChipsPerPage)
                            : 0;
  }

  // The page is already on screen and still in the framebuffer, so paint the chrome straight onto it and push
  // one FAST refresh; requestUpdate() would re-render the whole page first.
  if (section && !pageBufferStale) {
    RenderLock lock;
    settleOverlayRefresh();
    if (previous == Overlay::None) {
      overlayPageStored = renderer.storeBwBuffer();
    } else if (overlayPageStored) {
      renderer.restoreBwBuffer(/*resyncPanelBaseline=*/false);
      overlayPageStored = renderer.storeBwBuffer();
    }
    renderOverlay();
    pushOverlayRefresh();
  } else {
    requestUpdate();
  }
}

// Repaint the open sheet over a clean copy of the page (state changed, same sheet).
void EpubReaderActivity::repaintOverlay() {
  if (section && !pageBufferStale) {
    RenderLock lock;
    settleOverlayRefresh();
    if (overlayPageStored) {
      renderer.restoreBwBuffer(/*resyncPanelBaseline=*/false);
      overlayPageStored = renderer.storeBwBuffer();
    }
    renderOverlay();
    pushOverlayRefresh();
  } else {
    requestUpdate();
  }
}

// Grayscale panels re-render to restore AA; other boards restore the B/W snapshot.
void EpubReaderActivity::closeOverlayToPage() {
  mappedInput.resetHomeButtonInput();
  if (textApplyPending) commitPendingText(true);
  overlay = Overlay::None;
  sheets.kind = rs::Kind::None;
  overlayPopup.dismiss();
  // Closing the menu or a sheet resumes automatic page turning with a fresh interval.
  lastPageTurnTime = millis();
  if (BoardConfig::isEegoA4()) pagesUntilFullRefresh = 1;
  if (!xteinkClassPanel() && overlayPageStored) {
    RenderLock lock;
    settleOverlayRefresh();
    renderer.restoreBwBuffer(/*resyncPanelBaseline=*/false);
    overlayPageStored = false;
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  discardOverlayPage();
  requestUpdate();
}

void EpubReaderActivity::renderOverlay() {
  if (!epub || !section) return;
  if (sheets.kind == rs::Kind::None) {
    sheets.kind = overlay == Overlay::Text       ? rs::Kind::Text
                  : overlay == Overlay::Light    ? rs::Kind::Light
                  : overlay == Overlay::Chapters ? rs::Kind::Chapters
                  : overlay == Overlay::Search   ? rs::Kind::Search
                                                 : rs::Kind::Menu;
  }
  fillSheetData();
  sheets.draw(renderer, sdata);
}

void EpubReaderActivity::applyTextSettingLive() {
  applyReaderTextSettings();
  discardOverlayPage();  // the stored page is laid out with the old settings
  requestUpdate();
}

// A Fonte sheet change: SETTINGS already hold the new value. Repaint only the sheet now (selection state, one small
// FAST update) and re-paginate once the taps stop: renderBook() then draws page + sheet into one FAST refresh.
void EpubReaderActivity::scheduleTextApply() {
  textApplyPending = true;
  textApplyAt = millis() + kTextApplyDebounceMs;
  reflowtiming::marks.tap = millis();
  // The "..." busy hint rides on this repaint: the commit then starts laying out at once instead of first waiting
  // for a separate hint refresh.
  sheetBusy = true;
  repaintOverlay();
  sheetBusy = false;
}

// Apply (relayout) or just persist (no relayout, e.g. leaving to Ajustes) a pending Fonte change.
void EpubReaderActivity::commitPendingText(const bool relayout, const bool hint) {
  if (!textApplyPending) return;
  textApplyPending = false;
  if (!relayout) {
    rotatePending = false;  // the reader reflows on return (appliedOrientation != SETTINGS.orientation)
    SETTINGS.saveToFile();
    return;
  }
  (void)hint;  // the "..." hint was already pushed with the tap repaint (scheduleTextApply)
  {
    const uint32_t tap = reflowtiming::marks.tap;
    reflowtiming::marks = {};
    reflowtiming::marks.tap = tap;
    reflowtiming::marks.active = true;
    reflowtiming::marks.commit = millis();
  }
  if (rotatePending) {
    // The rotated frame is 800x480: the sheet changes layout, so close it and show the page. Rotation
    // changes every pixel, so one HALF refresh (pagesUntilFullRefresh = 1) cleans the panel once instead of FAST ghosting.
    rotatePending = false;
    SETTINGS.saveToFile();
    applyOrientation(SETTINGS.orientation);
    overlay = Overlay::None;
    sheets.kind = rs::Kind::None;
    overlayPopup.dismiss();
    pagesUntilFullRefresh = 1;
    lastPageTurnTime = millis();
  }
  applyReaderTextSettings();
  reflowtiming::marks.applied = millis();
  discardOverlayPage();  // the stored page is laid out with the old settings
  requestUpdate();
}

// One size step per pinch (two for a big one): applied when the fingers lift, so the chapter re-paginates once.
void EpubReaderActivity::stepFontSize(const int steps) {
  const auto points = readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName);
  if (points.empty() || steps == 0) return;
  const int cur = snapToNearestPointSize(points, SETTINGS.fontPointSize);
  int idx = 0;
  for (size_t i = 0; i < points.size(); i++)
    if (points[i] == cur) idx = static_cast<int>(i);
  const int next = std::clamp(idx + steps, 0, static_cast<int>(points.size()) - 1);
  if (next == idx) return;  // already at the smallest / largest size
  SETTINGS.fontPointSize = points[next];
  haptic_feedback::touchAction();
  reflowtiming::marks = {};
  reflowtiming::marks.active = true;
  reflowtiming::marks.commit = millis();
  applyReaderTextSettings();
  reflowtiming::marks.applied = millis();
  requestUpdate();
}

// ElementX button map: one font-size step per mapped hold event (muse feature).
bool EpubReaderActivity::stepReaderFontSize(const int delta) {
  const auto points = readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName);
  if (points.empty()) return false;
  const int cur = snapToNearestPointSize(points, SETTINGS.fontPointSize);
  int idx = 0;
  for (size_t i = 0; i < points.size(); i++)
    if (points[i] == cur) idx = static_cast<int>(i);
  const int next = std::clamp(idx + delta, 0, static_cast<int>(points.size()) - 1);
  if (points[next] == SETTINGS.fontPointSize) return false;  // already at the limit
  SETTINGS.fontPointSize = points[next];
  applyTextSettingLive();
  return true;
}

// Value pill for the edge drags, painted over the page like the sheets are: one async FAST refresh, no page redraw.
void EpubReaderActivity::showEdgeIndicator(const char* text) {
  if (!section || pageBufferStale) return;
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  settleOverlayRefresh();
  if (overlayPageStored) renderer.restoreBwBuffer(/*resyncPanelBaseline=*/false);
  overlayPageStored = renderer.storeBwBuffer();
  rs::drawIndicator(renderer, text);
  pushOverlayRefresh();
  edgeIndicatorUp = true;
  edgeIndicatorAt = millis();
}

void EpubReaderActivity::hideEdgeIndicator() {
  discardOverlayPage();
  requestUpdate();
}

bool EpubReaderActivity::handleReaderGestures() {
  if (!section || isAtEndOfBook() || !SETTINGS.touchReaderControls || !mappedInput.hasTouch() || !usesToolbarMenu()) {
    return false;
  }
  float scale = 1.0f;
  if (mappedInput.wasPinch(scale)) {
    pendingManualTurn = 0;
    edgeGesture = ReaderUtils::EdgeLightGesture{};
    stepFontSize(scale > 1.0f ? (scale > 1.6f ? 2 : 1) : (scale < 0.6f ? -2 : -1));
    return true;
  }

  return handleEdgeLightGesture();
}

void EpubReaderActivity::runSearch() {
  searchRows.clear();
  searchDone = true;
  sheets.resultPage = 0;
  if (!section || searchQuery.empty()) return;
  const std::string q = foldWithMap(searchQuery, nullptr);
  if (q.empty()) return;
  RenderLock lock;
  const int pages = section->pageCount;
  for (int p = 0; p < pages && searchRows.size() < 30; ++p) {
    auto page = section->loadPage(p);
    if (!page) continue;
    std::string text;
    for (const auto& el : page->elements) {
      if (el->getTag() != TAG_PageLine) continue;
      const auto* block = static_cast<const PageLine*>(el.get())->getBlock();
      if (!block) continue;
      for (uint16_t w = 0; w < block->wordCount(); ++w) {
        if (!text.empty() && text.back() != ' ') text += ' ';
        text += block->wordText(w);
      }
      text += ' ';
    }
    std::vector<uint16_t> map;
    const std::string folded = foldWithMap(text, &map);
    size_t at = 0;
    while (searchRows.size() < 30 && (at = folded.find(q, at)) != std::string::npos) {
      size_t from = at > 20 ? map[at - 20] : 0;
      size_t to = std::min(text.size(), static_cast<size_t>(map[at]) + q.size() + 48);
      while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) from++;
      while (to < text.size() && (static_cast<unsigned char>(text[to]) & 0xC0) == 0x80) to++;
      rs::SearchRow row;
      row.page = p + 1;
      row.snippet = (from > 0 ? "\xE2\x80\xA6" : "") + text.substr(from, to - from);
      searchRows.push_back(std::move(row));
      at += q.size();
    }
  }
}

void EpubReaderActivity::openSearchKeyboard() {
  overlayPopup.dismiss();
  discardOverlayPage();
  {
    RenderLock lock;
    settleOverlayRefresh();
  }
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_LIBRARY_SEARCH), searchQuery, 48,
                                                           InputType::Text);
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      searchQuery = std::get<KeyboardResult>(result.data).text;
      runSearch();
    }
    requestUpdate();
  });
}

// Long-press on "Meu estilo": remember the current font + size + spacing + margins.
void EpubReaderActivity::saveMyStyle() {
  SETTINGS.myStyleValid = 1;
  SETTINGS.myStylePoint = SETTINGS.fontPointSize;
  SETTINGS.myStyleSpacing = SETTINGS.lineSpacing;
  SETTINGS.myStyleMargin = SETTINGS.screenMargin;
  strncpy(SETTINGS.myStyleFont, SETTINGS.sdFontFamilyName, sizeof(SETTINGS.myStyleFont) - 1);
  SETTINGS.myStyleFont[sizeof(SETTINGS.myStyleFont) - 1] = '\0';
  SETTINGS.saveToFile();
}

void EpubReaderActivity::applySheetAction(const rs::Hit& hit, const int x) {
  using rs::Act;
  const auto setAuto = [this](int idx) {
    if (idx <= 0) {
      automaticPageTurnActive = false;
    } else {
      pageTurnDuration = static_cast<unsigned long>(kAutoSeconds[idx]) * 1000UL;
      lastPageTurnTime = millis();
      automaticPageTurnActive = true;
    }
  };
  const auto pointsNow = [this] { return readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName); };
  const auto setPointSize = [this](const std::vector<uint8_t>& points, int want) {
    SETTINGS.fontPointSize = snapToNearestPointSize(points, static_cast<uint8_t>(std::clamp(want, 1, 255)));
  };
  switch (hit.act) {
    case Act::Library:
      commitPendingText(false);
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      activityManager.goToLibrary();
      return;
    case Act::OpenText: openOverlay(Overlay::Text); return;
    case Act::OpenLight: openOverlay(Overlay::Light); return;
    case Act::OpenChapters: openOverlay(Overlay::Chapters); return;
    case Act::OpenSearch: openOverlay(Overlay::Search); return;
    case Act::Bookmark:
      addBookmark();  // toggles; requestUpdate() redraws page + menu with the new state
      return;
    case Act::Close: closeOverlayToPage(); return;
    case Act::Font: {
      const auto& families = sdFontSystem.registry().getFamilies();
      constexpr int base = 1;  // same chip order as fillSheetData(): built-in first
      if (hit.v == 0) {
        SETTINGS.fontFamily = CrossPointSettings::NOTOSANS;
        SETTINGS.sdFontFamilyName[0] = '\0';
      } else if (hit.v - base >= 0 && hit.v - base < static_cast<int>(families.size())) {
        const int fi = sheetFamilyOrder(families)[hit.v - base];
        strncpy(SETTINGS.sdFontFamilyName, families[fi].name.c_str(), sizeof(SETTINGS.sdFontFamilyName) - 1);
        SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
      } else {
        return;
      }
      setPointSize(pointsNow(), SETTINGS.fontPointSize);
      scheduleTextApply();
      return;
    }
    case Act::SizeMinus:
    case Act::SizePlus: {
      const auto points = pointsNow();
      const int cur = snapToNearestPointSize(points, SETTINGS.fontPointSize);
      int idx = 0;
      for (size_t i = 0; i < points.size(); i++)
        if (points[i] == cur) idx = static_cast<int>(i);
      const int dir = hit.act == Act::SizePlus ? 1 : -1;
      const int last = std::max(0, static_cast<int>(points.size()) - 1);
      if (hit.v == 10 && !points.empty()) {
        // "-" / "+" beside the slider: 10 % of the default size per step, at least one font size.
        // Steps follow the 10 % grid (100, 110, 120 ...), rounded to the nearest whole font size.
        constexpr int kDef = CrossPointSettings::DEFAULT_FONT_POINT_SIZE;
        const int pctNow = cur * 100 / kDef;
        const int target = std::clamp((pctNow + 5) / 10 * 10 + dir * 10, 70, 220);
        const int want = (target * kDef + 50) / 100;
        int next = snapToNearestPointSize(points, static_cast<uint8_t>(std::clamp(want, 1, 255)));
        if (next == cur) next = points[std::clamp(idx + dir, 0, last)];
        SETTINGS.fontPointSize = next;
        scheduleTextApply();
        return;
      }
      idx = std::clamp(idx + dir, 0, last);
      if (!points.empty()) SETTINGS.fontPointSize = points[idx];
      scheduleTextApply();
      return;
    }
    case Act::SizeSlider: {
      const int pct = 70 + rs::Sheets::permille(hit, x) * 150 / 1000;
      setPointSize(pointsNow(), CrossPointSettings::DEFAULT_FONT_POINT_SIZE * pct / 100);
      scheduleTextApply();
      return;
    }
    case Act::Spacing:
      // Compacto 1.1 / Normal 1.3 / Amplo 1.6 line heights (the default 1.2 reads as Compacto).
      SETTINGS.lineSpacing = hit.v == 0 ? CrossPointSettings::LINE_SPACING_110
                                        : (hit.v == 1 ? CrossPointSettings::LINE_SPACING_130
                                                      : CrossPointSettings::LINE_SPACING_160);
      scheduleTextApply();
      return;
    case Act::Align:
      SETTINGS.paragraphAlignment = hit.v == 0 ? CrossPointSettings::LEFT_ALIGN
                                               : (hit.v == 1 ? CrossPointSettings::CENTER_ALIGN
                                                             : CrossPointSettings::JUSTIFIED);
      scheduleTextApply();
      return;
    case Act::Margin:
      SETTINGS.screenMargin = rs::marginSetting(hit.v);
      scheduleTextApply();
      return;
    case Act::Bionic:
      // Leitura biônica drives the bionic render engine; the stock Focus mode is cleared (they are exclusive), and a
      // book still on Focus can be switched off from here.
      if (SETTINGS.bionicReadingEnabled || SETTINGS.focusReadingEnabled) {
        SETTINGS.bionicReadingEnabled = 0;
      } else {
        SETTINGS.bionicReadingEnabled = 1;
      }
      SETTINGS.focusReadingEnabled = 0;
      scheduleTextApply();
      return;
    case Act::Auto:
      setAuto(hit.v);
      repaintOverlay();
      return;
    case Act::Rot:
      if (hit.v != SETTINGS.orientation) {
        applyOrientation(static_cast<uint8_t>(hit.v));
        discardOverlayPage();
        requestUpdate();
      }
      return;
    case Act::RotStep:
      // Debounced like the other Fonte options: only the final orientation is applied (see commitPendingText).
      SETTINGS.orientation = (SETTINGS.orientation + 1) % CrossPointSettings::ORIENTATION_COUNT;
      rotatePending = true;
      scheduleTextApply();
      return;
    case Act::RotAuto:
      return;  // no automatic rotation sensor use in this firmware
    case Act::Preset: {
      struct Preset { int pct; uint8_t spacing, align, margin; };
      static constexpr Preset kPresets[] = {
          {100, CrossPointSettings::LINE_SPACING_130, CrossPointSettings::JUSTIFIED, 15},
          {89, CrossPointSettings::LINE_SPACING_110, CrossPointSettings::LEFT_ALIGN, 5},
          {200, CrossPointSettings::LINE_SPACING_160, CrossPointSettings::LEFT_ALIGN, 30},
      };
      if (hit.v < 0 || hit.v >= 3) return;
      const Preset& pr = kPresets[hit.v];
      setPointSize(pointsNow(), CrossPointSettings::DEFAULT_FONT_POINT_SIZE * pr.pct / 100);
      SETTINGS.lineSpacing = pr.spacing;
      SETTINGS.paragraphAlignment = pr.align;
      SETTINGS.screenMargin = pr.margin;
      scheduleTextApply();
      return;
    }
    case Act::TextPage:
      sheets.textPage = hit.v != 0 ? 1 : 0;
      sheets.focus = mappedInput.hasTouch() ? -1 : 0;
      repaintOverlay();
      return;
    case Act::Style: {
      if (hit.v == rs::kMyStyle) {
        if (!SETTINGS.myStyleValid) return;  // nothing saved yet: long-press saves the current style
        if (SETTINGS.myStyleFont[0] == '\0') {
          SETTINGS.fontFamily = CrossPointSettings::NOTOSANS;
          SETTINGS.sdFontFamilyName[0] = '\0';
        } else {
          strncpy(SETTINGS.sdFontFamilyName, SETTINGS.myStyleFont, sizeof(SETTINGS.sdFontFamilyName) - 1);
          SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
        }
        setPointSize(pointsNow(), SETTINGS.myStylePoint);
        SETTINGS.lineSpacing = SETTINGS.myStyleSpacing;
        SETTINGS.screenMargin = SETTINGS.myStyleMargin;
      } else if (hit.v >= 0 && hit.v < rs::kStylePresetCount) {
        const rs::StylePreset& pr = rs::kStylePresets[hit.v];
        setPointSize(pointsNow(), CrossPointSettings::DEFAULT_FONT_POINT_SIZE * pr.pct / 100);  // size only
      } else {
        return;
      }
      scheduleTextApply();
      return;
    }
    case Act::Classic:
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      openReaderMenuList();
      return;
    case Act::More:
      commitPendingText(false);
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      activityManager.goToSettings(SettingsSection::Reader);  // Ajustes > Leitura: rotation, layout, images ...
      return;
    case Act::ListPage:
      if (sheets.turnListPage(hit.v, chapterCountForSheet(), static_cast<int>(searchRows.size()))) repaintOverlay();
      return;
    case Act::ChipPage:
      sheets.chipScroll = std::max(0, sheets.chipScroll + hit.v * rs::Sheets::kChipsPerPage);
      repaintOverlay();
      return;
    case Act::BackLibrary:
      commitPendingText(false);
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      activityManager.goToLibrary();
      return;
    case Act::LightOn: {
      const bool on = !Frontlight.isOn();
      Frontlight.setOn(on);
      SETTINGS.frontlightOn = on ? 1 : 0;
      SETTINGS.saveToFile();
      repaintOverlay();
      return;
    }
    case Act::Dark:
      SETTINGS.screenInverted = SETTINGS.screenInverted == 0 ? 1 : 0;
      SETTINGS.saveToFile();
      discardOverlayPage();
      requestUpdate();
      return;
    case Act::Brightness: {
      const int v = std::clamp(rs::Sheets::permille(hit, x) / 10, 1, 100);
      Frontlight.setBrightness(static_cast<uint8_t>(v));
      if (!Frontlight.isOn()) Frontlight.setOn(true);
      SETTINGS.frontlightBrightness = static_cast<uint8_t>(v);
      SETTINGS.frontlightOn = 1;
      SETTINGS.saveToFile();
      repaintOverlay();
      return;
    }
    case Act::Warmth: {
      const int v = std::clamp(rs::Sheets::permille(hit, x) / 10, 0, 100);
      Frontlight.setWarmth(static_cast<uint8_t>(v));
      SETTINGS.frontlightWarmth = static_cast<uint8_t>(v);
      SETTINGS.saveToFile();
      repaintOverlay();
      return;
    }
    case Act::Chapter: {
      const int spine = epub->getSpineIndexForTocIndex(hit.v);
      if (spine < 0) return;
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      lastPageTurnTime = millis();
      if (spine != currentSpineIndex) {
        RenderLock lock;
        clearDeferredReposition();
        nextPageNumber = 0;
        currentSpineIndex = spine;
        section.reset();
      } else if (section) {
        RenderLock lock;
        section->currentPage = 0;
      }
      requestUpdate();
      return;
    }
    case Act::GoSlider:
      sheets.goPct = rs::Sheets::permille(hit, x) / 10;
      repaintOverlay();
      return;
    case Act::GoApply: {
      const int pctTarget = sheets.goPct >= 0 ? sheets.goPct : sdata.bookPct;
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      lastPageTurnTime = millis();
      jumpToPercent(pctTarget);
      requestUpdate();
      return;
    }
    case Act::SearchInput: openSearchKeyboard(); return;
    case Act::SearchGo:
      if (searchQuery.empty()) {
        openSearchKeyboard();
      } else {
        runSearch();
        repaintOverlay();
      }
      return;
    case Act::SearchResult: {
      if (hit.v < 0 || hit.v >= static_cast<int>(searchRows.size()) || !section) return;
      const int page = std::clamp(searchRows[hit.v].page - 1, 0, std::max(0, static_cast<int>(section->pageCount) - 1));
      overlay = Overlay::None;
      sheets.kind = rs::Kind::None;
      discardOverlayPage();
      lastPageTurnTime = millis();
      {
        RenderLock lock;
        section->currentPage = page;
      }
      requestUpdate();
      return;
    }
    default: return;
  }
}

void EpubReaderActivity::handleOverlayInput() {
  using rs::Act;
  using B = MappedInputManager::Button;
  if (!epub) return;

  // Touch: a finger-down drag is tracked; the release decides slider / scroll, a plain tap dispatches the hit.
  int hx = 0, hy = 0;
  // "Meu estilo": long-press saves the current font + size + spacing + margins.
  if (sheets.kind == rs::Kind::Text) {
    int lx = 0, ly = 0;
    if (mappedInput.wasScreenLongPress(lx, ly)) {
      const rs::Hit lh = sheets.hit(lx, ly);
      if (lh.act == Act::Style && lh.v == rs::kMyStyle) {
        haptic_feedback::touchAction();
        saveMyStyle();
        sheetDragging = false;
        repaintOverlay();
        return;
      }
    }
  }
  const bool touching = mappedInput.isScreenTouchHeld(hx, hy);
  // Fonte sheet: the taps stopped for kTextApplyDebounceMs -> re-paginate once and redraw page + sheet together.
  if (textApplyPending && !touching && millis() >= textApplyAt) {
    commitPendingText(true, true);
    return;
  }
  if (touching) {
    if (!sheetDragging) {
      sheetDragging = true;
      sliderLiveX = -1;
      dragStartX = hx;
      dragStartY = hy;
      dragHit = sheets.hit(hx, hy);
      // Instant tap feedback (central ExUi helper): pressed control inverted + one FAST refresh. Not on sliders,
      // the repeating A-/A+ steppers, text input or the sheet body.
      switch (dragHit.act) {
        case rs::Act::None: case rs::Act::Panel: case rs::Act::SizeSlider: case rs::Act::Brightness:
        case rs::Act::Warmth: case rs::Act::GoSlider: case rs::Act::SizeMinus: case rs::Act::SizePlus:
        case rs::Act::SearchInput: break;
        default:
          {
            int prad = 16;
            const ex::Box pb = rs::pressBoxOf(dragHit, prad);
            sheetPressShown = ex::pressFlash(renderer, pb, prad);
          }
      }
    }
    dragLastX = hx;
    dragLastY = hy;
    // Size slider: the thumb follows the finger live (repainting only the sheet, throttled to the panel's FAST
    // refresh), the book reflows once, debounced, after the release (scheduleTextApply / commitPendingText).
    if (sheets.kind == rs::Kind::Text && dragHit.act == Act::SizeSlider && std::abs(hx - dragStartX) >= 6) {
      const unsigned long now = millis();
      if (hx != sliderLiveX && now - sliderLiveAt >= 140) {
        sliderLiveX = hx;
        sliderLiveAt = now;
        applySheetAction(dragHit, hx);
      }
    }
    // Holding A- / A+ auto-repeats: ~300 ms first, then every ~150 ms; the chapter reflows once after the release.
    if (sheets.kind == rs::Kind::Text && (dragHit.act == Act::SizeMinus || dragHit.act == Act::SizePlus) &&
        sheets.hit(hx, hy).act == dragHit.act) {
      const unsigned long now = millis();
      if (!sizeRepeatArmed) {
        sizeRepeatArmed = true;
        sizeRepeatAt = now + 300;
      } else if (now >= sizeRepeatAt) {
        sizeRepeatFired = true;
        sizeRepeatAt = now + 150;
        applySheetAction(dragHit, 0);
      }
    }
    return;
  }
  bool consumed = false;
  const bool repeatFired = sizeRepeatFired;
  sizeRepeatArmed = false;
  sizeRepeatFired = false;
  if (sheetDragging) {
    sheetDragging = false;
    if (sheetPressShown) {
      sheetPressShown = false;
      int ux = 0, uy = 0;
      if (!mappedInput.wasScreenTapped(ux, uy)) repaintOverlay();  // finger slid off: restore the control
    }
    if (repeatFired) return;  // the release of a held A-/A+ is not a tap
    const int dy = dragStartY - dragLastY;
    const bool slider = dragHit.act == Act::SizeSlider || dragHit.act == Act::Brightness ||
                        dragHit.act == Act::Warmth || dragHit.act == Act::GoSlider;
    if (slider && std::abs(dragLastX - dragStartX) >= 6) {
      applySheetAction(dragHit, dragLastX);
      return;
    }
    const int dx = dragStartX - dragLastX;
    const bool listSheet = sheets.kind == rs::Kind::Chapters || sheets.kind == rs::Kind::Search;
    if (listSheet && ((std::abs(dy) >= 24 && std::abs(dy) > std::abs(dx)) || (std::abs(dx) >= 40 && std::abs(dx) > std::abs(dy)))) {
      // Whole-page paging: swipe up / left = next page.
      const int dir = (std::abs(dy) > std::abs(dx) ? dy : dx) > 0 ? 1 : -1;
      if (sheets.turnListPage(dir, chapterCountForSheet(), static_cast<int>(searchRows.size()))) repaintOverlay();
      return;
    }
    if (dy <= -40 && -dy > 2 * std::abs(dx) && sheets.kind == rs::Kind::Text) {
      closeOverlayToPage();  // swipe the sheet down
      return;
    }
    consumed = false;
  }
  int tx = 0, ty = 0;
  if (!consumed && mappedInput.wasScreenTapped(tx, ty)) {
    haptic_feedback::touchAction();
    const rs::Hit hit = sheets.hit(tx, ty);
    if (hit.act == Act::None) {
      closeOverlayToPage();  // tap outside the menu / sheet
    } else if (hit.act != Act::Panel) {
      applySheetAction(hit, tx);
    }
    return;
  }

  // Physical keys. Fonte sheet: the page keys are A+ / A- (hold = auto-repeat, one reflow after the release).
  bool pageKeyUsed = false;
  if (sheets.kind == rs::Kind::Text) {
    const bool fwd = mappedInput.isPressed(B::PageForward), back = mappedInput.isPressed(B::PageBack);
    if (mappedInput.wasReleased(B::PageForward) || mappedInput.wasReleased(B::PageBack)) pageKeyUsed = true;
    if (fwd || back) {
      pageKeyUsed = true;
      rs::Hit h;
      h.act = fwd ? Act::SizePlus : Act::SizeMinus;
      const unsigned long now = millis();
      if (mappedInput.wasPressed(B::PageForward) || mappedInput.wasPressed(B::PageBack)) {
        keyRepeatAt = now + 300;
        applySheetAction(h, 0);
      } else if (now >= keyRepeatAt) {
        keyRepeatAt = now + 150;
        applySheetAction(h, 0);
      }
    }
  }
  if (mappedInput.wasReleased(B::Back)) {
    if (sheets.kind == rs::Kind::Text && sheets.textPage == 1) {
      sheets.textPage = 0;
      sheets.focus = 0;
      repaintOverlay();
      return;
    }
    if (sheets.kind != rs::Kind::Menu && sheets.kind != rs::Kind::None && sheets.kind != rs::Kind::Search) {
      openOverlay(Overlay::Menu);
    } else {
      closeOverlayToPage();
    }
    return;
  }
  const bool left = !pageKeyUsed && mappedInput.wasReleased(B::Left), right = !pageKeyUsed && mappedInput.wasReleased(B::Right);
  const bool up = !pageKeyUsed && mappedInput.wasReleased(B::Up), down = !pageKeyUsed && mappedInput.wasReleased(B::Down);
  const bool confirm = mappedInput.wasReleased(B::Confirm);
  switch (sheets.kind) {
    case rs::Kind::Menu: {
      static const Act acts[7] = {Act::Library,      Act::OpenText,   Act::OpenLight, Act::Bookmark,
                                  Act::OpenChapters, Act::OpenSearch, Act::Classic};
      if (left || right || up || down) {
        int f = sheets.focus < 0 ? 0 : sheets.focus;
        if (right) f = (f + 1) % 7;
        if (left) f = (f + 6) % 7;
        // Top row 4 tiles (0..3) over bottom row 3 tiles (4..6).
        static const int kDown[4] = {4, 5, 5, 6}, kUp[3] = {0, 1, 3};
        if (down && f < 4) f = kDown[f];
        else if (up && f >= 4) f = kUp[f - 4];
        sheets.focus = f;
        repaintOverlay();
      } else if (confirm) {
        rs::Hit h;
        h.act = acts[sheets.focus < 0 ? 0 : sheets.focus];
        applySheetAction(h, 0);
      }
      break;
    }
    case rs::Kind::Light: {
      int b = std::max<int>(1, Frontlight.brightness()), w = Frontlight.warmth();
      if (up || down) {
        b = std::clamp(b + (up ? 10 : -10), 1, 100);
        Frontlight.setBrightness(static_cast<uint8_t>(b));
        SETTINGS.frontlightBrightness = static_cast<uint8_t>(b);
        SETTINGS.saveToFile();
        repaintOverlay();
      } else if (left || right) {
        w = std::clamp(w + (right ? 10 : -10), 0, 100);
        Frontlight.setWarmth(static_cast<uint8_t>(w));
        SETTINGS.frontlightWarmth = static_cast<uint8_t>(w);
        SETTINGS.saveToFile();
        repaintOverlay();
      } else if (confirm) {
        rs::Hit h;
        h.act = Act::LightOn;
        applySheetAction(h, 0);
      }
      break;
    }
    case rs::Kind::Text: {
      const int n = sheets.focusCount();
      if (n > 0 && (left || right || up || down)) {
        int f = sheets.focus < 0 ? 0 : std::min(sheets.focus, n - 1);
        if (sheets.focus >= 0) f = (right || down) ? (f + 1) % n : (f + n - 1) % n;
        sheets.focus = f;
        repaintOverlay();
      } else if (confirm && sheets.focus >= 0) {
        {
          const rs::Hit fh = sheets.focusHit(sheets.focus);
          if (fh.box.w > 0 && fh.act != rs::Act::SizeSlider) {
            int prad = 16;
            const ex::Box pb = rs::pressBoxOf(fh, prad);
            ex::pressFlash(renderer, pb, prad);
          }
        }
        applySheetAction(sheets.focusHit(sheets.focus), 0);
      }
      break;
    }
    case rs::Kind::Chapters: {
      if (up || down || left || right) {
        if (sheets.turnListPage((down || right) ? 1 : -1, chapterCountForSheet(), 0)) repaintOverlay();
      }
      break;
    }
    case rs::Kind::Search:
      if (confirm) openSearchKeyboard();
      else if (up || down || left || right) {
        if (sheets.turnListPage((down || right) ? 1 : -1, 0, static_cast<int>(searchRows.size()))) repaintOverlay();
      }
      break;
    default: break;
  }
}

// First paint of the option picker over the panel (and highlight repaints).
// The dialog draws over the current framebuffer without clearing; erasing it
// on dismissal is the popup gate's restore in handleOverlayInput().
void EpubReaderActivity::paintOverlayPopup() {
  RenderLock lock;
  settleOverlayRefresh();
  overlayPopup.render(renderer);
  pushOverlayRefresh();
}

// Text block size for the current orientation and margin (same geometry renderBook() lays the page out with).
void EpubReaderActivity::currentViewport(uint16_t& w, uint16_t& h) const {
  const int side = rs::sideMarginPx(SETTINGS.screenMargin);
  w = static_cast<uint16_t>(renderer.getScreenWidth() - 2 * side);
  h = static_cast<uint16_t>(renderer.getScreenHeight() - rs::kTextTop - rs::kTextBottomMargin);
}

// Every setting the page layout depends on, before font ids are resolved (family name + point size instead).
uint32_t EpubReaderActivity::textSettingsKey() const {
  uint16_t w, h;
  currentViewport(w, h);
  ReaderRenderSpec spec = SETTINGS.readerRenderSpec(w, h);
  spec.fontId = 0;
  uint32_t k = Section::layoutKeyFor(spec);
  const auto mix = [&k](const uint32_t v) {
    k ^= v;
    k *= 16777619U;
  };
  mix(SETTINGS.fontFamily);
  mix(SETTINGS.fontPointSize);
  for (const char* c = SETTINGS.sdFontFamilyName; *c; ++c) mix(static_cast<uint8_t>(*c));
  return k == 0 ? 1 : k;
}

void EpubReaderActivity::applyReaderTextSettings() {
  {
    // Taps that end on the layout already on screen (A+ then A-, a slider dragged back) need no re-pagination.
    // Compared on the raw settings: an SD font's id only changes once ensureLoaded() has loaded the new size.
    RenderLock lock;
    if (section && sectionSettingsKey != 0 && sectionSettingsKey == textSettingsKey()) {
      lock.unlock();
      SETTINGS.saveToFile();
      return;
    }
  }
  styleReflowPending = true;
  {
    RenderLock lock;
    if (section) {
      rememberCurrentContentOffset();
      cachedSpineIndex = currentSpineIndex;
      cachedChapterTotalPageCount = section->pageCount;
      nextPageNumber = section->currentPage;
    }
    // Release the old parser and page table before settings serialization needs heap.
    section.reset();  // force re-pagination with the new settings
  }
  SETTINGS.saveToFile();
  // (Re)load or unload the selected SD-card font for the current family/size.
  // The reader otherwise only loads SD fonts on book open, so without this an
  // in-reader font change wouldn't take effect until re-opening the book.
  // Locked because the render task can load or unload SD font variants too.
  RenderLock lock;
  sdFontSystem.ensureLoaded(renderer);
}

void EpubReaderActivity::navigateToHref(const std::string& hrefStr, const bool savePosition) {
  if (!epub) return;

  std::string anchor;
  const auto hashPos = hrefStr.find('#');
  if (hashPos != std::string::npos && hashPos + 1 < hrefStr.size()) {
    anchor = hrefStr.substr(hashPos + 1);
  }

  bool sameFile = !hrefStr.empty() && hrefStr[0] == '#';
  int targetSpineIndex = sameFile ? currentSpineIndex : epub->resolveHrefToSpineIndex(hrefStr);

  if (targetSpineIndex < 0) {
    LOG_DBG("ERS", "Could not resolve href: %s", hrefStr.c_str());
    return;
  }

  if (savePosition) {
    // Full: drop the oldest entry so Back always returns from the newest jump.
    if (footnoteDepth == MAX_FOOTNOTE_DEPTH) {
      std::copy(savedPositions + 1, savedPositions + MAX_FOOTNOTE_DEPTH, savedPositions);
      footnoteDepth--;
    }
    // A child screen (menu, footnote list) may have released the section;
    // nextPageNumber then holds the page it was on.
    const int page = section ? section->currentPage : nextPageNumber;
    savedPositions[footnoteDepth] = {currentSpineIndex, page};
    footnoteDepth++;
    LOG_DBG("ERS", "Saved position [%d]: spine %d, page %d", footnoteDepth, currentSpineIndex, page);
  }

  {
    RenderLock lock;
    clearDeferredReposition();
    pendingAnchor = std::move(anchor);
    currentSpineIndex = targetSpineIndex;
    nextPageNumber = 0;
    section.reset();
  }
  // Restart the auto-turn interval after the jump.
  lastPageTurnTime = millis();
  requestUpdate();
  LOG_DBG("ERS", "Navigated to spine %d for href: %s", targetSpineIndex, hrefStr.c_str());
}

void EpubReaderActivity::saveLinkStack() const {
  // [depth] then depth x (spine u16 LE, page u16 LE)
  uint8_t data[1 + MAX_FOOTNOTE_DEPTH * 4];
  size_t size = 0;
  data[size++] = static_cast<uint8_t>(footnoteDepth);
  for (int i = 0; i < footnoteDepth; i++) {
    const SavedPosition& pos = savedPositions[i];
    data[size++] = pos.spineIndex & 0xFF;
    data[size++] = (pos.spineIndex >> 8) & 0xFF;
    data[size++] = pos.pageNumber & 0xFF;
    data[size++] = (pos.pageNumber >> 8) & 0xFF;
  }
  HalFile f;
  if (!Storage.openFileForWrite("ERS", epub->getCachePath() + "/links.bin", f)) return;
  if (f.write(data, size) != size) LOG_ERR("ERS", "Failed to write link stack");
}

void EpubReaderActivity::loadLinkStack() {
  const std::string path = epub->getCachePath() + "/links.bin";
  if (!Storage.exists(path.c_str())) return;
  {
    HalFile f;
    uint8_t data[1 + MAX_FOOTNOTE_DEPTH * 4];
    if (Storage.openFileForRead("ERS", path, f)) {
      const int size = f.read(data, sizeof(data));
      const int depth = size > 0 ? data[0] : 0;
      if (depth >= 1 && depth <= MAX_FOOTNOTE_DEPTH && size == 1 + depth * 4) {
        const int spineCount = epub->getSpineItemsCount();
        bool valid = true;
        for (int i = 0; i < depth; i++) {
          const uint8_t* p = data + 1 + i * 4;
          savedPositions[i] = {p[0] | (p[1] << 8), p[2] | (p[3] << 8)};
          valid = valid && savedPositions[i].spineIndex < spineCount;
        }
        if (valid) {
          footnoteDepth = depth;
          LOG_DBG("ERS", "Loaded link stack, depth %d", depth);
        }
      }
    }
  }
  // Consumed once: a later exit rewrites it, and an unclean shutdown must not
  // resurrect a stale stack.
  Storage.remove(path.c_str());
}

void EpubReaderActivity::restoreSavedPosition() {
  if (footnoteDepth <= 0) return;
  footnoteDepth--;
  const auto& pos = savedPositions[footnoteDepth];
  LOG_DBG("ERS", "Restoring position [%d]: spine %d, page %d", footnoteDepth, pos.spineIndex, pos.pageNumber);

  {
    RenderLock lock;
    clearDeferredReposition();
    currentSpineIndex = pos.spineIndex;
    nextPageNumber = pos.pageNumber;
    section.reset();
  }
  // Restart the auto-turn interval after the jump.
  lastPageTurnTime = millis();
  requestUpdate();
}

void EpubReaderActivity::loadCachedBookmarks() {
  cachedBookmarks.clear();
  if (!epub) {
    currentPageBookmarked = false;
    return;
  }

  BookmarkFile::load(epub->getPath(), cachedBookmarks);
  updateBookmarkFlag();
}

void EpubReaderActivity::addBookmark() {
  if (!section || !epub) return;
  LOG_DBG("ERS", "Toggle bookmark at spine %d, page %d", currentSpineIndex, section ? section->currentPage : -1);
  int currentPage;
  int pageCount;
  {
    RenderLock lock;
    pageCount = section->estimatedTotalPages();
    currentPage = section->currentPage;
  }

  SavedProgressPosition progress = ProgressMapper::toSavedProgress(epub, getCurrentPosition());
  const ProgressRange pageRange = getPageProgressRange(epub, currentSpineIndex, currentPage, pageCount);

  const size_t bookmarkCountBeforeToggle = cachedBookmarks.size();
  cachedBookmarks.erase(std::remove_if(cachedBookmarks.begin(), cachedBookmarks.end(),
                                       [&](const BookmarkEntry& b) {
                                         return bookmarkMatchesProgress(b, currentSpineIndex, currentPage, pageCount,
                                                                        pageRange);
                                       }),
                        cachedBookmarks.end());
  if (cachedBookmarks.size() != bookmarkCountBeforeToggle) {
    bookmarkRemoved = true;
    currentPageBookmarked = false;
  } else {
    std::string pageText;
    if (currentPage >= 0 && currentPage < pageCount) {
      pageText = section->getTextFromSectionFile();
    }
    BookmarkEntry entry;
    entry.percentage = progress.percentage;
    entry.xpath = progress.xpath;
    entry.summary = BookmarkUtil::sanitizeBookmarkSummary(pageText);
    entry.computedSpineIndex = currentSpineIndex;
    entry.computedChapterPageCount = pageCount;
    entry.computedChapterProgress = currentPage;
    const std::optional<uint32_t> offset =
        currentPageVisibleOffset.has_value() ? currentPageVisibleOffset
        : (currentPage >= 0 && currentPage < section->pageCount)
            ? section->getVisibleTextOffsetForPage(static_cast<uint16_t>(currentPage))
            : std::nullopt;
    if (offset.has_value()) {
      entry.visibleTextOffset = *offset;
      entry.hasVisibleTextOffset = true;
    }
    cachedBookmarks.insert(cachedBookmarks.begin(), entry);
    bookmarkRemoved = false;
    currentPageBookmarked = true;
  }

  if (!BookmarkFile::save(epub->getPath(), cachedBookmarks)) {
    LOG_ERR("ERS", "Failed to save bookmarks");
  }
  requestUpdate();
}

void EpubReaderActivity::updateBookmarkFlag() {
  if (!section || !epub || cachedBookmarks.empty()) {
    currentPageBookmarked = false;
    return;
  }
  const int pageCount = section->estimatedTotalPages();
  const ProgressRange pageRange = getPageProgressRange(epub, currentSpineIndex, section->currentPage, pageCount);
  currentPageBookmarked = std::any_of(cachedBookmarks.begin(), cachedBookmarks.end(), [&](const BookmarkEntry& b) {
    return bookmarkMatchesProgress(b, currentSpineIndex, section->currentPage, pageCount, pageRange);
  });
}

ScreenshotInfo EpubReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Epub;
  if (epub) {
    snprintf(info.title, sizeof(info.title), "%s", epub->getTitle().c_str());
    info.spineIndex = currentSpineIndex;
  }
  // With the section released (reader left from the chapter list), the saved position stands in.
  const ChapterPosition position = chapterPosition();
  if (section || position.hasTotal()) {
    info.currentPage = position.displayPage();
    info.totalPages = position.totalPages;
    if (epub && epub->getBookSize() > 0 && position.hasTotal()) {
      info.progressPercent = bookPercentFor(position);
      // 100 only on the last page of a fully laid-out chapter: rounding must not
      // report a long book finished early. Without the section that is unknown.
      const bool lastPage = section && currentSpineIndex == epub->getSpineItemsCount() - 1 && !section->isBuilding() &&
                            !section->isPartial() && position.displayPage() >= position.totalPages;
      const float chapterEnd = static_cast<float>(position.displayPage()) / static_cast<float>(position.totalPages);
      const int endPct = static_cast<int>(epub->calculateProgress(currentSpineIndex, chapterEnd) * 100.0f);
      info.endProgressPercent = lastPage ? 100 : std::clamp(endPct, 0, 99);
    }
  }
  if (isAtEndOfBook()) info.endProgressPercent = 100;
  return info;
}

int EpubReaderActivity::getProgressBasisPoints() const {
  if (isAtEndOfBook()) return 10000;
  if (!epub || !section || epub->getBookSize() == 0) return getProgressPercent() * 100;
  const int totalPages = section->estimatedTotalPages();
  if (totalPages <= 0) return getProgressPercent() * 100;
  const float chapterProgress = static_cast<float>(section->currentPage) / static_cast<float>(totalPages);
  const int basisPoints =
      static_cast<int>(epub->calculateProgress(currentSpineIndex, chapterProgress) * 10000.0f + 0.5f);
  return std::clamp(basisPoints, 0, 10000);
}

CrossPointPosition EpubReaderActivity::getCurrentPosition() const {
  const int currentPage = section ? section->currentPage : nextPageNumber;
  const int totalPages = section ? section->estimatedTotalPages() : cachedChapterTotalPageCount;
  std::optional<uint16_t> paragraphIndex;
  if (section && currentPage >= 0 && currentPage < section->pageCount) {
    const uint16_t paragraphPage =
        currentPage > 0 ? static_cast<uint16_t>(currentPage - 1) : static_cast<uint16_t>(currentPage);
    if (const auto pIdx = section->getParagraphIndexForPage(paragraphPage)) {
      paragraphIndex = *pIdx;
    }
  }

  CrossPointPosition localPos = {currentSpineIndex, currentPage, totalPages};
  localPos.hasResolvedSpineIndex = true;
  localPos.hasMappedPage = true;
  if (section && currentPage >= 0 && currentPage < section->pageCount) {
    if (const auto offset = section->getVisibleTextOffsetForPage(static_cast<uint16_t>(currentPage))) {
      localPos.visibleTextOffset = *offset;
      localPos.hasVisibleTextOffset = true;
    }
  }
  if (paragraphIndex.has_value()) {
    localPos.paragraphIndex = *paragraphIndex;
    localPos.hasParagraphIndex = true;
  }
  return localPos;
}

// Boards without a Home key map a bottom-edge swipe up to Home. The reader claims the bottom-band swipe for the
// text sheet first (the manager asks before the reader's own loop runs).
bool EpubReaderActivity::handleHomeGesture() {
  if (!SETTINGS.touchReaderControls || !mappedInput.wasBottomSheetSwipe()) return false;
  if (overlay == Overlay::None && usesToolbarMenu() && section) {
    haptic_feedback::touchAction();
    pendingManualTurn = 0;
    openOverlay(Overlay::Text);
  }
  return true;  // swallowed (also while an overlay is up: it must not exit the book)
}
