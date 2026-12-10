// Screen drivers: each calls the firmware's own drawing code the way the owning
// activity does in its render(), minus input/activity-loop plumbing.
#include "screens.h"

#include <sys/stat.h>

#include <I18n.h>

#include <memory>
#include <vector>

#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "components/CoverGridHomeUi.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "MappedInputManager.h"
#include "activities/reader/ReaderToolbarUi.h"

// The library activity keeps its page state private; the preview fills it
// the way loadPage() would and calls the real render().
#define private public
#define protected public
#include "activities/library/LibraryGridActivity.h"
#include "activities/settings/SettingsListActivity.h"
#undef private
#undef protected

extern HalGPIO gpio;

void mkdir_p(const std::string& p) {
  for (size_t k = 1; k <= p.size(); ++k)
    if (k == p.size() || p[k] == '/') ::mkdir(p.substr(0, k).c_str(), 0755);
}

// HomeActivity::render() for the COVER_GRID ("ElementX Desktop") theme.
static void renderDesktop(GfxRenderer& renderer) {
  auto ui = std::make_unique<CoverGridHomeUi>(renderer);
  std::vector<RecentBook> recent;
  if (!RECENT_BOOKS.getBooks().empty()) recent.push_back(RECENT_BOOKS.getBooks().front());
  ui->begin(recent, /*hasOpds=*/true, /*hasContinueReading=*/!recent.empty());
  ui->setSelection(0);
  // First pass records the slot size; HomeActivity then repoints the cover paths and draws again.
  renderer.clearScreen();
  UITheme::getInstance().drawCoverGridHome(*ui);
  if (ui->takeThumbHeightChanged()) ui->refreshCoverPaths();
  renderer.clearScreen();
  UITheme::getInstance().drawCoverGridHome(*ui);
}

// LibraryGridActivity::render() with a page of four recent books.
static void renderLibrary(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  LibraryGridActivity act(renderer, input);
  const auto& recent = RECENT_BOOKS.getBooks();
  act.total = (int)recent.size();
  for (int i = 0; i < LibraryGridActivity::PER_PAGE && i < (int)recent.size(); ++i) {
    auto& c = act.cells[i];
    c.path = recent[i].path; c.title = recent[i].title; c.author = recent[i].author;
    c.coverBmpPath = recent[i].coverBmpPath; c.valid = true;
  }
  act.page = 0;
  act.sel = 0;
  act.render(RenderLock(RenderLock::Mode::Try));
}

// The page underneath the reader overlay (reader chrome is painted over a live page).
static void drawFakePage(GfxRenderer& r) {
  const bool pt = I18N.getLanguage() == Language::PT;
  const char* para[] = {
      pt ? "Uma noite destas, vindo da cidade para o Engenho Novo, encontrei no trem da Central um rapaz aqui do bairro, que eu conheço de vista e de chapéu. Cumprimentou-me, sentou-se ao pé de mim, falou da lua e dos ministros, e acabou recitando-me versos."
         : "One evening, coming from the city to Engenho Novo, I met on the Central train a young man from the neighbourhood, whom I knew by sight and by his hat. He greeted me, sat down beside me, spoke of the moon and the ministers, and ended by reciting verses to me.",
      pt ? "A viagem era curta, e os versos pareciam não ter fim. Dei-lhe a atenção que as conveniências pediam, mas no fim da segunda página já cochilava, até que o trem parou e ele, ofendido, calou-se."
         : "The journey was short, and the verses seemed to have no end. I gave him the attention that courtesy required, but by the second page I was dozing, until the train stopped and he, offended, fell silent."};
  int y = 60;
  const int w = r.getScreenWidth() - 60;
  for (const char* p : para) {
    std::string rest = p;
    while (!rest.empty()) {
      std::string line;
      size_t pos = 0;
      while (pos < rest.size()) {
        size_t sp = rest.find(' ', pos);
        std::string trial = rest.substr(0, sp == std::string::npos ? rest.size() : sp);
        if (r.getTextWidth(NOTOSANS_16_FONT_ID, trial.c_str()) > w) break;
        line = trial;
        if (sp == std::string::npos) { pos = rest.size(); break; }
        pos = sp + 1;
      }
      if (line.empty()) line = rest.substr(0, rest.find(' '));
      r.drawText(NOTOSANS_16_FONT_ID, 30, y, line.c_str());
      y += r.getLineHeight(NOTOSANS_16_FONT_ID);
      rest = line.size() >= rest.size() ? "" : rest.substr(line.size() + 1);
    }
    y += 12;
  }
}

// EpubReaderActivity::renderOverlay() toolbar branch over a page.
static void renderReaderMenu(GfxRenderer& renderer) {
  drawFakePage(renderer);
  MappedInputManager input(gpio, renderer);
  auto ui = std::make_unique<ReaderToolbarUi>(renderer);
  ui->begin();
  const bool pt = I18N.getLanguage() == Language::PT;
  ReaderToolbarUi::Model m;
  m.activeTool = -1;
  m.quickLabels[0] = pt ? "Aa Fonte" : "Aa Font";
  m.quickLabels[1] = pt ? "Luz" : "Light";
  m.quickLabels[2] = pt ? "Marcador" : "Bookmark";
  m.quickLabels[3] = pt ? "Cap\xC3\xADtulos" : "Chapters";
  m.chapterTitle = pt ? "Cap\xC3\xADtulo I - Do t\xC3\xADtulo" : "Chapter I - Of the Title";
  m.pageInfo = "12/40   31%";
  m.progressPermille = 310;
  ui->setModel(m);
  ui->render();
}

// Settings root (SettingsListActivity): the real onEnter + UiListActivity::render path.
static void renderSettings(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  auto act = std::make_unique<SettingsListActivity>(renderer, input);
  act->onEnter();
  act->render(RenderLock(RenderLock::Mode::Try));
}

static const std::vector<PreviewScreen> kScreens = {
    {"desktop", renderDesktop},
    {"library", renderLibrary},
    {"settings", renderSettings},
    {"reader-menu", renderReaderMenu},
};
const std::vector<PreviewScreen>& previewScreens() { return kScreens; }
const PreviewScreen* findScreen(const std::string& name) {
  for (const auto& s : kScreens)
    if (name == s.name) return &s;
  return nullptr;
}
