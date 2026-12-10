#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <utility>

#include "EndOfBookOptions.h"
#include "ReaderSession.h"
#include "ReaderUtils.h"
#include "activities/Activity.h"

class ReaderActivity : public Activity {
  friend class ActivityManager;  // turns pages for a Bluetooth remote (ActivityManager::remoteTurn)

 protected:
  std::string bookPath;
  int pagesUntilFullRefresh = 0;
  bool forcedRefreshPending = false;

  std::unique_ptr<EndOfBookOptions> endOfBookOptions;
  std::atomic<bool> endOfBookOptionsReady{false};
  ReaderSession readerSession;
  std::atomic<bool> pageRendered{false};
  bool bookRemembered = false;
  void markPageRendered() { pageRendered.store(true, std::memory_order_release); }
  void rememberBookOnceRendered();

  explicit ReaderActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput,
                          std::string bookPath, bool allowFastInitialRefresh);

  virtual bool loadBook() = 0;
  // Called when loadBook() failed. Return true to keep the activity alive
  // (e.g. showing a dialog); false finishes it (the default).
  virtual bool handleLoadFailure() { return false; }
  virtual std::string getBookTitle() const = 0;
  virtual std::string getBookAuthor() const { return ""; }
  virtual std::string getBookThumbBmpPath() const { return ""; }
  // Whole-book progress for the reader.exit plugin event, reusing the
  // per-reader ScreenshotInfo implementations.
  //
  // Upstream added this helper in d3e55c53 with an earlier slice of this
  // feature, then removed it in c1e1fec3 as dead code once no caller remained
  // ("removes unnecessary wrapper structs"). It is reinstated here because this
  // change reintroduces the callers: ReaderActivity.cpp uses it for the progress
  // string and for the session's render-complete basis points, and
  // EpubReaderActivity overrides getProgressBasisPoints() and falls back to it.
  int getProgressPercent() const { return getScreenshotInfo().progressPercent; }
  virtual int getProgressBasisPoints() const { return getProgressPercent() * 100; }

  virtual bool handleFormatInput() { return false; }
  virtual bool pageTurn(bool isForward) = 0;
  virtual bool skipPages(int amount) { return pageTurn(amount > 0); }
  // ElementX button map: applies a reader action from the home key, the L+R
  // chord, or the side-button map (font size, chapter skip). Returns true
  // when the action was handled and the caller should end the frame.
  bool handleButtonMapAction();
  // ElementX touch toggle: brief "Touch on/off" notice state. Set by
  // handleButtonMapAction(); EPUB expires and draws it, other readers show
  // only the footer indicator.
  bool showTouchMessage = false;
  unsigned long touchMessageTime = 0UL;
  bool touchMessageShowsEnabled = false;
  // ElementX edge light gestures: per-contact drag state for the
  // brightness/warmth edge drags (ReaderUtils::handleEdgeLightDrag). Owned
  // here so both readers share one implementation — the EPUB reader calls it
  // from its own loop(), XTC from the base loop().
  ReaderUtils::EdgeLightDrag edgeLightDrag;
  // ElementX transient light-level indicator for the edge gestures: a small
  // card with the adjustment name, the percentage and a fill bar, shown only
  // while a drag is live and for a short linger after it ends. State lives
  // here so both readers share it. The update/expire/hide methods run on
  // the loop task; paint takes the RenderLock, the render path paints it
  // from renderBook() like the other transient popups.
  ReaderUtils::LightLevelIndicator lightIndicator;
  // Drives the indicator from the loop after handleEdgeLightDrag(): shows and
  // repaints it while a drag is engaged, starts the linger when the drag
  // ends, hides it outright when reader touch is off.
  void updateLightLevelIndicator(bool dragActive);
  // Hides the card once the linger elapsed; call once per loop frame.
  void expireLightLevelIndicator();
  // Hides the card. repaint=true repaints the clean page (the normal path);
  // repaint=false only clears the state, for leaving the page into a child
  // activity whose own render wipes the screen.
  void hideLightLevelIndicator(bool repaint = true);
  // Paints the card straight onto the rendered page and pushes one blocking
  // FAST refresh. Blocking, like GUI.fillPopupProgress: no deferred refresh
  // is ever left in flight, so there is no pending-refresh bookkeeping and
  // no settle step for the render task or activity exit. Called with the
  // RenderLock already held: from updateLightLevelIndicator() (Try mode)
  // and from renderBook() on the render path.
  void paintLightLevelIndicatorLocked();
  // Font-size step for a mapped hold action. Readers without a scalable font
  // (XTC) leave the default no-op and the action is ignored there.
  virtual bool stepReaderFontSize(int) { return false; }
  // A Bluetooth remote asks for the reader menu (true) or a new clipping (false).
  virtual bool remoteShortcut(bool /*readerMenu*/) { return false; }
  virtual bool isAtEndOfBook() const = 0;
  virtual void onReturnFromEndOfBook() {}

  virtual void renderBook() = 0;
  virtual void applyInitialOrientation();
  virtual void onEndOfBookRendered() {}

  bool handleBackNavigation();
  /** True while the end-of-book suggestion menu is on screen and owning input. */
  bool endOfBookMenuActive() const;
  /** True while a toolbar, panel or menu over the page owns the device keys: a remote turn is refused. */
  virtual bool inputOverPage() const { return endOfBookMenuActive(); }
  bool handleEndOfBookMenu(bool suppressConfirmRelease = false);
  bool handleEndOfBookPageTurn(bool prevTriggered, bool nextTriggered);
  void clearEndOfBookOptionsIfNeeded();
  void disableFastInitialRefresh();
  void notePageTurn(bool forward, bool succeeded);
  void flushReaderSession();

 public:
  ~ReaderActivity() override = default;

  static std::unique_ptr<ReaderActivity> create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                std::string path, bool allowFastInitialRefresh);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&& lock) override;

  bool isReaderActivity() const final { return true; }
  bool acceptsRemoteInput() const final { return pageRendered.load(std::memory_order_acquire); }
  bool handleForcedRefresh() final;
};
