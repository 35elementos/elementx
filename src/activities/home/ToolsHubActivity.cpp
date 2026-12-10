#include "ToolsHubActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>

#include "activities/ActivityManager.h"
#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#include "activities/ActivityResult.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace {
bool isPt() {
  const auto l = I18n::getInstance().getLanguage();
  return l == Language::PT || l == Language::P2;
}
constexpr int16_t ICON_SIZE = 32;
}  // namespace

ToolsHubActivity::ToolsHubActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("ToolsHub", renderer, mappedInput) {}

void ToolsHubActivity::onEnter() {
  UiListActivity::onEnter();
  rebuild();
}

void ToolsHubActivity::rebuild() {
  hasOpds_ = OPDS_STORE.hasServers();
  count_ = 0;
  auto add = [this](Row row, const char* label, const freeink::Icon& icon) {
    auto& it = rows_[count_];
    it.label = label;
    it.icon = fui::bitmapFromIcon(icon);
    it.actionValue = static_cast<int16_t>(row);
    actions_[count_] = row;
    ++count_;
  };
  add(FILES, tr(STR_BROWSE_FILES), icon_folder_32);
  add(TRANSFER, tr(STR_FILE_TRANSFER), icon_upload_32);
  if (SETTINGS.pluginsEnabled) add(PLUGINS, tr(STR_PLUGINS), icon_blocks_32);
  else if (hasOpds_) add(OPDS, tr(STR_OPDS_BROWSER), icon_blocks_32);
  nameLabel_ = std::string(isPt() ? "Seu nome: " : "Your name: ") +
               (SETTINGS.userName[0] ? SETTINGS.userName : (isPt() ? "(vazio)" : "(empty)"));
  add(NAME, nameLabel_.c_str(), icon_smartphone_32);
}

void ToolsHubActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginFromScreen(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                                static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(count_);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  const auto& theme = screen.theme();
  const int16_t textHeight = static_cast<int16_t>(screen.target().lineHeight(theme.bodyText.font));
  const int16_t paddingY = mappedInput.hasTouch() ? theme.listTouchRowPaddingY : theme.listRowPaddingY;
  props.rowHeight = static_cast<int16_t>(std::max<int16_t>(textHeight, ICON_SIZE) + 2 * paddingY);
  syncListViewport(screen, props);
  screen.list(props);
}

void ToolsHubActivity::activateIndex(const int index) {
  if (index < 0 || index >= count_) return;
  app.clearTapFlash();
  switch (actions_[index]) {
    case FILES: activityManager.goToFileBrowser(); break;
    case TRANSFER: activityManager.goToFileTransfer(); break;
    case OPDS: activityManager.goToBrowser(); break;
    case PLUGINS: activityManager.goToPlugins(hasOpds_); break;
    case NAME: {
      auto kb = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, isPt() ? "Seu nome" : "Your name",
                                                         std::string(SETTINGS.userName), sizeof(SETTINGS.userName) - 1,
                                                         InputType::Text);
      if (!kb) return;
      startActivityForResult(std::move(kb), [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          const auto& text = std::get<KeyboardResult>(result.data).text;
          strncpy(SETTINGS.userName, text.c_str(), sizeof(SETTINGS.userName) - 1);
          SETTINGS.userName[sizeof(SETTINGS.userName) - 1] = '\0';
          SETTINGS.saveToFile();
        }
        rebuild();
        requestUpdate();
      });
      break;
    }
    default: break;
  }
}

void ToolsHubActivity::onBackButton() { onGoHome(); }

void ToolsHubActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 isPt() ? "Ferramentas" : "Tools");
}
