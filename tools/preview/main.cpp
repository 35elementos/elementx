#include <cstdlib>
// ElementX host-side screen preview.
//   preview <screen> [--lang pt|en] [--clock-style N] [--time H:M] [--name NAME] [--clock-format 0|1] [--theme N]
//                    [--sd DIR] [--gray] -o out.png
// Renders the firmware's real UI drawing code into the 480x800 portrait
// framebuffer of the X4 Pro and writes it as an 8-bit grayscale PNG.
#include <BoardConfig.h>
#include <EpdFontFamily.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <builtinFonts/all.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <cstring>
#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "components/CoverGridHomeUi.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "components/elementx/ExFonts.h"
#include "host_state.h"
#include "png_writer.h"
#include "screens.h"

GfxRenderer renderer(display);
FontDecompressor fontDecompressor;
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts(), renderer.getTtfFonts());

// Same font set / ids the firmware registers in main.cpp (setupDisplayAndFonts).
static EpdFont n12r(&notosans_12_regular), n12b(&notosans_12_bold), n12i(&notosans_12_italic), n12bi(&notosans_12_bolditalic);
static EpdFont n14r(&notosans_14_regular), n14b(&notosans_14_bold), n14i(&notosans_14_italic), n14bi(&notosans_14_bolditalic);
static EpdFont n16r(&notosans_16_regular), n16b(&notosans_16_bold), n16i(&notosans_16_italic), n16bi(&notosans_16_bolditalic);
static EpdFont n18r(&notosans_18_regular), n18b(&notosans_18_bold), n18i(&notosans_18_italic), n18bi(&notosans_18_bolditalic);
static EpdFont smallFont(&montserrat_8_regular);
static EpdFont u10r(&montserrat_10_regular), u10b(&montserrat_10_bold), u12r(&montserrat_12_regular), u12b(&montserrat_12_bold);
static EpdFontFamily f12(12, &n12r, &n12b, &n12i, &n12bi), f14(14, &n14r, &n14b, &n14i, &n14bi),
    f16(16, &n16r, &n16b, &n16i, &n16bi), f18(18, &n18r, &n18b, &n18i, &n18bi), fSmall(8, &smallFont),
    fUi10(10, &u10r, &u10b), fUi12(12, &u12r, &u12b);

static void setupFonts() {
  fontDecompressor.init();
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);
  renderer.insertFont(NOTOSANS_14_FONT_ID, f14);
  renderer.insertFont(NOTOSANS_12_FONT_ID, f12);
  renderer.insertFont(NOTOSANS_16_FONT_ID, f16);
  renderer.insertFont(NOTOSANS_18_FONT_ID, f18);
  renderer.insertFont(UI_10_FONT_ID, fUi10);
  renderer.insertFont(UI_12_FONT_ID, fUi12);
  renderer.insertFont(SMALL_FONT_ID, fSmall);
  ex::registerFonts(renderer);
}

static bool writeFile(const std::string& path, const std::string& data) {
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  fwrite(data.data(), 1, data.size(), f);
  fclose(f);
  return true;
}

// Fake SD content: a small library, recents list and reading progress.
static void populateFakeSd(const std::string& sdDir) {
  struct Book { const char* file; const char* title; const char* author; const char* cover; int progress; };
  static const Book books[] = {
      {"/Books/dom-casmurro.epub", "Dom Casmurro", "Machado de Assis", "/covers/dom_casmurro.bmp", 64},
      {"/Books/memorias-postumas.epub", "Mem\xC3\xB3rias P\xC3\xB3stumas de Br\xC3\xA1s Cubas", "Machado de Assis",
       "/covers/memorias_postumas.bmp", 100},
      {"/Books/o-cortico.epub", "O Corti\xC3\xA7o", "Alu\xC3\xADsio Azevedo", "/covers/o_cortico.bmp", 12},
      {"/Books/grande-sertao.epub", "Grande Sert\xC3\xA3o: Veredas", "Guimar\xC3\xA3" "es Rosa", "/covers/grande_sertao.bmp", 0},
  };
  mkdir_p(sdDir + "/Books");
  mkdir_p(sdDir + "/.crosspoint");
  for (const auto& b : books) writeFile(sdDir + b.file, "x");
  for (int i = (int)(sizeof(books) / sizeof(books[0])) - 1; i >= 0; --i) {
    RECENT_BOOKS.addBook(books[i].file, books[i].title, books[i].author, books[i].cover);
    g_host.progress[books[i].file] = books[i].progress;
  }
}

static const char* nextArg(int& i, int argc, char** argv) { return ++i < argc ? argv[i] : ""; }

int main(int argc, char** argv) {
  std::string screen, out = "out.png", lang = "pt", sdDir = "./fakesd";
  std::string userName; int hour = 6, minute = 54;
  int clockStyle = 0, clockFormat = 0, theme = CrossPointSettings::COVER_GRID;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "-o") out = nextArg(i, argc, argv);
    else if (a == "--lang") lang = nextArg(i, argc, argv);
    else if (a == "--clock-style") clockStyle = atoi(nextArg(i, argc, argv));
    else if (a == "--clock-format") clockFormat = atoi(nextArg(i, argc, argv));
    else if (a == "--theme") theme = atoi(nextArg(i, argc, argv));
    else if (a == "--time") sscanf(nextArg(i, argc, argv), "%d:%d", &hour, &minute);
    else if (a == "--name") userName = nextArg(i, argc, argv);
    else if (a == "--sd") sdDir = nextArg(i, argc, argv);
    else if (a == "--filter") g_host.libFilter = atoi(nextArg(i, argc, argv));
    else if (a == "--sort") g_host.libSort = atoi(nextArg(i, argc, argv));
    else if (a == "--anchor") g_host.libAnchor = atoi(nextArg(i, argc, argv));
    else if (a == "--query") g_host.libQuery = nextArg(i, argc, argv);
    else if (a == "--search-open") g_host.libSearchOpen = true;
    else if (a == "--orient") g_host.orient = atoi(nextArg(i, argc, argv));
    else if (a == "--more") g_host.rdMore = 1;
    else if (a == "--preset") g_host.rdPreset = atoi(nextArg(i, argc, argv));
    else if (a == "--my") g_host.rdMy = 1;
    else if (a == "--sheet") g_host.rdSheet = atoi(nextArg(i, argc, argv));
    else if (a == "--scroll") g_host.rdScroll = atoi(nextArg(i, argc, argv));
    else if (a == "--font") g_host.rdFont = atoi(nextArg(i, argc, argv));
    else if (a == "--focus") g_host.rdFocus = atoi(nextArg(i, argc, argv));
    else if (a == "--nfonts") g_host.rdFonts = atoi(nextArg(i, argc, argv));
    else if (a == "--indicator") g_host.rdInd = 1;
    else if (a == "--chap") g_host.rdChap = atoi(nextArg(i, argc, argv));
    else if (a == "--rdquery") g_host.rdQuery = atoi(nextArg(i, argc, argv));
    else if (a == "--press") g_host.shPress = atoi(nextArg(i, argc, argv));
    else if (a == "--page") g_host.shPage = atoi(nextArg(i, argc, argv));
    else if (a == "--pscroll") g_host.shScroll = atoi(nextArg(i, argc, argv));
    else if (a == "--pfocus") g_host.shFocus = atoi(nextArg(i, argc, argv));
    else if (a == "--popup") g_host.shPopup = atoi(nextArg(i, argc, argv));
    else if (a == "--step") g_host.shStep = atoi(nextArg(i, argc, argv));
    else if (a == "--tab") g_host.shTab = atoi(nextArg(i, argc, argv));
    else if (a == "--wpmode") g_host.wpMode = atoi(nextArg(i, argc, argv));
    else if (a == "--wpindex") g_host.wpIndex = atoi(nextArg(i, argc, argv));
    else if (a == "--wpremove") g_host.wpRemove = true;
    else if (a == "--vpage") g_host.vPage = atoi(nextArg(i, argc, argv));
    else if (a == "--vsel") g_host.vSel = atoi(nextArg(i, argc, argv));
    else if (a == "--vcount") g_host.vCount = atoi(nextArg(i, argc, argv));
    else if (a == "--dpage") g_host.dPage = atoi(nextArg(i, argc, argv));
    else if (a == "--dword") g_host.dWord = atoi(nextArg(i, argc, argv));
    else if (a == "--dlong") g_host.dLong = true;
    else if (a == "--dnf") g_host.dNf = true;
    else if (a == "--hpage") g_host.hPage = atoi(nextArg(i, argc, argv));
    else if (a == "--hsel") g_host.hSel = atoi(nextArg(i, argc, argv));
    else if (a == "--hbook") g_host.hBook = true;
    else if (a == "--hnotice") g_host.hNotice = true;
    else if (a == "--sel") g_host.sel = atoi(nextArg(i, argc, argv));
    else if (a == "--selbelow") g_host.selBelow = true;
    else if (a == "--hl") g_host.hlPage = true;
    else if (a == "--bookmark") g_host.rdBookmark = true;
    else if (a == "--dark") g_host.rdDark = true;
    else if (a[0] != '-') screen = a;
    else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
  }
  if (screen.empty()) {
    fprintf(stderr, "usage: preview <screen> [--lang pt|en] [--clock-style N] [--time H:M] [--name NAME] [--clock-format 0|1] [--theme N] [--sd DIR] -o out.png\nscreens:");
    for (const auto& s : previewScreens()) fprintf(stderr, " %s", s.name);
    fprintf(stderr, "\n");
    return 2;
  }

  // Injected device state: Thu 10 Dec 2026, 06:54, battery 99%.
  g_host.now = {};
  g_host.now.tm_year = 2026 - 1900; g_host.now.tm_mon = 11; g_host.now.tm_mday = 10;
  g_host.now.tm_hour = hour; g_host.now.tm_min = minute; g_host.now.tm_wday = 4; g_host.now.tm_yday = 343;
  g_host.battery = std::getenv("PREVIEW_BATTERY") ? std::atoi(std::getenv("PREVIEW_BATTERY")) : 99;  // PREVIEW_BATTERY=40
  g_host.sdRoot = sdDir;
  Storage.begin();
  halClock.begin();

  SETTINGS.uiTheme = (uint8_t)theme;
  SETTINGS.clockStyle = (uint8_t)clockStyle;
  strncpy(SETTINGS.userName, userName.c_str(), sizeof(SETTINGS.userName) - 1);
  SETTINGS.clockFormat = (uint8_t)clockFormat;
  SETTINGS.orientation = CrossPointSettings::PORTRAIT;
  I18N.setLanguage(lang == "en" ? Language::EN : Language::PT);
  SETTINGS.language = (uint8_t)I18N.getLanguage();

  renderer.begin();
  {
    static const GfxRenderer::Orientation kOr[] = {GfxRenderer::Portrait, GfxRenderer::LandscapeClockwise,
                                                   GfxRenderer::PortraitInverted, GfxRenderer::LandscapeCounterClockwise};
    renderer.setOrientation(kOr[g_host.orient & 3]);
  }
  setupFonts();
  UITheme::getInstance().reload();
  populateFakeSd(sdDir);

  const PreviewScreen* s = findScreen(screen);
  if (!s) { fprintf(stderr, "unknown screen '%s'\n", screen.c_str()); return 2; }
  renderer.clearScreen();
  s->render(renderer);

  // Unrotate the panel framebuffer into the logical portrait image.
  const int W = renderer.getScreenWidth(), H = renderer.getScreenHeight();
  const uint8_t* fb = display.getFrameBuffer();
  std::vector<uint8_t> img((size_t)W * H);
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      int px, py;
      switch (renderer.getOrientation()) {
        case GfxRenderer::Portrait: px = y; py = 480 - 1 - x; break;
        case GfxRenderer::PortraitInverted: px = 800 - 1 - y; py = x; break;
        case GfxRenderer::LandscapeClockwise: px = 800 - 1 - x; py = 480 - 1 - y; break;
        default: px = x; py = y; break;
      }
      const bool white = fb[(size_t)py * 100 + px / 8] & (0x80 >> (px % 8));
      img[(size_t)y * W + x] = white ? 255 : 0;
    }
  if (!writePngGray(out.c_str(), img.data(), W, H)) { fprintf(stderr, "cannot write %s\n", out.c_str()); return 1; }
  fprintf(stderr, "%s -> %s (%dx%d)\n", screen.c_str(), out.c_str(), W, H);
  return 0;
}
