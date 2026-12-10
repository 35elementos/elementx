#include "ReaderActivity.h"

#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <KOReaderDocumentId.h>
#include <Memory.h>
#include <TrustedTime.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdio>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "EpubReaderActivity.h"
#include "ReaderUtils.h"
#include "RecentBooksStore.h"
#include "SdCardFontSystem.h"
#include "XtcReaderActivity.h"
#include "util/PluginEvents.h"

ReaderActivity::ReaderActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                               std::string bookPath, const bool allowFastInitialRefresh)
    : Activity(name, renderer, mappedInput), bookPath(std::move(bookPath)) {
  if (allowFastInitialRefresh) {
    const int refreshFrequency = SETTINGS.getRefreshFrequency();
    pagesUntilFullRefresh = refreshFrequency > 1 ? refreshFrequency : 2;
  }
}

std::unique_ptr<ReaderActivity> ReaderActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                       std::string path, const bool allowFastInitialRefresh) {
  // ActivityManager requires heap ownership; each branch allocates exactly one screen-lifetime object.
  std::unique_ptr<ReaderActivity> activity;
  if (FsHelpers::hasXtcExtension(path)) {
    activity = makeUniqueNoThrow<XtcReaderActivity>(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  } else {
    activity = makeUniqueNoThrow<EpubReaderActivity>(renderer, mappedInput, std::move(path), allowFastInitialRefresh);
  }

  if (!activity) {
    LOG_ERR("READER", "OOM: reader activity");
  }
  return activity;
}

void ReaderActivity::applyInitialOrientation() { ReaderUtils::applyOrientation(renderer, SETTINGS.orientation); }

void ReaderActivity::disableFastInitialRefresh() { pagesUntilFullRefresh = 0; }

void ReaderActivity::notePageTurn(const bool forward, const bool succeeded) {
  RenderLock lock(*this);
  readerSession.noteTurn(forward, succeeded);
}

void ReaderActivity::onEnter() {
  Activity::onEnter();

  // Heap ledger for field crash reports: free vs largest block distinguishes a
  // leak (free falls) from fragmentation (free stable, largest collapses).
  LOG_INF("MEM", "reader enter: free=%u max_block=%u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  if (!Storage.exists(bookPath.c_str())) {
    LOG_ERR("READER", "File does not exist: %s", bookPath.c_str());
    finish();
    return;
  }

  // Clear remembered book after opening it
  if (!APP_STATE.openEpubPath.empty()) {
    APP_STATE.openEpubPath.clear();
    APP_STATE.saveToFile();
  }

  sdFontSystem.ensureLoaded(renderer);
  applyInitialOrientation();

  if (!loadBook()) {
    if (!handleLoadFailure()) finish();
    return;
  }

  requestUpdate();
}

void ReaderActivity::rememberBookOnceRendered() {
  if (bookRemembered || !pageRendered.load(std::memory_order_acquire)) return;
  bookRemembered = true;
  APP_STATE.openEpubPath = bookPath;
  APP_STATE.saveToFile();
  RECENT_BOOKS.addBook(bookPath, getBookTitle(), getBookAuthor(), getBookThumbBmpPath());
  const pluginevents::Var openVars[] = {{"book", bookPath.c_str()}};
  pluginevents::emit(pluginevents::Event::ReaderOpen, openVars, 1);
}

void ReaderActivity::onExit() {
  Activity::onExit();

  // Keep rebuildable font buffers from pinning the heap between reading sessions.
  if (auto* fontCache = renderer.getFontCacheManager()) {
    fontCache->releaseSdFontCaches();
  }

  LOG_INF("MEM", "reader exit: free=%u max_block=%u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());

  // Flush BEFORE the ReaderExit event: the session's final progress must be
  // durable before a subscriber can act on the exit notification.
  flushReaderSession();

  if (pluginevents::anySubscriber(pluginevents::Event::ReaderExit)) {
    const ScreenshotInfo info = getScreenshotInfo();
    char percent[8];
    char endPercent[8];
    snprintf(percent, sizeof(percent), "%d", info.progressPercent);
    snprintf(endPercent, sizeof(endPercent), "%d", info.endProgressPercent);
    const pluginevents::Var vars[] = {{"book", bookPath.c_str()}, {"percent", percent}, {"end_percent", endPercent}};
    pluginevents::emit(pluginevents::Event::ReaderExit, vars, 3);
  }

  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();

  endOfBookOptions.reset();
  endOfBookOptionsReady.store(false, std::memory_order_release);
}

void ReaderActivity::prepareForSleep() { flushReaderSession(); }

void ReaderActivity::flushReaderSession() {
  if (!readerSession.isEmitWorthy() || !pluginevents::anySubscriber(pluginevents::Event::ReaderSession)) {
    readerSession.reset();
    return;
  }

  const std::string document = KOReaderDocumentId::calculate(bookPath);
  const bool validDocument =
      document.size() == 32 && std::all_of(document.begin(), document.end(), [](const unsigned char c) {
        return std::isdigit(c) || (c >= 'a' && c <= 'f');
      });
  if (validDocument) {
    char startTime[24];
    char endTime[24];
    char duration[16];
    char startProgress[8];
    char endProgress[8];
    snprintf(startTime, sizeof(startTime), "%lld", static_cast<long long>(readerSession.startTime()));
    snprintf(endTime, sizeof(endTime), "%lld", static_cast<long long>(readerSession.endTime()));
    snprintf(duration, sizeof(duration), "%lu", static_cast<unsigned long>(readerSession.durationSeconds()));
    snprintf(startProgress, sizeof(startProgress), "%u", readerSession.startProgressBp());
    snprintf(endProgress, sizeof(endProgress), "%u", readerSession.endProgressBp());
    const pluginevents::Var vars[] = {{"book", bookPath.c_str()},       {"document", document.c_str()},
                                      {"start_time", startTime},        {"end_time", endTime},
                                      {"duration_seconds", duration},   {"start_progress_bp", startProgress},
                                      {"end_progress_bp", endProgress}, {"progress_scale", "10000"}};
    pluginevents::emit(pluginevents::Event::ReaderSession, vars, 8);
  }
  readerSession.reset();
}

bool ReaderActivity::handleBackNavigation() {
  return ReaderUtils::handleBackNavigation(mappedInput, activityManager, bookPath.c_str(),
                                           {this, [](void* ctx) { static_cast<ReaderActivity*>(ctx)->onGoHome(); }});
}

void ReaderActivity::clearEndOfBookOptionsIfNeeded() {
  if (isAtEndOfBook() || !endOfBookOptionsReady.load(std::memory_order_acquire)) return;

  RenderLock lock(*this);
  endOfBookOptionsReady.store(false, std::memory_order_release);
  endOfBookOptions.reset();
}

bool ReaderActivity::endOfBookMenuActive() const {
  return isAtEndOfBook() && endOfBookOptionsReady.load(std::memory_order_acquire) && endOfBookOptions->menuActive();
}

bool ReaderActivity::handleEndOfBookMenu(const bool suppressConfirmRelease) {
  if (suppressConfirmRelease || !endOfBookMenuActive()) {
    return false;
  }

  std::string openPath;
  switch (endOfBookOptions->handleMenuInput(mappedInput, &openPath)) {
    case EndOfBookOptions::Action::OpenBook:
      activityManager.goToReader(openPath);
      return true;
    case EndOfBookOptions::Action::GoHome:
      onGoHome();
      return true;
    case EndOfBookOptions::Action::LastPage:
      onReturnFromEndOfBook();
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::Redraw:
      requestUpdate();
      return true;
    case EndOfBookOptions::Action::None:
      return false;
  }

  return false;
}

bool ReaderActivity::handleEndOfBookPageTurn(const bool prevTriggered, const bool nextTriggered) {
  if (!isAtEndOfBook()) return false;

  if (endOfBookOptionsReady.load(std::memory_order_acquire) && endOfBookOptions->menuActive()) {
    return true;
  }
  if (nextTriggered) {
    onGoHome();
  } else if (prevTriggered) {
    onReturnFromEndOfBook();
    requestUpdate();
  }
  return true;
}

bool ReaderActivity::handleButtonMapAction() {
  switch (ReaderUtils::mergedButtonAction(mappedInput)) {
    case HomeButtonAction::FontSizeUp:
      return stepReaderFontSize(+1);
    case HomeButtonAction::FontSizeDown:
      return stepReaderFontSize(-1);
    case HomeButtonAction::ToggleTouch: {
      // ElementX: flip the reader-touch master switch (persisted; the
      // factory default stays ON) so the device can be held without
      // accidental page turns. Touch stays off until toggled back on; the
      // light panel's own touch tile flips this same setting. Automatic page
      // turning is a timer, not touch input, so it keeps running with touch
      // off (only this tick is skipped; see EpubReaderActivity::loop()).
      SETTINGS.toggleReaderTouch();
      touchMessageShowsEnabled = SETTINGS.isReaderTouchEnabled();
      showTouchMessage = true;
      touchMessageTime = millis();
      haptic_feedback::touchAction();
      requestUpdate();
      return true;
    }
    case HomeButtonAction::SkipChapter: {
      // Direction follows the labelled button that fired the action; the home
      // key and the chord have no direction, so they skip forward.
      const int dir = mappedInput.sideButtonAction() == HomeButtonAction::SkipChapter &&
                              mappedInput.sideActionButton() == MappedInputManager::Button::Up
                          ? -1
                          : 1;
      // The base reader skips 10 pages, matching the legacy chapter-skip
      // magnitude here; EPUB overrides skipPages() with a chapter jump.
      const bool changed = skipPages(dir * 10);
      // A skip is navigation, not reading: it never counts toward session dwell.
      notePageTurn(false, changed);
      if (changed) requestUpdate();
      return true;
    }
    default:
      return false;
  }
}

void ReaderActivity::updateLightLevelIndicator(const bool dragActive) {
  // Touch off kills the card outright: a ToggleTouch mid-drag ends the drag
  // in handleEdgeLightDrag, and the level it leaves behind needs no card.
  if (!SETTINGS.isReaderTouchEnabled()) {
    hideLightLevelIndicator();
    return;
  }
  if (dragActive && edgeLightDrag.engaged) {
    const int level =
        edgeLightDrag.brightness ? static_cast<int>(Frontlight.brightness()) : static_cast<int>(Frontlight.warmth());
    if (!lightIndicator.visible || !lightIndicator.dragging || lightIndicator.level != level ||
        lightIndicator.brightness != edgeLightDrag.brightness || lightIndicator.onRight != edgeLightDrag.onRight) {
      // Mutate under the render lock, fields before visible: the render
      // task reads this state from renderBook(), so an unlocked write could
      // show it a torn card (new visible flag, old level/side). Try mode:
      // a render in flight just defers this frame's repaint — the next drag
      // step retries, and the render hook repaints from the current state.
      RenderLock lock(RenderLock::Mode::Try);
      if (!lock.ownsLock()) return;
      lightIndicator.brightness = edgeLightDrag.brightness;
      lightIndicator.onRight = edgeLightDrag.onRight;
      lightIndicator.level = level;
      lightIndicator.dragging = true;
      lightIndicator.visible = true;  // last: a reader that sees visible also sees the fields
      paintLightLevelIndicatorLocked();
    }
    return;
  }
  if (lightIndicator.dragging) {
    // Finger lifted: linger, then expireLightLevelIndicator() hides the card.
    // Unlocked: the render task only reads visible/level/side, which this
    // does not change, so the linger clock starts on time even while a
    // render holds the lock.
    lightIndicator.dragging = false;
    lightIndicator.lingerStartMs = millis();
  }
}

void ReaderActivity::expireLightLevelIndicator() {
  if (lightIndicator.visible && !lightIndicator.dragging &&
      (millis() - lightIndicator.lingerStartMs) >= ReaderUtils::LIGHT_INDICATOR_LINGER_MS) {
    hideLightLevelIndicator();
  }
}

void ReaderActivity::hideLightLevelIndicator(const bool repaint) {
  if (!lightIndicator.visible) return;
  // Clear under the render lock, same reason as update(): the render task
  // must never paint a card whose hide already landed. Blocking: every
  // caller runs on the loop task with no lock held.
  {
    RenderLock lock;
    lightIndicator.visible = false;
    lightIndicator.dragging = false;
    lightIndicator.lingerStartMs = 0;
  }
  if (repaint) requestUpdate();  // repaint the clean page without the card
}

void ReaderActivity::paintLightLevelIndicatorLocked() {
  assert(RenderLock::peek());  // caller holds the lock (loop Try path or render path)
  if (!renderer.hasFrameBuffer() || !lightIndicator.visible) return;
  // Re-check the linger and re-read the live level: a render that lands
  // after the drag ended — returning from the light panel, or after
  // sleep/wake — must never repaint a card whose linger already elapsed or
  // whose level the panel changed meanwhile. The loop path only paints
  // while dragging, so this check is a no-op there.
  if (!lightIndicator.dragging && (millis() - lightIndicator.lingerStartMs) >= ReaderUtils::LIGHT_INDICATOR_LINGER_MS) {
    lightIndicator.visible = false;
    return;
  }
  lightIndicator.level =
      lightIndicator.brightness ? static_cast<int>(Frontlight.brightness()) : static_cast<int>(Frontlight.warmth());
  // Wait out any refresh left in flight first (the render task's async page
  // refresh), then paint and push one blocking FAST refresh — blocking, so
  // no deferred refresh is ever left behind to settle.
  renderer.waitRefreshComplete();
  const char* kind = lightIndicator.brightness ? tr(STR_BRIGHTNESS) : tr(STR_WARMTH);
  ReaderUtils::paintLightLevelIndicator(renderer, kind, lightIndicator.level, lightIndicator.onRight);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void ReaderActivity::loop() {
  rememberBookOnceRendered();
  // ElementX: expire a touch-toggle notice set by toggling in this reader
  // (only the EPUB reader draws it; this reader never does, so no refresh
  // is needed when it lapses).
  if (showTouchMessage && (millis() - touchMessageTime) >= ReaderUtils::TRANSIENT_MESSAGE_DURATION_MS) {
    showTouchMessage = false;
  }
  expireLightLevelIndicator();
  clearEndOfBookOptionsIfNeeded();
  if (handleEndOfBookMenu()) return;
  if (handleFormatInput()) return;
  if (handleBackNavigation()) return;
  if (handleButtonMapAction()) return;

  // ElementX edge light gestures (shared with the EPUB reader; see
  // ReaderUtils::handleEdgeLightDrag). XTC has no text selection or
  // dictionary, so the only guards are the touch master switch, the
  // frontlight, and the end-of-book screen. The indicator update runs on
  // every frame so the card follows the drag and lingers after it.
  const bool edgeDragActive =
      !isAtEndOfBook() && ReaderUtils::handleEdgeLightDrag(renderer, mappedInput, edgeLightDrag);
  updateLightLevelIndicator(edgeDragActive);

  const auto touch = ReaderUtils::detectTouchPageTurn(renderer, mappedInput);
  auto [prevTriggered, nextTriggered, fromTilt] =
      ReaderUtils::detectPageTurn(mappedInput, !SETTINGS.sideButtonMapActive());
  prevTriggered = prevTriggered || touch.prev;
  nextTriggered = nextTriggered || touch.next;
  if (!prevTriggered && !nextTriggered) return;
  if (handleEndOfBookPageTurn(prevTriggered, nextTriggered)) return;

  const unsigned long heldMs = (touch.prev || touch.next) ? touch.heldMs : mappedInput.getHeldTime();
  const bool skip = !fromTilt && !SETTINGS.sideButtonMapActive() &&
                    SETTINGS.longPressButtonBehavior == SETTINGS.CHAPTER_SKIP && heldMs >= ReaderUtils::SKIP_HOLD_MS;

  const bool changed = skip ? skipPages(prevTriggered ? -10 : 10) : pageTurn(!prevTriggered);
  // A skip is navigation, not reading: it never counts toward session dwell.
  notePageTurn(!skip && !prevTriggered, changed);
  if (changed && (touch.prev || touch.next)) haptic_feedback::touchAction(skip);
  requestUpdate();
}

void ReaderActivity::render(RenderLock&&) {
  if (isAtEndOfBook()) {
    if (!endOfBookOptions) {
      endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
      if (!endOfBookOptions) LOG_ERR("READER", "OOM: EndOfBookOptions");
    }
    renderer.clearScreen();
    if (endOfBookOptions) {
      endOfBookOptions->loadOnce(bookPath);
      // Release-publish AFTER loadOnce() so the main task's acquire load can't
      // observe an object whose names/selector are still being populated.
      endOfBookOptionsReady.store(true, std::memory_order_release);
      endOfBookOptions->render(renderer, mappedInput);
    }
    renderer.displayBuffer();
    onEndOfBookRendered();
    markPageRendered();
    readerSession.onRenderComplete(millis(), trustedtime::trustedNow(), getProgressBasisPoints());
    return;
  }

  renderBook();
  readerSession.onRenderComplete(millis(), trustedtime::trustedNow(), getProgressBasisPoints());
}

bool ReaderActivity::handleForcedRefresh() {
  {
    RenderLock lock(*this);
    pagesUntilFullRefresh = 1;
    forcedRefreshPending = true;
  }
  requestUpdate();
  return true;
}
