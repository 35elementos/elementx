#pragma once

#include <vector>

#include "ExPages.h"
#include "activities/Activity.h"
#include "components/elementx/ExPage.h"

// Hosts Caixa de ferramentas (dock 4) and Ajustes (dock 5) pages: a page stack, key/touch navigation, scrolling,
// the select popup and launching of the existing firmware activities (see ExPages.h for the page content).
class ExShellActivity final : public Activity {
 public:
  ExShellActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::vector<int> stack);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Frame {
    int page;
    int scroll;
    int focus;
  };
  void rebuild();
  void push(int page);
  void pop();
  void launch(int act);
  bool dockAction(int index);  // true when it navigated away
  void handleTap(int x, int y);
  void focusMove(int dir);
  void turnedPage();
  int currentDock() const;

  std::vector<Frame> stack_;
  ex::Page page_;
  expages::Env env_;
  int focus_ = -1;
  int heldTarget_ = -2;
  ex::PressTracker press_;  // instant pressed-state feedback on touch-down
};
