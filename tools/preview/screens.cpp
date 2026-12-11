// Screen drivers: each calls the firmware's own drawing code the way the owning
// activity does in its render(), minus input/activity-loop plumbing.
#include "screens.h"

#include <sys/stat.h>

#include <I18n.h>

#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "components/CoverGridHomeUi.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "MappedInputManager.h"
#include "host_state.h"
#include "activities/reader/ReaderToolbarUi.h"
#include "activities/reader/ReaderSheets.h"
#include "components/elementx/ExUi.h"
#include "components/elementx/ExPage.h"
#include "activities/elementx/ExPages.h"
#include "components/elementx/ExWallpaper.h"

// The library activity keeps its page state private; the preview fills it
// the way loadPage() would and calls the real render().
#define private public
#define protected public
#include "activities/library/LibraryGridActivity.h"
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
  renderer.clearScreen();
  UITheme::getInstance().drawCoverGridHome(*ui);
}

// LibraryGridActivity::render() over a fake six-book library (the prototype's LIB data). The activity's
// rebuild()/loadCell() need the on-card index, so the preview applies the same filter/sort/search/group rules
// here and fills entries/rows/anchors/cache before calling the real render().
static void renderLibrary(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  LibraryGridActivity act(renderer, input);
  struct Bk { const char* title; const char* author; int pct; const char* col; };
  static const Bk lib[] = {
      {"Dom Casmurro", "Machado de Assis", 64, "Machado de Assis"},
      {"Mem\xC3\xB3rias P\xC3\xB3stumas de Br\xC3\xA1s Cubas", "Machado de Assis", 100, "Machado de Assis"},
      {"O Corti\xC3\xA7o", "Alu\xC3\xADsio Azevedo", 0, "Cl\xC3\xA1ssicos brasileiros"},
      {"Iracema", "Jos\xC3\xA9 de Alencar", 23, "Cl\xC3\xA1ssicos brasileiros"},
      {"O Alienista", "Machado de Assis", 0, "Machado de Assis"},
      {"A Moreninha", "Joaquim Manuel de Macedo", 0, "Cl\xC3\xA1ssicos brasileiros"},
  };
  const int N = sizeof(lib) / sizeof(lib[0]);
  std::vector<int> order;
  for (int i = 0; i < N; ++i) order.push_back(i);
  if (g_host.libSort == 1) std::stable_sort(order.begin(), order.end(), [](int a, int b) { return strcmp(lib[a].title, lib[b].title) < 0; });
  if (g_host.libSort == 2) std::stable_sort(order.begin(), order.end(), [](int a, int b) { int c = strcmp(lib[a].author, lib[b].author); return c ? c < 0 : strcmp(lib[a].title, lib[b].title) < 0; });
  std::string q = g_host.libQuery;
  for (auto& c : q) c = tolower(c);
  std::vector<int> sel;
  for (int i : order) {
    std::string hay = std::string(lib[i].title) + " " + lib[i].author;
    for (auto& c : hay) c = tolower(c);
    if (!q.empty() && hay.find(q) == std::string::npos) continue;
    if (g_host.libFilter == 1 && !(lib[i].pct > 0 && lib[i].pct < 100)) continue;
    sel.push_back(i);
  }
  std::vector<std::string> names;
  std::vector<int> grp;
  if (g_host.libFilter == 2) {
    for (int i : sel) {
      size_t g = 0;
      while (g < names.size() && names[g] != lib[i].col) ++g;
      if (g == names.size()) names.push_back(lib[i].col);
    }
    std::stable_sort(sel.begin(), sel.end(), [&](int a, int b) {
      auto gi = [&](int x) { size_t g = 0; while (names[g] != lib[x].col) ++g; return g; };
      return gi(a) < gi(b);
    });
  }
  for (size_t k = 0; k < sel.size(); ++k) {
    uint16_t g = 0;
    if (g_host.libFilter == 2) { while (names[g] != lib[sel[k]].col) ++g; }
    act.entries.push_back({(uint16_t)sel[k], g});
    auto& c = act.cache.emplace_back();
    c.entry = (int)k;
    c.title = lib[sel[k]].title; c.author = lib[sel[k]].author; c.pct = lib[sel[k]].pct;
    c.path = sel[k] == 0 ? "/Books/dom-casmurro.epub" : std::string("/Books/") + std::to_string(sel[k]) + ".epub";
    // One book carries a cover (Iracema) to show both card variants.
    if (sel[k] == 3) { c.thumbPath = "/covers/o_cortico.bmp"; c.hasCover = false; }
  }
  act.groups = names;
  size_t i = 0;
  while (i < act.entries.size()) {
    if (g_host.libFilter == 2 && (i == 0 || act.entries[i].group != act.entries[i - 1].group))
      act.rows.push_back({act.entries[i].group, 0, true});
    uint8_t n = (i + 1 < act.entries.size() && act.entries[i + 1].group == act.entries[i].group) ? 2 : 1;
    act.rows.push_back({(uint16_t)i, n, false});
    i += n;
  }
  for (size_t r = 0; r < act.rows.size(); ++r)
    if (act.rows[r].header || r == 0 || !act.rows[r - 1].header) act.anchors.push_back((uint16_t)r);
  act.total = N;
  act.filter = g_host.libFilter; act.sort = g_host.libSort;
  act.searchOpen = g_host.libSearchOpen; act.query = g_host.libQuery;
  act.anchor = g_host.libAnchor;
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
  int y = 62;
  const int w = r.getScreenWidth() - 64;
  for (const char* p : para) {
    std::string rest = p;
    while (!rest.empty()) {
      std::string line;
      size_t pos = 0;
      while (pos < rest.size()) {
        size_t sp = rest.find(' ', pos);
        std::string trial = rest.substr(0, sp == std::string::npos ? rest.size() : sp);
        if (r.getTextWidth(NOTOSANS_12_FONT_ID, trial.c_str()) > w) break;
        line = trial;
        if (sp == std::string::npos) { pos = rest.size(); break; }
        pos = sp + 1;
      }
      if (line.empty()) line = rest.substr(0, rest.find(' '));
      r.drawText(NOTOSANS_12_FONT_ID, 32, y, line.c_str());
      y += 30;
      rest = line.size() >= rest.size() ? "" : rest.substr(line.size() + 1);
    }
    y += 15;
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

// ElementX reader: page + footer + bookmark ribbon + the sheet selected by --sheet.
static void renderReader(GfxRenderer& renderer) {
  drawFakePage(renderer);
  renderer.fillRect(0, 0, 480, 36, false);
  ex::statusBar(renderer);
  rs::drawFooter(renderer, "Cap\xC3\xADtulo I \xE2\x80\x94 Do t\xC3\xADtulo");
  if (g_host.rdBookmark) rs::drawRibbon(renderer);
  rs::Data d;
  d.bookmarked = g_host.rdBookmark;
  d.fonts = {"Noto Sans", "Newsreader", "Garamond", "Bitter", "Playfair", "Montserrat", "Lora", "Merriweather", "Charter"};
  d.fonts.resize(std::max(1, std::min<int>(g_host.rdFonts, (int)d.fonts.size())));
  d.fontIdx = std::min<int>(g_host.rdFont, (int)d.fonts.size() - 1);
  d.sizePct = 100; d.spacing = 1; d.align = 1; d.margin = 1; d.bionic = false; d.autoIdx = 0;
  d.bookTitle = "Dom Casmurro";
  d.chapCount = 14; d.chapCur = g_host.rdChap; d.bookPct = 64;
  static const char* const titles[] = {"Cap\xC3\xADtulo I \xE2\x80\x94 Do t\xC3\xADtulo", "Cap\xC3\xADtulo II \xE2\x80\x94 Do livro", "Cap\xC3\xADtulo III \xE2\x80\x94 A den\xC3\xBAncia", "Cap\xC3\xADtulo IV \xE2\x80\x94 A id\xC3\xA9ia", "Cap\xC3\xADtulo V \xE2\x80\x94 O agregado", "Cap\xC3\xADtulo VI \xE2\x80\x94 Tio Cosme", "Cap\xC3\xADtulo VII \xE2\x80\x94 D. Paula", "Cap\xC3\xADtulo VIII \xE2\x80\x94 \xC3\x89 tempo", "Cap\xC3\xADtulo IX \xE2\x80\x94 A \xC3\xB3pera", "Cap\xC3\xADtulo X \xE2\x80\x94 Aceito a teoria", "Cap\xC3\xADtulo XI \xE2\x80\x94 Uma id\xC3\xA9ia sa\xC3\xADda", "Cap\xC3\xADtulo XII \xE2\x80\x94 Uma vara de marmelo", "Cap\xC3\xADtulo XIII \xE2\x80\x94 Capitu", "Cap\xC3\xADtulo XIV \xE2\x80\x94 O primeiro filho"};
  d.chapRow = [](int i) { rs::ChapRow c; c.title = titles[i]; c.pct = 60 + i * 3; return c; };
  d.dark = g_host.rdDark;
  if (g_host.rdQuery) {
    d.query = "capitu"; d.searched = true;
    d.results = {{12, "Capitu era Capitu, isto \xC3\xA9, uma criatura muito particular"}, {13, "\xE2\x80\xA6os olhos de Capitu, olhos de ressaca\xE2\x80\xA6"}};
  }
  rs::Sheets sh;
  sh.kind = (rs::Kind)g_host.rdSheet;
  sh.scroll = g_host.rdScroll;
  sh.focus = g_host.rdFocus;
  if (d.fonts.size() > rs::Sheets::kChipsOneRow) sh.chipScroll = (d.fontIdx / rs::Sheets::kChipsPerPage) * rs::Sheets::kChipsPerPage;
  sh.chapScroll = g_host.rdChap > 5 ? (g_host.rdChap - 3) * 63 : 0;
  sh.draw(renderer, d);
  if (g_host.rdInd) rs::drawIndicator(renderer, "Brilho 70% \xC2\xB7 Neutra");
}

// Tools / Ajustes shell (ExShellActivity::render over the page built by expages::build).
static void renderShell(GfxRenderer& renderer) {
  expages::resetState();
  expages::g_previewStep(g_host.shStep, g_host.shTab);
  SETTINGS.wallpaperMode = static_cast<uint8_t>(g_host.wpMode);
  expages::g_previewWallpaperRemove(g_host.wpRemove);
  expages::Env env;
  env.push = [](int) {};
  env.back = [] {};
  env.rebuild = [] {};
  env.launch = [](int) {};
  env.hw = [](int i) { static const char* const v[] = {"Xteink X4 Pro", "2.0.0", "ESP32-S3 rev 0", "16 MB", "SSD1677", "480x800", "GT911", "Yes", "Yes", "No", "AA:BB:CC:DD:EE:FF"}; return std::string(v[i % 11]); };
  ex::Page page;
  page.scroll = g_host.shScroll;
  expages::build(g_host.shPage, page, env);
  page.pagerPg = g_host.shScroll;
  page.layout(renderer);
  page.scroll = 0;
  if (!page.fits()) fprintf(stderr, "OVERFLOW page %d: content ends at %d (limit 700)\n", g_host.shPage, page.totalHeight() - page.bottomPad);
  if (g_host.shPopup >= 0) page.activate(g_host.shPopup, -1);
  page.render(renderer, expages::dockFor(g_host.shPage), g_host.shFocus);
}

// Lock/sleep wallpaper as drawn full screen (preview of the album image --wpindex of the active mode).
static void renderSleep(GfxRenderer& renderer) {
  SETTINGS.wallpaperMode = static_cast<uint8_t>(g_host.wpMode);
  SETTINGS.wallpaperLast = static_cast<uint8_t>(g_host.wpIndex);
  renderer.clearScreen();
  wallpaper::drawFull(renderer);
}

static const std::vector<PreviewScreen> kScreens = {
    {"sleep", renderSleep},
    {"desktop", renderDesktop},
    {"library", renderLibrary},
    {"shell", renderShell},
    {"reader-menu", renderReaderMenu},
    {"reader", renderReader},
};
const std::vector<PreviewScreen>& previewScreens() { return kScreens; }
const PreviewScreen* findScreen(const std::string& name) {
  for (const auto& s : kScreens)
    if (name == s.name) return &s;
  return nullptr;
}
