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
#include "activities/reader/VocabularyListActivity.h"
#include "activities/reader/HighlightsListActivity.h"
#include "activities/reader/ClipSelectionActivity.h"
#include "activities/util/QuickBarUi.h"
#include "activities/reader/DictionaryDefinitionActivity.h"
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
  act.total = N;
  act.filter = g_host.libFilter; act.sort = g_host.libSort;
  act.searchOpen = g_host.libSearchOpen; act.query = g_host.libQuery;
  act.buildAnchors();
  act.anchor = g_host.libAnchor;
  act.render(RenderLock(RenderLock::Mode::Try));
}


// VocabularyListActivity::render() over fake saved words (loadEntries() needs /Vocabulary.txt).
static void renderVocab(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  VocabularyListActivity act(renderer, input);
  struct W { const char* word; const char* def; const char* book; const char* chap; int page; };
  static const W words[] = {
      {"ressaca", "substantivo feminino \xC2\xB7 Movimento forte das ondas do mar ao quebrarem na praia; agita\xC3\xA7\xC3\xA3o violenta.", "Dom Casmurro", "Cap\xC3\xADtulo XXXII", 98},
      {"casmurro", "adjetivo \xC2\xB7 Que \xC3\xA9 teimoso, fechado em si; carrancudo e calado.", "Dom Casmurro", "Cap\xC3\xADtulo I", 12},
      {"imagina\xC3\xA7\xC3\xA3o", "substantivo feminino \xC2\xB7 Faculdade de criar imagens mentais; fantasia.", "Dom Casmurro", "Cap\xC3\xADtulo II", 15},
      {"ironia", "substantivo feminino \xC2\xB7 Figura em que se diz o contr\xC3\xA1rio do que se pensa, com tom de zombaria.", "Mem\xC3\xB3rias P\xC3\xB3stumas de Br\xC3\xA1s Cubas", "Cap\xC3\xADtulo VII", 40},
      {"lacuna", "substantivo feminino \xC2\xB7 Espa\xC3\xA7o vazio; falha ou omiss\xC3\xA3o num texto.", "O Alienista", "", 7},
      {"apelido", "substantivo masculino \xC2\xB7 Nome que se d\xC3\xA1 a algu\xC3\xA9m al\xC3\xA9m do nome pr\xC3\xB3prio.", "Dom Casmurro", "Cap\xC3\xADtulo I", 11},
      {"mirar", "verbo transitivo \xC2\xB7 Olhar fixamente; apontar para.", "Iracema", "Cap\xC3\xADtulo III", 21},
      {"trem", "substantivo masculino \xC2\xB7 Comboio ferrovi\xC3\xA1rio; conjunto de vag\xC3\xB5" "es puxados por uma locomotiva.", "Dom Casmurro", "Cap\xC3\xADtulo I", 10},
  };
  const int n = std::min<int>(g_host.vCount, 8);
  for (int i = 0; i < n; ++i) {
    VocabularyListActivity::Entry e;
    e.word = e.headword = words[i].word; e.snippet = words[i].def; e.title = words[i].book; e.chapter = words[i].chap;
    e.page = words[i].page; e.fileOffset = i * 400;
    act.entries.push_back(std::move(e));
  }
  act.pg = g_host.vPage;
  act.sel = g_host.vSel >= 0 ? g_host.vSel : act.pg * VocabularyListActivity::kRowsPerPage;
  act.focusShown = g_host.vSel >= 0;
  act.render(RenderLock(RenderLock::Mode::Try));
}

static void drawFakePage(GfxRenderer& r);
// Pull-down quick bar over the fake page.
static void renderQuickBar(GfxRenderer& renderer) {
  renderer.clearScreen();
  drawFakePage(renderer);
  qb::Data d;
  d.brightness = 62; d.warmth = 40; d.night = false; d.touchOn = true; d.ble = true;
  d.orientation = g_host.orient;
  qb::Bar bar;
  bar.draw(renderer, d);
}

// DictionaryDefinitionActivity popup card on a blank page; tools/preview/b4.py composites it over the fake page.
static void renderDict(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  const bool lng = g_host.dLong;
  std::string def = "substantivo feminino\nMovimento forte das ondas do mar ao quebrarem na praia.";
  if (lng) def += "\nAgita\xC3\xA7\xC3\xA3o violenta das \xC3\xA1guas, com ondas que avan\xC3\xA7" "am sobre a costa.\nFigurado: perturba\xC3\xA7\xC3\xA3o, turbul\xC3\xAA" "ncia dos sentimentos ou das circunst\xC3\xA2ncias.\nMar\xC3\xA9 alta que invade a orla; ressaca do mar.\nMal-estar f\xC3\xADsico depois de beber \xC3\xA1lcool em excesso; efeito do dia seguinte, com dor de cabe\xC3\xA7" "a e enjoo.\nEstado de abatimento e cansa\xC3\xA7o que se segue a uma emo\xC3\xA7\xC3\xA3o ou esfor\xC3\xA7o intenso.\nExpress\xC3\xA3o: olhos de ressaca \xE2\x80\x94 olhos que arrastam, que puxam para dentro como a mar\xC3\xA9 (Machado de Assis, Dom Casmurro).";
  else def = "substantivo feminino\nMovimento forte das ondas do mar ao quebrarem na praia; agita\xC3\xA7\xC3\xA3o violenta das \xC3\xA1guas.";
  if (g_host.dNf) def = ex::T("Sem defini\xC3\xA7\xC3\xA3o", "No definition");
  DictionaryDefinitionActivity act(renderer, input, "ressaca", def, false);
  act.enablePopup(std::make_unique<Page>(), 32, 62, SETTINGS.getReaderFontId());
  if (g_host.dNf) act.setNotFoundCard();
  // Anchor = the looked-up word (screen rows); dWord > 0 overrides its top row.
  const int wordTop = g_host.dWord > 0 ? g_host.dWord : 230;
  act.setAnchor(wordTop, wordTop + 28);
  {
    constexpr int kGap = 14;
    const int h = renderer.getScreenHeight() - 0 - 0;
    act.popupMaxH = std::max(h - (wordTop + 28 + kGap), wordTop - kGap);
    act.popupH = act.popupMaxH;
  }
  act.prepareDefinition(act.content);
  act.fitPopupHeight();
  act.content.currentPage = std::min(g_host.dPage, act.content.totalPages - 1);
  const Rect c = act.cardRect();
  fprintf(stderr, "CARDBOX %d %d %d %d pages=%d\n", c.x, c.y, c.width, c.height, act.content.totalPages);
  act.render(RenderLock(RenderLock::Mode::Try));
}

// Saved highlight spans on the fake page (paragraph 0): word index ranges.
struct HlSpan { const char* from; int count; };
static const HlSpan kSavedHighlights[] = {{"falou", 6}, {"recitando-me", 2}};
static int g_selTop = 0, g_selBottom = 0, g_selX0 = 0, g_selX1 = 0, g_selY0 = 0, g_selY1 = 0;

static int splitWords(const std::string& line, std::vector<std::string>& out) {
  out.clear();
  size_t pos = 0;
  while (pos <= line.size()) {
    size_t sp = line.find(' ', pos);
    out.push_back(line.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos));
    if (sp == std::string::npos) break;
    pos = sp + 1;
  }
  return static_cast<int>(out.size());
}

// The page underneath the reader overlay (reader chrome is painted over a live page). Word-level gray fills
// reproduce the reader's saved highlights (--hl) and the live selection (--sel 1|2: "lua" / "falou da lua ...").
static void drawFakePage(GfxRenderer& r) {
  const bool pt = I18N.getLanguage() == Language::PT;
  const char* para[] = {
      pt ? "Uma noite destas, vindo da cidade para o Engenho Novo, encontrei no trem da Central um rapaz aqui do bairro, que eu conheço de vista e de chapéu. Cumprimentou-me, sentou-se ao pé de mim, falou da lua e dos ministros, e acabou recitando-me versos."
         : "One evening, coming from the city to Engenho Novo, I met on the Central train a young man from the neighbourhood, whom I knew by sight and by his hat. He greeted me, sat down beside me, spoke of the moon and the ministers, and ended by reciting verses to me.",
      pt ? "A viagem era curta, e os versos pareciam não ter fim. Dei-lhe a atenção que as conveniências pediam, mas no fim da segunda página já cochilava, até que o trem parou e ele, ofendido, calou-se."
         : "The journey was short, and the verses seemed to have no end. I gave him the attention that courtesy required, but by the second page I was dozing, until the train stopped and he, offended, fell silent."};
  int y = 62;
  const int w = r.getScreenWidth() - 64;
  int paraIndex = 0;
  for (const char* p : para) {
    std::string rest = p;
    std::vector<std::string> all;
    splitWords(rest, all);
    std::vector<char> hl(all.size(), 0), selw(all.size(), 0);
    if (paraIndex == 0 && pt) {
      for (const auto& span : kSavedHighlights)
        for (size_t i = 0; i < all.size(); ++i)
          if (all[i].rfind(span.from, 0) == 0)
            for (int k = 0; k < span.count && i + k < all.size(); ++k) hl[i + k] = 1;
      if (!g_host.hlPage) std::fill(hl.begin(), hl.end(), 0);
      const int n = g_host.sel == 1 ? 1 : (g_host.sel == 2 ? 6 : 0);
      for (size_t i = 0; i < all.size() && n; ++i)
        if (all[i].rfind(g_host.sel == 1 ? "lua" : "falou", 0) == 0)
          for (int k = 0; k < n; ++k) selw[i + k] = 1;
    }
    size_t consumed = 0;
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
      std::vector<std::string> lw;
      splitWords(line, lw);
      std::string prefix;
      for (size_t i = 0; i < lw.size(); ++i) {
        const int x = 32 + r.getTextWidth(NOTOSANS_12_FONT_ID, prefix.c_str());
        const int ww = r.getTextWidth(NOTOSANS_12_FONT_ID, (prefix + lw[i]).c_str()) - r.getTextWidth(NOTOSANS_12_FONT_ID, prefix.c_str());
        const int space = r.getTextWidth(NOTOSANS_12_FONT_ID, (prefix + lw[i] + " ").c_str()) - x + 32 - ww;
        const bool h = consumed + i < hl.size() && (hl[consumed + i] || selw[consumed + i]);
        if (h) {
          const bool next = i + 1 < lw.size() && consumed + i + 1 < hl.size() && (hl[consumed + i + 1] || selw[consumed + i + 1]);
          r.fillRect(x, y + 26, ww + (next ? space : 0), 2, true);
        }
        if (consumed + i < selw.size() && selw[consumed + i]) {
          if (g_selTop == 0) { g_selTop = y; g_selX0 = x; g_selY0 = y; }
          g_selBottom = y + 28;
          g_selX1 = x + ww;
          g_selY1 = y;
        }
        prefix += lw[i] + " ";
      }
      r.drawText(NOTOSANS_12_FONT_ID, 32, y, line.c_str());
      consumed += lw.size();
      y += 30;
      rest = line.size() >= rest.size() ? "" : rest.substr(line.size() + 1);
    }
    y += 15;
    ++paraIndex;
  }
  if (g_host.sel) {
    GUI.drawSelectionHandle(r, Rect{g_selX0 - 24, g_selY0 + 28, 24, 24}, true);
    GUI.drawSelectionHandle(r, Rect{g_selX1, g_selY1 + 28, 24, 24}, false);
  }
}

// ClipSelectionActivity card over the fake page: --sel 1 (one word) or 2 (passage); --selbelow places the passage near the top.
static void renderSelCard(GfxRenderer& renderer) {
  renderer.clearScreen();
  drawFakePage(renderer);
  MappedInputManager input(gpio, renderer);
  ClipSelectionActivity act(renderer, input, {}, 32, 62);
  act.words = std::make_unique<ClipSelectionActivity::WordBox[]>(2);
  const bool one = g_host.sel == 1;
  act.words[0].y = static_cast<int16_t>(g_selTop);
  act.words[0].height = 28;
  act.words[1].y = static_cast<int16_t>(g_selBottom - 28);
  act.words[1].height = 28;
  act.wordCount = 2;
  act.rangeStart = 0;
  act.selected = 1;
  act.currentPageOffset = 0;
  act.cardLines = renderer.wrappedText(ex::F_14_SB, one ? "lua" : "falou da lua e dos ministros, e acabou recitando-me versos.", 360, 3);
  act.cardTitle = one ? std::string(ex::T("PALAVRA SELECIONADA", "SELECTED WORD"))
                      : std::string(ex::T("TRECHO SELECIONADO", "SELECTED PASSAGE")) + " \xC2\xB7 6 " + ex::T("PALAVRAS", "WORDS");
  const char* labels1[] = {ex::T("Destacar", "Highlight"), ex::T("Dicion\xC3\xA1rio", "Dictionary"), ex::T("Copiar", "Copy"), ex::T("Estender", "Extend")};
  const char* labels2[] = {ex::T("Destacar trecho", "Highlight passage"), ex::T("Copiar", "Copy"), ex::T("Dicion\xC3\xA1rio", "Dictionary")};
  act.cardCount = one ? 4 : 3;
  (void)labels1; (void)labels2;
  using CC = ClipSelectionActivity::CardChoice;
  static const CC c1[] = {CC::Highlight, CC::Lookup, CC::Copy, CC::Extend};
  static const CC c2[] = {CC::Highlight, CC::Copy, CC::Lookup};
  for (int i = 0; i < act.cardCount; ++i) act.cardChoices[i] = one ? c1[i] : c2[i];
  act.cardFocus = act.cardPrimary = 0;
  act.cardOpen = true;
  act.drawCard();
  const Rect c = act.cardBounds();
  fprintf(stderr, "CARDBOX %d %d %d %d\n", c.x, c.y, c.width, c.height);
}

// HighlightsListActivity over a fake store: books page (default) or one book's highlights (--hbook).
static void previewFakeBooks(HighlightsListActivity& act) {
  struct B { const char* title; const char* author; int count; };
  static const B books[] = {{"Dom Casmurro", "Machado de Assis", 7}, {"Mem\xC3\xB3rias P\xC3\xB3" "stumas de Br\xC3\xA1s Cubas", "Machado de Assis", 3},
                            {"O Alienista", "Machado de Assis", 1}, {"Iracema", "Jos\xC3\xA9 de Alencar", 2}, {"Quincas Borba", "Machado de Assis", 4},
                            {"Vidas Secas", "Graciliano Ramos", 5}, {"O Corti\xC3\xA7o", "Alu\xC3\xADsio Azevedo", 2}};
  for (const auto& b : books) {
    HighlightsListActivity::BookRow row;
    row.title = b.title; row.author = b.author; row.count = static_cast<uint16_t>(b.count); row.storePath = row.bookPath = "/x";
    act.books.push_back(std::move(row));
  }
}
void previewAddClipping(const char* chapter, unsigned page, const char* text);
static void renderHighlights(GfxRenderer& renderer) {
  MappedInputManager input(gpio, renderer);
  HighlightsListActivity act(renderer, input);
  previewFakeBooks(act);
  static const struct { const char* ch; unsigned pg; const char* text; } clips[] = {
      {"Cap\xC3\xADtulo I \xE2\x80\x94 Do t\xC3\xADtulo", 3, "falou da lua e dos ministros, e acabou recitando-me versos."},
      {"Cap\xC3\xADtulo II \xE2\x80\x94 Do livro", 11, "Os olhos de ressaca de Capitu: n\xC3\xA3o eram de ressaca, mas de cigana oblíqua e dissimulada, que puxavam a gente para dentro como a mar\xC3\xA9 vazante."},
      {"Cap\xC3\xADtulo III \xE2\x80\x94 A den\xC3\xBAncia", 15, "Sou eu mesmo o homem da noite, a quem a gente chamava Dom Casmurro."},
      {"Cap\xC3\xADtulo IV \xE2\x80\x94 A id\xC3\xA9ia", 21, "Tudo o que a vida tem de bom \xC3\xA9 a hora em que se acaba de comer, e o resto \xC3\xA9 conversa para adiar o sono."},
      {"Cap\xC3\xADtulo V \xE2\x80\x94 O agregado", 28, "Vag\xC3\xB5" "es puxados por uma locomotiva; a viagem era curta, e os versos pareciam n\xC3\xA3o ter fim."},
      {"Cap\xC3\xADtulo VI \xE2\x80\x94 Tio Cosme", 33, "A mem\xC3\xB3ria \xC3\xA9 uma ilha de edi\xC3\xA7\xC3\xA3o."},
      {"Cap\xC3\xADtulo VII \xE2\x80\x94 D. Paula", 38, "Ressaca: movimento forte das ondas do mar."}};
  if (g_host.hBook) {
    for (const auto& c : clips) previewAddClipping(c.ch, c.pg, c.text);
    act.mode = HighlightsListActivity::Mode::Highlights;
    act.currentBook = 0;
  }
  act.pg = g_host.hPage;
  act.sel = g_host.hSel >= 0 ? g_host.hSel : act.pg * act.rowsPerPage();
  act.focusShown = g_host.hSel >= 0;
  if (g_host.hNotice) act.showExportResult(true, "/Highlights-Dom_Casmurro.md");
  act.render(RenderLock(RenderLock::Mode::Try));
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
  renderer.fillRect(0, 0, renderer.getScreenWidth(), 36, false);
  if (!g_host.rdBookmark) ex::statusBar(renderer);  // the real reader has no status bar (ribbon hangs from the top edge)
  rs::drawFooter(renderer, "Cap\xC3\xADtulo I \xE2\x80\x94 Do t\xC3\xADtulo");
  if (g_host.rdBookmark) rs::drawRibbon(renderer);
  rs::Data d;
  d.bookmarked = g_host.rdBookmark;
  d.fonts = {"Noto Sans", "Newsreader", "Garamond", "Bitter", "Playfair", "Montserrat", "Lora", "Merriweather", "Charter"};
  d.fonts.resize(std::max(1, std::min<int>(g_host.rdFonts, (int)d.fonts.size())));
  d.fontIdx = std::min<int>(g_host.rdFont, (int)d.fonts.size() - 1);
  { static const int ps[] = {128, 142, 192}; d.sizePct = (g_host.rdPreset >= 0 && g_host.rdPreset < 3) ? ps[g_host.rdPreset] : 100; }
  d.spacing = 1; d.align = 1; d.margin = 1; d.bionic = false; d.autoIdx = 0;
  d.preset = g_host.rdPreset; d.myValid = g_host.rdMy != 0; d.autoIdx = 2; d.bionic = g_host.rdMore && g_host.rdMy;
  d.bookTitle = "Dom Casmurro";
  d.chapCount = 14; d.chapCur = g_host.rdChap; d.bookPct = 64;
  static const char* const titles[] = {"Cap\xC3\xADtulo I \xE2\x80\x94 Do t\xC3\xADtulo", "Cap\xC3\xADtulo II \xE2\x80\x94 Do livro", "Cap\xC3\xADtulo III \xE2\x80\x94 A den\xC3\xBAncia", "Cap\xC3\xADtulo IV \xE2\x80\x94 A id\xC3\xA9ia", "Cap\xC3\xADtulo V \xE2\x80\x94 O agregado", "Cap\xC3\xADtulo VI \xE2\x80\x94 Tio Cosme", "Cap\xC3\xADtulo VII \xE2\x80\x94 D. Paula", "Cap\xC3\xADtulo VIII \xE2\x80\x94 \xC3\x89 tempo", "Cap\xC3\xADtulo IX \xE2\x80\x94 A \xC3\xB3pera", "Cap\xC3\xADtulo X \xE2\x80\x94 Aceito a teoria", "Cap\xC3\xADtulo XI \xE2\x80\x94 Uma id\xC3\xA9ia sa\xC3\xAD" "da", "Cap\xC3\xADtulo XII \xE2\x80\x94 Uma vara de marmelo", "Cap\xC3\xADtulo XIII \xE2\x80\x94 Capitu", "Cap\xC3\xADtulo XIV \xE2\x80\x94 O primeiro filho"};
  d.chapRow = [](int i) { rs::ChapRow c; c.title = titles[i]; c.pct = 60 + i * 3; return c; };
  d.dark = g_host.rdDark;
  if (g_host.rdQuery) {
    d.query = "capitu"; d.searched = true;
    d.results = {{12, "Capitu era Capitu, isto \xC3\xA9, uma criatura muito particular"}, {13, "\xE2\x80\xA6os olhos de Capitu, olhos de ressaca\xE2\x80\xA6"}};
  }
  rs::Sheets sh;
  sh.kind = (rs::Kind)g_host.rdSheet;
  sh.scroll = g_host.rdScroll;
  sh.textPage = g_host.rdMore;
  sh.focus = g_host.rdFocus;
  if (d.fonts.size() > rs::Sheets::kChipsOneRow) sh.chipScroll = (d.fontIdx / rs::Sheets::kChipsPerPage) * rs::Sheets::kChipsPerPage;
  sh.chapPage = g_host.rdChap / rs::Sheets::kChapsPerPage;
  sh.draw(renderer, d);
  if (g_host.rdInd) rs::drawIndicator(renderer, "Brilho 70% \xC2\xB7 Neutra");
}

// Boot screen (BootActivity::onEnter drawing).
#include "ElementXVersion.h"
#include "fontIds.h"
#include "images/LogoElementX.h"
static void renderBoot(GfxRenderer& renderer) {
  const auto w = renderer.getScreenWidth(), h = renderer.getScreenHeight();
  renderer.clearScreen(0x00);
  renderer.drawImage(LogoElementX, (w - kLogoElementXScreenW) / 2, ((h - kLogoElementXScreenH) / 2 - 24) & ~7, kLogoElementXW,
                     kLogoElementXH);
  renderer.drawCenteredText(SMALL_FONT_ID, h / 2 + 130, tr(STR_BOOTING), false);
  renderer.drawCenteredText(SMALL_FONT_ID, h - 30, "ElementX " ELEMENTX_VERSION, false);
}

// Bluetooth page-turner list: the real translated strings of BleSettingsActivity in ElementX list rows.
static void renderBle(GfxRenderer& renderer) {
  ex::textCY(renderer, ex::F_28_SB, 24, 60, tr(STR_BT_PAGE_TURNER));
  const char* rows[][2] = {{tr(STR_BT_SCAN), nullptr},
                           {tr(STR_BT_PAIRED_REMOTES), tr(STR_BT_NO_REMOTES)},
                           {tr(STR_BT_MAP_BUTTONS), tr(STR_BT_CONNECT_REMOTE)},
                           {tr(STR_BT_NEXT_CHAPTER), tr(STR_BT_PRESS_REMOTE)}};
  for (int i = 0; i < 4; ++i) ex::listRow(renderer, ex::Box{16, 110 + i * 72, 448, 68}, ex::Ic::Bluetooth, rows[i][0], rows[i][1] ? rows[i][1] : "");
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
  if (g_host.shPress >= 0) {
    ex::Box pb{0, 0, 0, 0};
    int prad = 16;
    if (g_host.shPress >= 100) {  // 100 + i: dock button i
      pb = ex::dockButton(g_host.shPress - 100);
      prad = pb.w / 2;
      renderer.invertRoundedRect(pb.x, pb.y, pb.w, pb.h, prad);
    } else if (page.pressBox(g_host.shPress, -1, pb, prad)) {
      renderer.invertRoundedRect(pb.x, pb.y, pb.w, pb.h, prad);
    }
  }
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
    {"vocab", renderVocab},
    {"highlights", renderHighlights},
    {"selcard", renderSelCard},
    {"dict", renderDict},
    {"quickbar", renderQuickBar},
    {"boot", renderBoot},
    {"ble", renderBle},
};
const std::vector<PreviewScreen>& previewScreens() { return kScreens; }
const PreviewScreen* findScreen(const std::string& name) {
  for (const auto& s : kScreens)
    if (name == s.name) return &s;
  return nullptr;
}

// Host-preview stubs for code the dictionary card links but never uses with plain definitions.
#include "util/HtmlToPlainText.h"
std::string htmlToPlainText(const std::string& html, char) { return html; }
void Page::render(GfxRenderer&, int, int, int) const {}
