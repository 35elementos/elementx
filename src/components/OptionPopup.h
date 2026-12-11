#pragma once
#include <I18n.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "GfxRenderer.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/elementx/ExFonts.h"
#include "components/elementx/ExUi.h"

// Modal option picker drawn over the current screen (no clear) via
// fui::optionDialog. Touch hit-testing is the SDK's InteractionBuffer: each
// render registers the option buttons (plus a chrome guard rect) on the render
// task, and handleInput routes touch snapshots against that table on the loop
// task, gated by the uiReady handshake (same pattern as UiListActivity).
// render() builds into InteractionBuffer's non-published generation
// (beginPublishCycle()) and publishes it only once every hit() call for the
// frame is done (publish()), so handleInput()'s routePublished()/
// publishedData() reads on the loop task always see a complete table, never
// one render is mid-rebuilding. uiReady closes when show() replaces the
// popup's data, then stays open across ordinary repaints after the first
// publication so a release cannot be dropped during a highlight repaint.
class OptionPopup {
 public:
  void show(StrId titleId, const StrId* optionIds, int optionCount, int currentIndex,
            std::function<void(int)> onSelect) {
    title = I18N.get(titleId);
    headline.clear();
    ownedStrings.resize(optionCount);
    for (int i = 0; i < optionCount; i++) {
      ownedStrings[i] = I18N.get(optionIds[i]);
    }
    activate(currentIndex, std::move(onSelect));
  }

  void show(const char* titleStr, const char* const* options, int optionCount, int currentIndex,
            std::function<void(int)> onSelect) {
    title = titleStr;
    headline.clear();
    ownedStrings.resize(optionCount);
    for (int i = 0; i < optionCount; i++) {
      ownedStrings[i] = options[i];
    }
    activate(currentIndex, std::move(onSelect));
  }

  // As above, plus a subject line inside the dialog (a book or event title).
  // It wraps to several lines under the caption; the dialog grows to fit.
  void show(const char* titleStr, const char* headlineStr, const char* const* options, int optionCount,
            int currentIndex, std::function<void(int)> onSelect) {
    show(titleStr, options, optionCount, currentIndex, std::move(onSelect));
    headline = headlineStr ? headlineStr : "";
  }

  // Message dialog: a wrapped body under the (optional) title, like the
  // Wi-Fi forget-network prompt. Pass an empty title for a message-only look.
  void showMessage(const char* titleStr, const char* messageStr, const char* const* options, int optionCount,
                   int currentIndex, std::function<void(int)> onSelect) {
    show(titleStr, options, optionCount, currentIndex, std::move(onSelect));
    message = messageStr ? messageStr : "";
  }

  void show(StrId titleId, const std::vector<std::string>& options, int currentIndex,
            std::function<void(int)> onSelect) {
    title = I18N.get(titleId);
    headline.clear();
    ownedStrings = options;
    activate(currentIndex, std::move(onSelect));
  }

  bool handleInput(MappedInputManager& input, const std::function<void()>& requestUpdate) {
    if (!active) return false;

    const freeink::ui::InputSnapshot snap = touchSnapshotFrom(input);
    if (snap.touchPressed || snap.touchReleased || snap.touchHeld) {
      // Interactions are registered on the render task; only route once the
      // first render after show() has populated the table (uiReady handshake).
      if (uiReady) {
        const freeink::ui::ActionEvent event = interactions.routePublished(snap);
        if (event && event.action == ACTION_OPTION) {
          // Tap released on an option: select it, fire, dismiss.
          selectedIndex = event.value;
          active = false;
          if (onSelectCallback) onSelectCallback(selectedIndex);
          haptic_feedback::touchAction();
          requestUpdate();
          return true;
        }
        if (event && event.action == ACTION_CHROME) {
          // Taps on the dialog chrome (title, padding) keep the popup open.
          return true;
        }
        if (snap.touchReleased && snap.touchX >= 0) {
          // Tap released outside the dialog: dismiss without firing. Swipe-end
          // releases arrive with -1,-1 coords and fall through (no dismiss).
          active = false;
          haptic_feedback::touchAction();
          requestUpdate();
          return true;
        }
        if (snap.touchPressed) {
          // Touch-down on an option moves the highlight (route() latched the
          // hit as the active interaction; read it back, no re-hit-testing).
          const int16_t idx = interactions.activeIndex();
          if (idx >= 0) {
            const freeink::ui::Interaction& hit = interactions.publishedData()[idx];
            if (hit.action == ACTION_OPTION && selectedIndex != hit.value) {
              selectedIndex = hit.value;
              requestUpdate();
            }
          }
        }
      }
      return true;
    }

    return handleButtons(input.wasPressed(MappedInputManager::Button::NavPrevious),
                         input.wasPressed(MappedInputManager::Button::NavNext),
                         input.wasReleased(MappedInputManager::Button::Confirm),
                         input.wasReleased(MappedInputManager::Button::Back), requestUpdate);
  }

  bool handleButtons(const bool previous, const bool next, const bool confirm, const bool back,
                     const std::function<void()>& requestUpdate) {
    if (!active) return false;
    const int count = std::min<int>(ownedStrings.size(), MAX_OPTIONS);
    if (previous) {
      selectedIndex = (selectedIndex - 1 + count) % count;
      requestUpdate();
      return true;
    } else if (next) {
      selectedIndex = (selectedIndex + 1) % count;
      requestUpdate();
      return true;
    } else if (confirm) {
      active = false;
      if (onSelectCallback) onSelectCallback(selectedIndex);
      requestUpdate();
      return true;
    } else if (back) {
      active = false;
      requestUpdate();
      return true;
    }
    return true;
  }

  bool processRender(GfxRenderer& renderer, const MappedInputManager& input) const {
    if (!active) return false;
    const auto popupLabels = input.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, popupLabels.btn1, popupLabels.btn2, popupLabels.btn3, popupLabels.btn4);
    render(renderer);
    renderer.displayBuffer();
    return true;
  }

  void render(const GfxRenderer& renderer) const {
    if (!active) return;
    namespace fui = freeink::ui;

    // Per-render target: a GfxRendererTarget is a renderer reference plus
    // three font ids, so rebuilding it here is trivially cheap and always
    // tracks the live orientation and uiScale fonts; a target held across
    // show() would stale-bind both after a rotation or scale change.
    fui::GfxRendererTarget target = makeUiTarget(renderer);
    const fui::ThemeTokens& theme = refreshSharedUiThemeTokens(target);
    // Frame stores a const DeviceContext&; keep it in a local that outlives
    // the frame (a deviceContext() temporary would dangle).
    const fui::DeviceContext device = target.deviceContext();
    // Routing happens on the loop task against the member buffer; the frame
    // itself never dispatches, so it gets an empty snapshot.
    const fui::InputSnapshot noInput{};

    // Builds into the generation handleInput()'s routePublished()/
    // publishedData() aren't currently reading, so the loop task never sees
    // this table mid-rebuild — see publish() below and
    // InteractionBuffer::beginPublishCycle().
    interactions.beginPublishCycle();
    fui::Frame<INTERACTION_CAPACITY> frame(target, device, noInput, interactions);

    // ElementX B+C dialog: white card, 1 px black border, hard shadow, Montserrat
    // 20 title, 14 body, pill buttons (focused/primary = black fill, else outline).
    const int totalOptions = static_cast<int>(ownedStrings.size());
    const int count = totalOptions > MAX_OPTIONS ? MAX_OPTIONS : totalOptions;
    const int sw = renderer.getScreenWidth();
    const int sh = renderer.getScreenHeight();
    const int width = std::min(400, sw - 40);
    const int pad = 22;
    const int inner = width - 2 * pad;
    const int titleLH = renderer.getLineHeight(ex::F_20_SB);
    const int bodyLH = renderer.getLineHeight(ex::F_14_MD);
    const int btnH = 44;
    const int gap = 10;

    const std::vector<std::string> titleLines =
        title.empty() ? std::vector<std::string>{} : renderer.wrappedText(ex::F_20_SB, title.c_str(), inner, 2);
    const std::vector<std::string> headLines =
        headline.empty() ? std::vector<std::string>{} : renderer.wrappedText(ex::F_14_MD, headline.c_str(), inner, 3);
    const std::vector<std::string> msgLines =
        message.empty() ? std::vector<std::string>{} : wrapBreakable(renderer, ex::F_14_MD, message, inner, 3);

    const bool row = count <= 2;
    int h = pad;
    if (!titleLines.empty()) h += static_cast<int>(titleLines.size()) * titleLH + 8;
    if (!headLines.empty()) h += static_cast<int>(headLines.size()) * bodyLH + 8;
    if (!msgLines.empty()) h += static_cast<int>(msgLines.size()) * bodyLH + 8;
    h += 6 + (row ? btnH : count * btnH + (count - 1) * gap) + pad;
    h = std::min(h, sh - 20);
    const ex::Box card{(sw - width) / 2, (sh - h) / 2, width, h};
    frame.hit(fui::Rect{static_cast<int16_t>(card.x), static_cast<int16_t>(card.y), static_cast<int16_t>(card.w),
                        static_cast<int16_t>(card.h)},
              ACTION_CHROME, 0, fui::InputTouch);
    ex::hardShadow(renderer, card, 18);
    ex::roundBox(renderer, card, 18, true, 1, 3);

    const int cx = card.x + card.w / 2;
    int y = card.y + pad;
    for (const auto& l : titleLines) {
      ex::textBL(renderer, ex::F_20_SB, cx, y + renderer.getFontAscenderSize(ex::F_20_SB), l.c_str(),
                 ex::Align::Center);
      y += titleLH;
    }
    if (!titleLines.empty()) y += 8;
    for (const auto* lines : {&headLines, &msgLines}) {
      for (const auto& l : *lines) {
        ex::textBL(renderer, ex::F_14_MD, cx, y + renderer.getFontAscenderSize(ex::F_14_MD), l.c_str(),
                   ex::Align::Center);
        y += bodyLH;
      }
      if (!lines->empty()) y += 8;
    }
    y += 6;

    for (int i = 0; i < count; ++i) {
      ex::Box b;
      if (row) {
        const int bw = (inner - (count - 1) * gap) / count;
        b = ex::Box{card.x + pad + i * (bw + gap), y, bw, btnH};
      } else {
        b = ex::Box{card.x + pad, y + i * (btnH + gap), inner, btnH};
      }
      const bool focused = i == selectedIndex;
      const bool filled = row ? (i == count - 1) : focused;
      if (filled) {
        renderer.fillRoundedRect(b.x, b.y, b.w, b.h, btnH / 2, Color::Black);
      } else {
        ex::roundBox(renderer, b, btnH / 2, true, focused ? 2 : 1, 3);
      }
      const std::string label = ex::fit(renderer, ex::F_14_SB, ownedStrings[i].c_str(), b.w - 20);
      ex::textCY(renderer, ex::F_14_SB, b.x + b.w / 2, b.y + b.h / 2, label.c_str(), ex::Align::Center, !filled);
      frame.hit(fui::Rect{static_cast<int16_t>(b.x), static_cast<int16_t>(b.y), static_cast<int16_t>(b.w),
                          static_cast<int16_t>(b.h)},
                ACTION_OPTION, static_cast<int16_t>(i), fui::InputTouch);
    }
    // Atomically make this generation the one handleInput() reads, now that
    // every hit() call for this frame is done.
    interactions.publish();
    uiReady = true;
  }

  bool isActive() const { return active; }

  // Close without firing the callback (the surface under the popup is going
  // away, e.g. its host screen closes from outside the popup's own input).
  void dismiss() {
    active = false;
    onSelectCallback = nullptr;
  }

 private:
  // The dialog has no scrolling, so options past MAX_OPTIONS would render off
  // screen anyway; a fixed cap keeps the DialogOption array on the stack and
  // the interaction table small. +1 slot for the chrome guard rect.
  static constexpr int MAX_OPTIONS = 16;
  static constexpr size_t INTERACTION_CAPACITY = MAX_OPTIONS + 1;
  static constexpr freeink::ui::ActionId ACTION_OPTION = 1;
  static constexpr freeink::ui::ActionId ACTION_CHROME = 2;


  // Word wrap that also breaks after '/' and '-' (paths, file names), never mid-word.
  // More than maxLines: the middle of the text is replaced by an ellipsis.
  static std::vector<std::string> wrapBreakable(const GfxRenderer& r, int font, const std::string& text, int maxW,
                                                size_t maxLines) {
    std::vector<std::string> tok;
    std::string cur;
    for (char c : text) {
      cur += c;
      if (c == '/' || c == '-' || c == ' ') {
        tok.push_back(cur);
        cur.clear();
      }
    }
    if (!cur.empty()) tok.push_back(cur);
    auto layout = [&](const std::vector<std::string>& t) {
      std::vector<std::string> lines;
      std::string line;
      for (const auto& w : t) {
        if (!line.empty() && r.getTextWidth(font, (line + w).c_str()) > maxW) {
          lines.push_back(line);
          line.clear();
        }
        line += w;
      }
      if (!line.empty()) lines.push_back(line);
      return lines;
    };
    std::vector<std::string> lines = layout(tok);
    size_t head = tok.size() / 2, tail = tok.size() - head;
    while (lines.size() > maxLines && head + tail > 2) {
      if (head >= tail && head > 1) --head; else if (tail > 1) --tail; else --head;
      std::vector<std::string> t(tok.begin(), tok.begin() + head);
      t.push_back("\xE2\x80\xA6");
      t.insert(t.end(), tok.end() - tail, tok.end());
      lines = layout(t);
    }
    for (auto& l : lines) {
      while (!l.empty() && l.back() == ' ') l.pop_back();
      if (r.getTextWidth(font, l.c_str()) > maxW) l = r.truncatedText(font, l.c_str(), maxW);
    }
    return lines;
  }

  void activate(int currentIndex, std::function<void(int)> onSelect) {
    const int count = std::min<int>(ownedStrings.size(), MAX_OPTIONS);
    selectedIndex = currentIndex >= 0 && currentIndex < count ? currentIndex : 0;
    onSelectCallback = std::move(onSelect);
    message.clear();
    uiReady = false;
    active = count > 0;
  }

  bool active = false;
  std::string title;
  std::string headline;
  std::string message;
  std::vector<std::string> ownedStrings;
  int selectedIndex = 0;
  std::function<void(int)> onSelectCallback;
  // Written by the render task (frame registration), routed by the loop task;
  // uiReady closes the rebuild window exactly like UiListActivity::uiReady.
  mutable freeink::ui::InteractionBuffer<INTERACTION_CAPACITY> interactions;
  mutable std::atomic<bool> uiReady{false};
};
