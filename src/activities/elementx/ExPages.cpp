#include "ExPages.h"
#include "components/elementx/ExLogo.h"
#include "ElementXVersion.h"
#include "util/ReflowTiming.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#include "CrossPointSettings.h"
#include "HomeButtonSettings.h"
#include "SettingsList.h"
#include "activities/reader/ReaderSheets.h"
#include "components/elementx/ExWallpaper.h"
#include "network/UpdateNotice.h"
#include "util/Timezones.h"
#include "util/DictionaryRegistry.h"
#include "util/NightLight.h"
#include "util/ReadingStats.h"

namespace expages {
namespace {
using namespace ex;

int g_setupStep = 0;
int g_transferTab = 0;
bool g_wpRemove = false;

void save() { SETTINGS.saveToFile(); }

Row mk(Row::Kind k, const char* t, const char* d) {
  Row r;
  r.kind = k;
  r.title = t;
  r.desc = d ? d : "";
  return r;
}
Row sw(const char* t, const char* d, std::function<bool()> g, std::function<void(bool)> s) {
  Row r = mk(Row::Switch, t, d);
  r.on = std::move(g);
  r.setOn = std::move(s);
  return r;
}
Row swU8(const char* t, const char* d, uint8_t CrossPointSettings::* p) {
  return sw(t, d, [p] { return SETTINGS.*p != 0; }, [p](bool v) { SETTINGS.*p = v ? 1 : 0; save(); });
}
Row soonSw(const char* t, const char* d, bool on = false) {
  Row r = mk(Row::Switch, t, d);
  r.soon = true;
  r.on = [on] { return on; };
  return r;
}
Row soonSel(const char* t, const char* d, std::vector<std::string> labels, int idx) {
  Row r = mk(Row::Select, t, d);
  r.soon = true;
  r.options = std::move(labels);
  r.index = [idx] { return idx; };
  return r;
}
Row soonInfo(const char* t, const char* d) {
  Row r = mk(Row::Info, t, d);
  r.soon = true;
  return r;
}
Row sel(const char* t, const char* d, std::vector<std::string> labels, std::function<int()> idx, std::function<void(int)> ch) {
  Row r = mk(Row::Select, t, d);
  r.options = std::move(labels);
  r.index = std::move(idx);
  r.choose = std::move(ch);
  return r;
}
Row selU8(const char* t, const char* d, uint8_t CrossPointSettings::* p, std::vector<std::string> labels) {
  const int n = static_cast<int>(labels.size());
  return sel(t, d, std::move(labels), [p, n] { return std::min<int>(SETTINGS.*p, n - 1); },
             [p](int i) { SETTINGS.*p = static_cast<uint8_t>(i); save(); });
}
Row nav(const char* t, const char* d, std::function<void()> go, Ic icon = Ic::Count) {
  Row r = mk(Row::Nav, t, d);
  r.go = std::move(go);
  r.icon = icon;
  return r;
}
Row slider(const char* t, int lo, int hi, int step, std::function<int()> g, std::function<void(int)> s,
           std::function<std::string()> v) {
  Row r = mk(Row::Slider, t, "");
  r.min = lo;
  r.max = hi;
  r.step = step;
  r.get = std::move(g);
  r.set = std::move(s);
  r.value = std::move(v);
  return r;
}

Block sec(const char* t) {
  Block b;
  b.kind = Block::Sec;
  b.text = t;
  return b;
}
Block note(const char* t) {
  Block b;
  b.kind = Block::Note;
  b.text = t;
  return b;
}
Block card(std::vector<Row> rows, int pad = 0) {
  Block b;
  b.kind = Block::Card;
  b.rows = std::move(rows);
  b.pad = pad;
  return b;
}
Block buttons(std::vector<Btn> btns) {
  Block b;
  b.kind = Block::Buttons;
  b.btns = std::move(btns);
  return b;
}
Block empty(Ic icon, const char* title, const char* text) {
  Block b;
  b.kind = Block::Empty;
  b.icon = icon;
  b.title = title;
  b.text = text;
  return b;
}
Btn btn(const char* l, bool primary, std::function<void()> go, bool soon = false) {
  Btn b;
  b.label = l;
  b.primary = primary;
  b.soon = soon;
  b.go = std::move(go);
  return b;
}

std::string pct(int v) {
  char b[16];
  snprintf(b, sizeof(b), "%d%%", v);
  return b;
}

// ---- shared light rows (Tela and the setup wizard)
Row lightSwitch() {
  return sw("Luz frontal", "Liga e desliga a iluminação da tela", [] { return Frontlight.isOn(); },
            [](bool v) {
              Frontlight.setOn(v);
              SETTINGS.frontlightOn = v ? 1 : 0;
              save();
            });
}
Row darkSwitch(const char* desc) {
  return sw("Modo escuro", desc, [] { return SETTINGS.screenInverted != 0; },
            [](bool v) {
              SETTINGS.screenInverted = v ? 1 : 0;
              save();
            });
}
Row brightnessSlider() {
  return slider("Brilho", 5, 100, 5, [] { return std::max<int>(5, Frontlight.brightness()); },
                [](int v) {
                  Frontlight.setBrightness(static_cast<uint8_t>(v));
                  if (!Frontlight.isOn()) Frontlight.setOn(true);
                  SETTINGS.frontlightBrightness = static_cast<uint8_t>(v);
                  SETTINGS.frontlightOn = 1;
                  save();
                },
                [] { return pct(std::max<int>(5, Frontlight.brightness())); });
}
Row warmthSlider() {
  return slider("Temperatura", 0, 100, 5, [] { return static_cast<int>(Frontlight.warmth()); },
                [](int v) {
                  Frontlight.setWarmth(static_cast<uint8_t>(v));
                  SETTINGS.frontlightWarmth = static_cast<uint8_t>(v);
                  save();
                },
                [] {
                  const int w = Frontlight.warmth();
                  return std::string(w < 34 ? "Fria" : (w > 66 ? "Quente" : "Neutra"));
                });
}

// One button: each tap turns the screen 90 degrees clockwise (0 -> 90 -> 180 -> 270 -> 0 = enum order).
Row rotateRow(const char* t, const char* d) {
  static const char* const kNames[] = {"Retrato 0\xC2\xB0", "Paisagem 90\xC2\xB0", "Invertido 180\xC2\xB0", "Paisagem 270\xC2\xB0"};
  Row r = nav(t, d, [] { SETTINGS.orientation = (SETTINGS.orientation + 1) % CrossPointSettings::ORIENTATION_COUNT; save(); });
  r.rotateIcon = true;
  r.value = [] { return std::string(kNames[SETTINGS.orientation % CrossPointSettings::ORIENTATION_COUNT]); };
  return r;
}

// ---- logo (Sobre / Créditos): the official logo cropped for e-ink (tools/logo/gen_logo.py)
void drawLogo(const GfxRenderer& r, int x, int y) { ex::drawLogoMark(r, x, y); }

Block aboutLogoCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 96;
  b.draw = [](const GfxRenderer& r, int y) {
    card(r, Box{22, y, 436, 96}, 22, false);
    drawLogo(r, 40, y + (96 - ex::kLogoMarkH) / 2);
    ex::drawLogoWord(r, 152, y + 22);
    char v[64];
    snprintf(v, sizeof(v), "ElementX %s", ELEMENTX_VERSION);
    textCY(r, F_14_SB, 152, y + 66, v);
  };
  return b;
}

Block creditsCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 220;
  b.draw = [](const GfxRenderer& r, int y) {
    card(r, Box{22, y, 436, 220}, 22, false);
    drawLogo(r, (480 - ex::kLogoMarkW) / 2, y + 20);
    const char* lines[] = {T("ElementX \xE2\x80\x94 criado por", "ElementX \xE2\x80\x94 created by"), "Wellington Henrique de Freitas"};
    textCY(r, F_14_SB, 240, y + 122, lines[0], Align::Center);
    textCY(r, F_14_SB, 240, y + 144, lines[1], Align::Center);
    textCY(r, F_14_SB, 240, y + 168, "@35elementos", Align::Center);
    textCY(r, F_14_SB, 240, y + 196, T("Base: CrossPoint 2.0.0", "Based on CrossPoint 2.0.0"), Align::Center);
  };
  return b;
}

Block setupProgress() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 44;
  b.draw = [](const GfxRenderer& r, int y) {
    for (int i = 0; i < 2; ++i) {
      const Box bar{26 + i * 32, y + 4, 26, 5};
      if (i <= g_setupStep) r.fillRoundedRect(bar.x, bar.y, bar.w, bar.h, 2, Color::Black);
      else roundBox(r, bar, 2, true, 1, 3);
    }
    const char* const names[] = {T("IDIOMA", "LANGUAGE"), T("LUZ FRONTAL", "FRONTLIGHT")};
    char cap[64];
    snprintf(cap, sizeof(cap), T("PASSO %d DE 2 \xC2\xB7 %s", "STEP %d OF 2 \xC2\xB7 %s"), g_setupStep + 1, names[g_setupStep]);
    textCY(r, F_14_SB, 26, y + 30, cap);
  };
  return b;
}

// ============================================================ pages
void buildTools(ex::Page& p, const Env& e) {
  p.title = "Caixa de ferramentas";
  Block b;
  b.kind = Block::Tiles;
  // One column of full-width buttons (owner's choice): bigger titles, chevron at the right edge.
  auto tile = [&](Ic ic, const char* t, const char* s, std::function<void()> go) {
    Tile x;
    x.icon = ic;
    x.title = t;
    x.sub = s;
    x.wide = true;
    x.go = std::move(go);
    b.tiles.push_back(std::move(x));
  };
  tile(Ic::Folder, "Arquivos", "", [&e] { e.launch(A_FILES); });
  tile(Ic::Transfer, "Transfer\xC3\xAAncia", "", [&e] { e.push(P_TRANSFER); });
  tile(Ic::Chart, "Estat\xC3\xADsticas", "", [&e] { e.push(P_STATS); });
  tile(Ic::Bookmark, "Destaques e vocabul\xC3\xA1rio", "", [&e] { e.push(P_HIGHLIGHTS); });
  tile(Ic::Monitor, "Pap\xC3\xA9is de parede", "", [&e] { e.push(P_WALLPAPERS); });
  p.blocks.push_back(std::move(b));
}

void buildTransfer(ex::Page& p, const Env& e) {
  p.title = "Transfer\xC3\xAAncia";
  Block seg;
  seg.kind = Block::Seg;
  seg.options = {"Wi-Fi", "Modo USB"};
  seg.index = [] { return g_transferTab; };
  seg.choose = [&e](int i) {
    g_transferTab = i;
    e.rebuild();
  };
  p.blocks.push_back(std::move(seg));
  if (g_transferTab == 0) {
    p.blocks.push_back(sec("RECEBER E ENVIAR"));
    p.blocks.push_back(card({nav("Transfer\xC3\xAAncia por Wi-Fi", "Abre a p\xC3\xA1gina de envio do aparelho", [&e] { e.launch(A_WEB_TRANSFER); })}));
  } else {
    Row st = mk(Row::Info, "Modo USB", e.hasUsb ? "Conecte o cabo USB-C para ativar" : "Indispon\xC3\xADvel neste aparelho");
    p.blocks.push_back(card({st}));
    p.blocks.push_back(buttons({btn("Ativar modo USB", true, [&e] { e.launch(A_USB); }, !e.hasUsb)}));
  }
}

// Destaques e vocabulário: hub for the highlight list and the saved-words list (both are full activities).
void buildHighlightsHub(ex::Page& p, const Env& e) {
  p.title = "Destaques e vocabul\xC3\xA1rio";
  p.blocks.push_back(card({nav("Destaques", "Trechos marcados na leitura, por livro", [&e] { e.launch(A_HIGHLIGHTS); }, Ic::Highlighter),
                           nav("Vocabul\xC3\xA1rio", "Palavras salvas pelo dicion\xC3\xA1rio, com a defini\xC3\xA7\xC3\xA3o", [&e] { e.launch(A_VOCABULARY); }, Ic::BookText)}));
  Row dict = mk(Row::Info, "Dicion\xC3\xA1rio", "Segurar uma palavra na leitura abre o verbete");
  dict.icon = Ic::Book;
  dict.value = [] { return std::string(SETTINGS.dictionaryName[0] ? SETTINGS.dictionaryName : "Nenhum"); };
  p.blocks.push_back(card({dict}));
}


// Navigation row that opens another Ajustes page.
Row navTo(const Env& e, const char* t, const char* d, PageId pg, Ic ic = Ic::Count) {
  return nav(t, d, [&e, pg] { e.push(pg); }, ic);
}

// ---- Estatísticas (util/ReadingStats): this week, the last 7 days as bars, totals and the per-book list.
std::string durText(uint32_t secs, bool compact) {
  const uint32_t m = secs / 60, h = m / 60;
  char b[32];
  if (compact) {
    if (h > 0) snprintf(b, sizeof(b), "%luh%02lu", static_cast<unsigned long>(h), static_cast<unsigned long>(m % 60));
    else snprintf(b, sizeof(b), "%lu min", static_cast<unsigned long>(m));
  } else if (h > 0) {
    snprintf(b, sizeof(b), "%lu h %lu min", static_cast<unsigned long>(h), static_cast<unsigned long>(m % 60));
  } else {
    snprintf(b, sizeof(b), "%lu min", static_cast<unsigned long>(m));
  }
  return b;
}

Block statsWeekCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 128;
  b.draw = [](const GfxRenderer& r, int y) {
    namespace rst = readingstats;
    const rst::Data& d = rst::data();
    const int32_t today = rst::today();
    uint32_t pages = 0, secs = 0;
    for (const auto& e : d.days) {
      if (e.day == rst::kNoDay) continue;
      if (today != rst::kNoDay && e.day <= today - 7) continue;
      pages += e.pages;
      secs += e.secs;
    }
    card(r, Box{22, y, 436, 128}, 22, false);
    textCY(r, F_14_SB, 42, y + 26, T("ESTA SEMANA", "THIS WEEK"));
    char pg[16], st[16];
    snprintf(pg, sizeof(pg), "%lu", static_cast<unsigned long>(pages));
    snprintf(st, sizeof(st), "%d", rst::currentStreak(d, today));
    const std::string tm = durText(secs, true);
    const char* nums[3] = {pg, tm.c_str(), st};
    const char* caps[3] = {T("p\xC3\xA1ginas", "pages"), T("de leitura", "reading"), T("dias seguidos", "day streak")};
    for (int i = 0; i < 3; ++i) {
      const int cx = 22 + 436 * (2 * i + 1) / 6;
      textCY(r, F_28_SB, cx, y + 70, nums[i], Align::Center);
      textCY(r, F_14_SB, cx, y + 104, caps[i], Align::Center);
      if (i > 0) r.fillRect(22 + 436 * i / 3, y + 52, 1, 60, true);
    }
  };
  return b;
}

Block statsChartCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 172;
  b.draw = [](const GfxRenderer& r, int y) {
    namespace rst = readingstats;
    const rst::Data& d = rst::data();
    const int32_t today = rst::today();
    card(r, Box{22, y, 436, 172}, 22, false);
    textCY(r, F_14_SB, 42, y + 26, T("P\xC3\x81GINAS POR DIA", "PAGES PER DAY"));
    if (today == rst::kNoDay) {
      textCY(r, F_14_SB, 240, y + 96, T("Ajuste data e hora para ver os dias", "Set the date and time to see the days"), Align::Center);
      return;
    }
    uint32_t vals[7], mx = 1;
    for (int i = 0; i < 7; ++i) {
      const rst::Day* e = rst::findDay(d, today - 6 + i);
      vals[i] = e ? e->pages : 0;
      mx = std::max(mx, vals[i]);
    }
    // 1970-01-01 was a Thursday (index 4 with Sunday = 0).
    static const char* const kDayPt[7] = {"D", "S", "T", "Q", "Q", "S", "S"};
    static const char* const kDayEn[7] = {"S", "M", "T", "W", "T", "F", "S"};
    const int base = y + 136, maxH = 84, slot = 436 / 7;
    for (int i = 0; i < 7; ++i) {
      const int cx = 22 + slot * i + slot / 2;
      const int h = vals[i] ? std::max(4, static_cast<int>(vals[i] * maxH / mx)) : 0;
      if (h > 0) r.fillRoundedRect(cx - 13, base - h, 26, h, 4, Color::Black);
      else r.fillRect(cx - 13, base - 2, 26, 2, true);
      if (vals[i]) {
        char v[12];
        snprintf(v, sizeof(v), "%lu", static_cast<unsigned long>(vals[i]));
        textCY(r, F_14_SB, cx, base - h - 12, v, Align::Center);
      }
      const int wd = static_cast<int>(((today - 6 + i) % 7 + 7 + 4) % 7);
      const bool isToday = i == 6;
      if (isToday) r.fillRoundedRect(cx - 12, base + 6, 24, 22, 11, Color::Black);
      ex::textCY(r, F_14_SB, cx, base + 17, ex::isPortuguese() ? kDayPt[wd] : kDayEn[wd], Align::Center, !isToday);
    }
  };
  return b;
}

void buildStats(ex::Page& p, const Env& e) {
  p.title = "Estat\xC3\xADsticas";
  p.blocks.push_back(statsWeekCard());
  p.blocks.push_back(statsChartCard());
  Row tp = mk(Row::Info, "Total de p\xC3\xA1ginas", "");
  tp.value = [] { return std::to_string(readingstats::data().totalPages); };
  Row tt = mk(Row::Info, "Tempo total", "");
  tt.value = [] { return durText(readingstats::data().totalSecs, false); };
  Row fin = mk(Row::Info, "Livros conclu\xC3\xAD" "dos", "");
  fin.value = [] { return std::to_string(readingstats::data().finished); };
  p.blocks.push_back(card({tp, tt, fin, navTo(e, "Por livro", "", P_STATS_BOOKS)}));
}

void buildStatsBooks(ex::Page& p, const Env&) {
  p.title = "Por livro";
  const readingstats::Data& d = readingstats::data();
  std::vector<const readingstats::Book*> list;
  for (const auto& b : d.books)
    if (b.id != 0) list.push_back(&b);
  std::sort(list.begin(), list.end(), [](auto* a, auto* b) { return a->lastRead > b->lastRead; });
  if (list.empty()) {
    p.blocks.push_back(empty(Ic::Chart, "Nenhuma leitura ainda", "A contagem come\xC3\xA7" "a ao virar as p\xC3\xA1ginas de um livro."));
    return;
  }
  std::vector<Row> rows;
  for (const auto* b : list) {
    char desc[64];
    snprintf(desc, sizeof(desc), "%lu %s \xC2\xB7 %s%s", static_cast<unsigned long>(b->pages), T("p\xC3\xA1ginas", "pages"),
             durText(b->secs, false).c_str(), b->finished ? T(" \xC2\xB7 conclu\xC3\xAD" "do", " \xC2\xB7 finished") : "");
    rows.push_back(mk(Row::Info, b->title[0] ? b->title : "?", desc));
  }
  Block c = card(std::move(rows));
  c.perPage = 5;
  p.blocks.push_back(std::move(c));
}

// Row for one shared-list setting (muse subsets): toggles -> switch, enums -> select, 0-255 values -> slider.
Row rowFromSetting(const SettingInfo& s) {
  const char* title = I18N.get(s.nameId);
  if (s.type == SettingType::TOGGLE && s.valuePtr) {
    auto p = s.valuePtr;
    return sw(title, "", [p] { return SETTINGS.*p != 0; }, [p](bool v) { SETTINGS.*p = v ? 1 : 0; save(); });
  }
  if (s.type == SettingType::ENUM) {
    std::vector<std::string> labels;
    if (!s.enumStringValues.empty()) labels = s.enumStringValues;
    else
      for (StrId id : s.enumLabels()) labels.emplace_back(I18N.get(id));
    const int n = static_cast<int>(labels.size());
    const auto p = s.valuePtr;
    const auto g = s.valueGetter;
    const auto st = s.valueSetter;
    auto get = [p, g, n]() { return std::min<int>(p ? SETTINGS.*p : (g ? g() : 0), std::max(0, n - 1)); };
    auto set = [p, st](int i) {
      if (p) SETTINGS.*p = static_cast<uint8_t>(i);
      else if (st) st(static_cast<uint8_t>(i));
      save();
    };
    if (n == 2 && s.enumStringValues.empty() && s.enumLabels()[0] == StrId::STR_STATE_OFF)
      return sw(title, "", [get] { return get() != 0; }, [set](bool v) { set(v ? 1 : 0); });
    return sel(title, "", std::move(labels), get, set);
  }
  if (s.type == SettingType::VALUE && s.valuePtr) {
    auto p = s.valuePtr;
    return slider(title, s.valueRange.min, s.valueRange.max, std::max<int>(1, s.valueRange.step), [p] { return static_cast<int>(SETTINGS.*p); },
                  [p](int v) { SETTINGS.*p = static_cast<uint8_t>(v); save(); }, [p] { return std::to_string(static_cast<int>(SETTINGS.*p)); });
  }
  return mk(Row::Info, title, "");
}

// A page made of the shared-list rows whose key is in `keys` (rows absent on this board are skipped).
void buildSubset(ex::Page& p, const char* title, std::initializer_list<const char*> keys, const char* intro = nullptr) {
  p.title = title;
  (void)intro;  // no hint paragraphs (DECISIONS.md: Sem textos de dica)
  const auto all = getSettingsList();
  std::vector<Row> rows;
  for (const char* key : keys) {
    for (const auto& s : all) {
      if (s.key && std::strcmp(s.key, key) == 0) {
        rows.push_back(rowFromSetting(s));
        break;
      }
    }
  }
  if (rows.empty()) rows.push_back(mk(Row::Info, "Sem op\xC3\xA7\xC3\xB5""es neste aparelho", ""));
  p.blocks.push_back(card(std::move(rows)));
}

// A newer release seen on the last Wi-Fi visit (UpdateNotice) replaces the row's description.
Row withUpdate(Row r) {
  const std::string& v = updatenotice::available();
  if (!v.empty())
    r.desc = (ex::isPortuguese() ? std::string("Nova vers\xC3\xA3o ") : std::string("New version ")) + v +
             (ex::isPortuguese() ? " dispon\xC3\xADvel" : " available");
  return r;
}

void buildSettingsRoot(ex::Page& p, const Env& e) {
  p.root = true;
  p.title = "Ajustes";
  p.bottomPad = 123;
  p.blocks.push_back(card({navTo(e, "Conta", "Nome do aparelho", P_CONTA, Ic::User),
                           navTo(e, "Geral", "Data e hora, idioma, bloqueio", P_GERAL, Ic::Globe),
                           navTo(e, "Tela", "Luz, atualiza\xC3\xA7\xC3\xA3o, rel\xC3\xB3gio", P_TELA, Ic::Monitor),
                           navTo(e, "Rede", "Wi-Fi, Bluetooth, servi\xC3\xA7os", P_REDE, Ic::Wifi),
                           navTo(e, "Bot\xC3\xB5""es", "Teclas laterais, gestos", P_BOTOES, Ic::Smartphone),
                           navTo(e, "Leitura", "Layout, estilo de leitura", P_LEITURA, Ic::BookOpen),
                           withUpdate(navTo(e, "Sobre", "Atualiza\xC3\xA7\xC3\xA3o, informa\xC3\xA7\xC3\xB5""es", P_SOBRE, Ic::Info))},
                          6));
}

void buildConta(ex::Page& p, const Env& e) {
  p.title = "Conta";
  Row who = mk(Row::Nav, SETTINGS.userName[0] ? SETTINGS.userName : "Seu nome", "Nome do aparelho");
  const char* nm = SETTINGS.userName[0] ? SETTINGS.userName : "S";
  who.avatar = std::string(1, static_cast<char>(toupper(static_cast<unsigned char>(nm[0]))));
  who.go = [&e] { e.launch(A_EDIT_NAME); };
  p.blocks.push_back(card({who}));
}

void buildGeral(ex::Page& p, const Env& e) {
  p.title = "Geral";
  Row dt = navTo(e, "Data e hora", "Fuso hor\xC3\xA1rio e rel\xC3\xB3gio", P_TELA_CLOCK);
  Row lang = nav("Idioma", "Idioma da interface", [&e] { e.launch(A_LANGUAGE); });
  lang.value = [] { return std::string(I18N.getLanguageName(I18N.getLanguage())); };
  p.blocks.push_back(card({dt, lang, navTo(e, "Bloqueio e senha", "Tempo at\xC3\xA9 bloquear e PIN", P_GERAL_LOCK),
                           nav("Configura\xC3\xA7\xC3\xA3o inicial", "Idioma e luz em 2 passos", [&e] { g_setupStep = 0; e.push(P_SETUP); }),
                           navTo(e, "Avan\xC3\xA7""ado", "Ajustes originais do sistema", P_ADV_STOCK)}));
}

void buildGeralLock(ex::Page& p, const Env& e) {
  p.title = "Bloqueio e senha";
  static const int kTimes[] = {1, 5, 15, CrossPointSettings::SLEEP_TIMEOUT_NEVER_MINUTES};
  Row auto_ = sel("Bloqueio autom\xC3\xA1tico", "Tempo at\xC3\xA9 a tela de bloqueio", {"1 minuto", "5 minutos", "15 minutos", "Nunca"},
                  [] {
                    for (int i = 0; i < 4; ++i)
                      if (SETTINGS.sleepTimeoutMinutes == kTimes[i]) return i;
                    return 2;
                  },
                  [](int i) { SETTINGS.sleepTimeoutMinutes = static_cast<uint8_t>(kTimes[i]); save(); });
  auto_.value = [] {
    for (int i = 0; i < 4; ++i)
      if (SETTINGS.sleepTimeoutMinutes == kTimes[i]) {
        static const char* const l[] = {"1 minuto", "5 minutos", "15 minutos", "Nunca"};
        return std::string(l[i]);
      }
    char b[24];
    snprintf(b, sizeof(b), T("%d minutos", "%d minutes"), SETTINGS.sleepTimeoutMinutes);
    return std::string(b);
  };
  Row pin = sw("Senha de bloqueio", "PIN de 4 d\xC3\xADgitos ao desbloquear", [] { return SETTINGS.lockPinEnabled != 0; },
               [&e](bool) { e.launch(A_LOCKPIN); });
  p.blocks.push_back(card({auto_, pin}));
}

void buildSetup(ex::Page& p, const Env& e) {
  p.title = "Configura\xC3\xA7\xC3\xA3o inicial";
  p.blocks.push_back(setupProgress());
  if (g_setupStep == 0) {
    auto radio = [&e](const char* t, const char* d, std::function<bool()> on, Act a) {
      Row r = mk(Row::Radio, t, d);
      r.on = std::move(on);
      r.go = [&e, a] {
        e.launch(a);
        e.rebuild();
      };
      return r;
    };
    p.blocks.push_back(card({radio("Portugu\xC3\xAAs (Brasil)", "Interface em portugu\xC3\xAAs",
                                   [] { return I18N.getLanguage() == Language::PT || I18N.getLanguage() == Language::P2; }, A_LANG_PT),
                             radio("English", "Interface in English", [] { return I18N.getLanguage() == Language::EN; }, A_LANG_EN),
                             radio("Espa\xC3\xB1ol", "Interfaz en espa\xC3\xB1ol", [] { return I18N.getLanguage() == Language::ES; }, A_LANG_ES)}));
  } else if (g_setupStep == 1) {
    p.blocks.push_back(card({brightnessSlider(), warmthSlider()}));
    p.blocks.push_back(card({lightSwitch(), darkSwitch("P\xC3\xA1gina escura com texto claro")}));
  }
  auto next = [&e] {
    if (g_setupStep >= 1) e.back();
    else {
      ++g_setupStep;
      e.rebuild();
    }
  };
  p.blocks.push_back(buttons({btn("Pular", false, [&e] { e.back(); }), btn(g_setupStep >= 1 ? "Concluir" : "Continuar", true, next)}));
}

// The original settings sections, kept reachable (each opens its own screen).
void buildAdvStock(ex::Page& p, const Env& e) {
  p.title = "Ajustes do sistema";
  p.blocks.push_back(card({nav("Sistema", "Arquivos ocultos e op\xC3\xA7\xC3\xB5""es gerais", [&e] { e.launch(A_STOCK_GENERAL); }),
                           nav("Biblioteca", "\xC3\x8Dndice, arquivos ocultos, lidos", [&e] { e.launch(A_STOCK_LIBRARY); }),
                           nav("Tela", "Capa, filtro, retomada r\xC3\xA1pida", [&e] { e.launch(A_STOCK_DISPLAY); }),
                           nav("Leitura", "Texto, imagens, barra de status", [&e] { e.launch(A_STOCK_READER); }),
}));
}

void buildTela(ex::Page& p, const Env& e) {
  p.title = "Tela";
  p.blocks.push_back(card({navTo(e, "Luz frontal", "Luz, modo escuro, brilho e temperatura", P_TELA_LIGHT),
                           navTo(e, "Luz noturna", nightlight::timeReady() ? "Luz mais quente em um hor\xC3\xA1rio" : "Precisa de data e hora", P_TELA_NIGHT),
                           navTo(e, "Tela e atualiza\xC3\xA7\xC3\xA3o", "Limpeza anti-ghosting", P_TELA_REFRESH),
                           navTo(e, "Rel\xC3\xB3gio", "Estilo, fuso hor\xC3\xA1rio e formato", P_TELA_CLOCK)}));
}

void buildTelaLight(ex::Page& p, const Env&) {
  p.title = "Luz frontal";
  p.blocks.push_back(card({lightSwitch(), darkSwitch("P\xC3\xA1gina escura com texto claro"),
                           brightnessSlider(), warmthSlider()}));
}

std::string hourText(int h) {
  char b[8];
  snprintf(b, sizeof(b), "%02d:00", h);
  return b;
}

void buildTelaNight(ex::Page& p, const Env&) {
  p.title = "Luz noturna";
  if (!nightlight::timeReady()) {
    p.blocks.push_back(card({mk(Row::Info, "Precisa de data e hora", "Ajuste em Geral \xE2\x80\xBA Data e hora")}));
    return;
  }
  auto hourSlider = [](const char* t, uint8_t CrossPointSettings::* f) {
    return slider(t, 0, 23, 1, [f] { return static_cast<int>(SETTINGS.*f); },
                  [f](int v) {
                    SETTINGS.*f = static_cast<uint8_t>(v);
                    save();
                    nightlight::tick(true);
                  },
                  [f] { return hourText(SETTINGS.*f); });
  };
  p.blocks.push_back(card({sw("Luz noturna", "Esquenta a luz no hor\xC3\xA1rio escolhido", [] { return SETTINGS.nightLightEnabled != 0; },
                              [](bool v) {
                                SETTINGS.nightLightEnabled = v ? 1 : 0;
                                save();
                                nightlight::tick(true);
                              }),
                           hourSlider("De", &CrossPointSettings::nightLightFrom), hourSlider("At\xC3\xA9", &CrossPointSettings::nightLightUntil),
                           slider("Intensidade", 0, 100, 5, [] { return static_cast<int>(SETTINGS.nightLightWarmth); },
                                  [](int v) {
                                    SETTINGS.nightLightWarmth = static_cast<uint8_t>(v);
                                    save();
                                    nightlight::tick(true);
                                    if (nightlight::active()) Frontlight.setWarmth(SETTINGS.nightLightWarmth);
                                  },
                                  [] { return pct(SETTINGS.nightLightWarmth); })}));
}

void buildTelaRefresh(ex::Page& p, const Env&) {
  p.title = "Tela e atualiza\xC3\xA7\xC3\xA3o";
  p.blocks.push_back(card({selU8("Limpeza anti-ghosting", "Atualiza\xC3\xA7\xC3\xA3o completa da tela", &CrossPointSettings::refreshFrequency,
                                 {"A cada p\xC3\xA1gina", "A cada 5 p\xC3\xA1ginas", "A cada 10 p\xC3\xA1ginas", "A cada 15 p\xC3\xA1ginas", "A cada 30 p\xC3\xA1ginas", "Nunca"})}));
}

// Relógio: every clock setting on one ElementX page (replaces the old list-style Clock settings screen).
void buildTelaClock(ex::Page& p, const Env& e) {
  p.title = "Rel\xC3\xB3gio";
  std::vector<std::string> zones;
  zones.reserve(timezones::count());
  for (size_t i = 0; i < timezones::count(); ++i) zones.emplace_back(timezones::table()[i].name);
  Row tz = sel("Fuso hor\xC3\xA1rio", "", std::move(zones), [] { return static_cast<int>(timezones::activeIndex()); },
               [](int i) {
                 SETTINGS.clockTimezone = static_cast<uint8_t>(i);
                 save();
                 timezones::applyToClock();
               });
  Row dst = sel("Hor\xC3\xA1rio de ver\xC3\xA3o", "", {"Autom\xC3\xA1tico", "Ligado", "Desligado"},
                [] { return std::min<int>(SETTINGS.clockDst, CrossPointSettings::CLOCK_DST_MODE_COUNT - 1); },
                [](int i) {
                  SETTINGS.clockDst = static_cast<uint8_t>(i);
                  save();
                  timezones::applyToClock();
                });
  Row fmt = sw("Formato de 24 horas", "", [] { return SETTINGS.clockFormat == 0; },
               [](bool v) { SETTINGS.clockFormat = v ? 0 : 1; save(); });
  Row sync = nav("Sincronizar agora", "", [&e] { e.launch(A_CLOCK_SYNC); });
  sync.value = [] {
    char buf[12];
    if (SETTINGS.clockHasBeenSynced && halClock.formatTime(buf, sizeof(buf), SETTINGS.clockFormat == 1)) return std::string(buf);
    return std::string(T("N\xC3\xA3o definido", "Not set"));
  };
  p.blocks.push_back(card({tz, dst, fmt, sync}));
  p.blocks.push_back(card({selU8("Estilo do rel\xC3\xB3gio", "", &CrossPointSettings::clockStyle,
                                 {"Simples", "\xC3\x93rbita", "Contraste", "Arco", T("Brilho", "Spark")}),
                           swU8("Mostrar no topo", "", &CrossPointSettings::clockShowInHeader)}));
}

void buildWallpapers(ex::Page& p, const Env& e) {
  p.title = "Pap\xC3\xA9is de parede";
  Block seg;
  seg.kind = Block::Seg;
  seg.options = {"Padr\xC3\xA3o", "Minhas imagens"};
  seg.index = [] { return static_cast<int>(SETTINGS.wallpaperMode); };
  seg.choose = [&e](int i) {
    SETTINGS.wallpaperMode = static_cast<uint8_t>(i);
    SETTINGS.sleepScreen = CrossPointSettings::SLEEP_SCREEN_MODE::CUSTOM;
    SETTINGS.wallpaperLast = 255;
    g_wpRemove = false;
    save();
    e.rebuild();
  };
  p.blocks.push_back(std::move(seg));

  // Tapping a picture opens the full-screen preview.
  auto photoTile = [&e](const std::string& title, int index) {
    Tile t;
    t.title = title;
    t.go = [&e, index] {
      wallpaper::previewIndex = index;
      e.launch(A_WALLPAPER_PREVIEW);
    };
    return t;
  };
  if (SETTINGS.wallpaperMode == 0) {
    Block g;
    g.kind = Block::Tiles;
    g.perPage = 3;
    for (int i = 0; i < wallpaper::kBuiltinCount; ++i) {
      Tile t = photoTile(wallpaper::builtinName(i), i);
      t.photo = [i](const GfxRenderer& r, int x, int y, int w, int h) { wallpaper::drawBuiltinThumb(r, i, x, y, w, h); };
      g.tiles.push_back(std::move(t));
    }
    p.blocks.push_back(std::move(g));
  } else {
    const auto sel = wallpaper::selection();
    if (sel.empty()) {
      p.blocks.push_back(empty(Ic::Image, "Nenhuma imagem escolhida",
                               "Toque em Adicionar para escolher fotos do cart\xC3\xA3o. Enquanto isso o aparelho usa as imagens padr\xC3\xA3o."));
    } else {
      if (g_wpRemove) p.blocks.push_back(note("Toque em uma imagem para remov\xC3\xAA-la."));
      Block g;
      g.kind = Block::Tiles;
      g.perPage = 3;
      for (size_t si = 0; si < sel.size(); ++si) {
        const std::string& path = sel[si];
        Tile t = photoTile(wallpaper::baseName(path), static_cast<int>(si));
        t.photo = [path](const GfxRenderer& r, int x, int y, int w, int h) { wallpaper::drawThumb(r, path, x, y, w, h); };
        if (g_wpRemove) {
          t.selected = [] { return true; };
          t.remove = true;
          t.go = [path, &e] {
            wallpaper::removeFromSelection(path);
            e.rebuild();
          };
        }
        g.tiles.push_back(std::move(t));
      }
      p.blocks.push_back(std::move(g));
    }
    std::vector<Btn> bs = {btn("Adicionar", true, [&e] { e.launch(A_WALLPAPER_PICK); }),
                           btn("Loja", false, [&e] { e.launch(A_WALLPAPER_STORE); }),
                           btn("Wi-Fi", false, [&e] { e.launch(A_WALLPAPER_ADD); })};
    if (!sel.empty()) {
      bs.push_back(btn(g_wpRemove ? "Concluir" : "Remover", false, [&e] {
        g_wpRemove = !g_wpRemove;
        e.rebuild();
      }));
    }
    p.blocks.push_back(buttons(std::move(bs)));
  }
  // Lock-screen options live here too (one page, no separate "Tela de bloqueio" submenu).
  const std::vector<std::string> sl = {"Logo escuro", "Logo claro", "Papel de parede", "Capa", "Capa + papel de parede", "Nenhuma",
                                       "Retomada r\xC3\xA1pida", "Transparente", "Capa transparente"};
  p.blocks.push_back(card({selU8("Tela de bloqueio", "", &CrossPointSettings::sleepScreen, sl),
                           swU8("Trocar a cada bloqueio", "", &CrossPointSettings::wallpaperRotate)}));
}

void buildRede(ex::Page& p, const Env& e) {
  p.title = "Rede";
  Row ble = nav("Bluetooth", "Controle remoto para virar p\xC3\xA1ginas", [&e] { e.launch(A_BLE); });
  ble.soon = !e.hasBle;
  p.blocks.push_back(card({nav("Wi-Fi", "Redes salvas e conex\xC3\xA3o", [&e] { e.launch(A_WIFI); }), ble,
                           navTo(e, "Servi\xC3\xA7os de terceiros", "OPDS, Calibre, KOReader", P_REDE_SERV)}));
}

void buildRedeServ(ex::Page& p, const Env& e) {
  p.title = "Servi\xC3\xA7os de terceiros";
  p.blocks.push_back(card({nav("Cat\xC3\xA1logos OPDS", "Servidores de livros \xC2\xB7 buscar e baixar", [&e] { e.launch(A_OPDS); }, Ic::BookText),
                           nav("Servidores OPDS", "Adicionar, editar e pasta de download", [&e] { e.launch(A_OPDS_SERVERS); }, Ic::Settings),
                           nav("Calibre", "Enviar e receber da sua biblioteca no PC", [&e] { e.launch(A_CALIBRE); }, Ic::Book),
                           nav("KOReader Sync", "Sincroniza\xC3\xA7\xC3\xA3o de progresso", [&e] { e.launch(A_KOSYNC); }, Ic::Refresh),
                           navTo(e, "Plugins", "Extens\xC3\xB5""es do cart\xC3\xA3o SD", P_PLUGINS, Ic::Sparkles)},
                          6));
}

// Rede > Servicos de terceiros > Plugins: SD-card plugins (docs/sd-plugins.md). The CrossPoint Plugin Hub
// catalogue stays out; only folders the owner copies to /plugins (or /.crosspoint/plugins) show up.
void buildPlugins(ex::Page& p, const Env& e) {
  p.title = "Plugins";
  p.blocks.push_back(card({swU8("Plugins ligados", "No aparelho e no site de envio", &CrossPointSettings::pluginsEnabled),
                           nav("Abrir plugins", "Pastas em /plugins no cart\xC3\xA3o SD", [&e] { e.launch(A_PLUGINS); }, Ic::Sparkles)}));
}

std::vector<std::string> homeActionOptions() {
  std::vector<std::string> v;
  for (StrId id : home_button::ACTION_LABELS) v.emplace_back(I18N.get(id));
  return v;
}

void buildBotoes(ex::Page& p, const Env& e) {
  p.title = "Bot\xC3\xB5""es";
  std::vector<Row> rows;
  rows.push_back(navTo(e, "Teclas laterais", "Bot\xC3\xA3o esquerdo, direito e juntos", P_BTN_SIDE));
  if (e.hasHomeKey) rows.push_back(navTo(e, "Bot\xC3\xA3o Home", "Toque, toque duplo e segurar", P_BTN_HOME));
  if (e.hasTouch) rows.push_back(navTo(e, "Toque na leitura", "Gestos e zonas de toque", P_BTN_TOUCH));
  if (e.hasLight) rows.push_back(navTo(e, "Atalhos de luz", "Formas de ligar a luz frontal", P_BTN_LIGHT));
  rows.push_back(navTo(e, "Gestos de borda", "Brilho e temperatura na borda", P_BTN_EDGE));
  rows.push_back(navTo(e, "Bot\xC3\xA3o ligar", "Duplo toque e toque curto", P_BTN_POWER));
  p.blocks.push_back(card(std::move(rows)));
}

void buildBtnSide(ex::Page& p, const Env& e) {
  p.title = "Teclas laterais";
  Row chord;
  const auto all = getSettingsList();
  for (const auto& s : all)
    if (s.key && std::strcmp(s.key, "sideChordAction") == 0) chord = rowFromSetting(s);
  p.blocks.push_back(card({navTo(e, "Bot\xC3\xA3o esquerdo", "Toque, toque duplo e segurar", P_BTN_SIDE_L),
                           navTo(e, "Bot\xC3\xA3o direito", "Toque, toque duplo e segurar", P_BTN_SIDE_R),
                           chord.title.empty() ? mk(Row::Info, "E + D juntos", "") : chord}));
  if (chord.title.empty()) p.blocks.back().rows.pop_back();
}

void buildBtnHome(ex::Page& p, const Env&) {
  p.title = "Bot\xC3\xA3o Home";
  const auto acts = homeActionOptions();
  std::vector<Row> rows;
  for (int i = 0; i < 3; ++i) {
    auto f = home_button::FIELDS[i];
    rows.push_back(sel(I18N.get(home_button::GESTURE_LABELS[i]), "", acts,
                       [f] { return std::min<int>(SETTINGS.*f, static_cast<int>(HomeButtonAction::Count) - 1); },
                       [f](int v) { SETTINGS.*f = static_cast<uint8_t>(v); save(); }));
  }
  p.blocks.push_back(card(std::move(rows)));
}

// Frontlight shortcuts hub (muse LightShortcutsActivity): a switch per gesture, disabled when the gesture is bound to
// another action.
void buildBtnLight(ex::Page& p, const Env&) {
  p.title = "Atalhos de luz";
  struct Item {
    StrId label;
    uint8_t CrossPointSettings::* field;
  };
  static const Item items[] = {{StrId::STR_BTN_BOTH_TOGETHER, &CrossPointSettings::lightShortcutChordEnabled},
                               {StrId::STR_LIGHT_SHORTCUT_HOME_HOLD, &CrossPointSettings::lightShortcutHomeHoldEnabled}};
  std::vector<Row> rows;
  for (int i = 0; i < 2; ++i) {
    bool applicable = true;
    uint8_t raw = 0;
    if (i == 0) {
      applicable = SETTINGS.sideChordAction == static_cast<uint8_t>(HomeButtonAction::ToggleFrontlight);
      raw = SETTINGS.sideChordAction;
    } else if (i == 1) {
      const auto c = static_cast<HomeButtonAction>(SETTINGS.homeButtonLongPressAction);
      applicable = c == HomeButtonAction::Ignore || c == HomeButtonAction::ToggleFrontlight;
      raw = SETTINGS.homeButtonLongPressAction;
    }
    if (applicable) {
      rows.push_back(swU8(I18N.get(items[i].label), "", items[i].field));
    } else {
      const size_t a = raw < static_cast<uint8_t>(HomeButtonAction::Count) ? raw : static_cast<size_t>(HomeButtonAction::Ignore);
      rows.push_back(mk(Row::Info, I18N.get(items[i].label), (std::string(T("Atribu\xC3\xAD""do a: ", "Assigned to: ")) + I18N.get(home_button::ACTION_LABELS[a])).c_str()));
    }
  }
  p.blocks.push_back(card(std::move(rows)));
}

void buildLeitura(ex::Page& p, const Env& e) {
  p.title = "Leitura";
  p.blocks.push_back(card({nav("Texto e fontes", "Fonte, tamanho, espa\xC3\xA7""amento e estilo", [&e] { e.launch(A_STOCK_READER); }),
                           navTo(e, "Layout e estilo", "Alinhamento, margens e rota\xC3\xA7\xC3\xA3o", P_LEIT_LAYOUT),
                           navTo(e, "Ferramentas de leitura", "Leitura bi\xC3\xB4nica e dicion\xC3\xA1rio", P_LEIT_TOOLS),
}));
}

void buildLeitLayout(ex::Page& p, const Env& e) {
  p.title = "Layout e estilo";
  Row marg = sel("Margens", "Largura do texto na p\xC3\xA1gina", {"Estreitas", "M\xC3\xA9""dias", "Largas"},
                 [] { const int m = SETTINGS.screenMargin; return m <= 10 ? 0 : (m <= 20 ? 1 : 2); },
                 [](int i) { SETTINGS.screenMargin = rs::marginSetting(i); save(); });
  p.blocks.push_back(card({selU8("Alinhamento", "Como o texto se distribui", &CrossPointSettings::paragraphAlignment,
                                 {"Justificado", "\xC3\x80 esquerda", "Centralizado", "\xC3\x80 direita", "Estilo do livro"}),
                           marg, nav("Rodap\xC3\xA9 da leitura", "Cap\xC3\xADtulo, hor\xC3\xA1rio e bateria", [&e] { e.launch(A_STATUSBAR); })}));
}

// Bionic reading and Focus reading are the same effect (bold word starts); the Fonte sheet's bionic switch clears
// focusReadingEnabled. Focus reading therefore stays out of the UI and this switch drives bionicReadingEnabled.
void buildLeitTools(ex::Page& p, const Env& e) {
  p.title = "Ferramentas de leitura";
  // Dictionary: "Nenhum" + every StarDict folder found under /dictionaries (or /.dictionaries).
  std::vector<DictionaryEntry> found;
  DictionaryRegistry::discover(found);
  std::vector<std::string> names;
  names.push_back("Nenhum");
  for (const auto& d : found) names.push_back(d.name);
  auto dictIndex = [names] {
    for (size_t i = 1; i < names.size(); ++i)
      if (strncmp(names[i].c_str(), SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName) - 1) == 0) return static_cast<int>(i);
    return 0;
  };
  Row dict = sel("Dicion\xC3\xA1rio", found.empty() ? "Copie um dicion\xC3\xA1rio StarDict para /dictionaries (veja README-dicionario)" : "Segurar uma palavra abre o verbete",
                 names, dictIndex, [names](int i) {
                   if (i <= 0 || i >= static_cast<int>(names.size())) {
                     SETTINGS.dictionaryName[0] = '\0';
                   } else {
                     strncpy(SETTINGS.dictionaryName, names[i].c_str(), sizeof(SETTINGS.dictionaryName) - 1);
                     SETTINGS.dictionaryName[sizeof(SETTINGS.dictionaryName) - 1] = '\0';
                   }
                   save();
                 });
  p.blocks.push_back(card({sw("Leitura bi\xC3\xB4nica", "Primeiras letras em negrito guiam o olhar",
                              [] { return SETTINGS.bionicReadingEnabled != 0 || SETTINGS.focusReadingEnabled != 0; },
                              [](bool v) {
                                SETTINGS.bionicReadingEnabled = v ? 1 : 0;
                                SETTINGS.focusReadingEnabled = 0;
                                save();
                              }),
                           dict,
                           swU8("Salvar palavras", "Cada consulta entra no vocabul\xC3\xA1rio", &CrossPointSettings::vocabularyHistoryEnabled),
}));
}

void buildSobre(ex::Page& p, const Env& e) {
  p.title = "Sobre";
  p.blocks.push_back(aboutLogoCard());
  p.blocks.push_back(card({withUpdate(navTo(e, "Atualizar firmware", "Pelo cart\xC3\xA3o SD ou pela rede", P_FIRMWARE)),
                           navTo(e, "Sobre o aparelho", "Nome, modelo, hardware e sistema", P_SOBRE_INFO),
                           navTo(e, "Cr\xC3\xA9""ditos", "Quem criou o ElementX", P_CREDITOS)}));
  p.blocks.push_back(buttons({btn("Redefinir de f\xC3\xA1""brica", false, [&e] { e.launch(A_FACTORY_RESET); })}));
}

// Ajustes > Sobre > Atualizar firmware: from the SD card, or over Wi-Fi from the ElementX GitHub releases (OtaUpdater).
void buildFirmware(ex::Page& p, const Env& e) {
  p.title = "Atualizar firmware";
  Row ver = mk(Row::Info, "Vers\xC3\xA3o atual", "");
  ver.value = [] { return std::string("ElementX ") + ELEMENTX_VERSION + " \xC2\xB7 build " + std::to_string(ELEMENTX_BUILD); };
  Row bld = mk(Row::Info, "Compila\xC3\xA7\xC3\xA3o", "");
  bld.value = [] { return std::string(__DATE__); };
  p.blocks.push_back(card({ver, bld,
                           nav("Pelo cart\xC3\xA3o SD", "Arquivos .bin na raiz ou em /firmware", [&e] { e.launch(A_SDFW); }, Ic::Download),
                           withUpdate(nav("Pela rede (Wi-Fi)", "Baixa a vers\xC3\xA3o mais nova do ElementX", [&e] { e.launch(A_OTA); }, Ic::Wifi)),
                           nav("Vers\xC3\xA3o de teste (Beta)", "Baixa a build de teste mais nova", [&e] { e.launch(A_OTA_BETA); }, Ic::Sparkles)}));
}

void buildSobreInfo(ex::Page& p, const Env& e) {
  p.title = "Sobre o aparelho";
  Row bat = mk(Row::Info, "Bateria", "");
  bat.value = [] {
    char bd[24];
    snprintf(bd, sizeof(bd), "%d%%", static_cast<int>(powerManager.getBatteryPercentage()));
    return std::string(bd);
  };
  Row nm = mk(Row::Info, "Nome do aparelho", "");
  nm.value = [] { return std::string(SETTINGS.userName[0] ? SETTINGS.userName : "Meu X4 Pro"); };
  Row mod = mk(Row::Info, "Modelo", "");
  mod.value = [] { return std::string("Xteink X4 Pro"); };
  p.blocks.push_back(card({nm, mod, bat, navTo(e, "Dispositivo", "Chip, mem\xC3\xB3ria, tela e toque", P_SOBRE_DEV),
                           navTo(e, "Sistema", "Firmware, luz, rel\xC3\xB3gio e rede", P_SOBRE_SYS)}));
  // Test builds: stopwatch of the last font-size change in the reader (see util/ReflowTiming.h).
  const auto& t = reflowtiming::last;
  if (t.valid) {
    const auto ms = [](uint32_t v) { return std::to_string(v) + " ms"; };
    const auto info = [](const char* title, std::string value) {
      Row r = mk(Row::Info, title, "");
      r.value = [value] { return value; };
      return r;
    };
    p.blocks.push_back(card({info("Troca de fonte (total)", ms(t.total)),
                             info("Espera ap\xC3\xB3s o toque", ms(t.wait)),
                             info("Salvar ajustes e fonte", ms(t.apply + t.queue)),
                             info(t.cacheHit ? "P\xC3\xA1ginas (guardadas)" : "Montar p\xC3\xA1ginas",
                                  ms(t.load + t.build) + " \xC2\xB7 " + std::to_string(t.pages) + " p\xC3\xA1g"),
                             info("Desenhar e mostrar", ms(t.draw + t.progress + t.refresh))}));
  }
}

// Hardware facts, as in the original About screens (labels stay English on purpose: support reads screenshots).
void buildSobreHw(ex::Page& p, const Env& e, const char* title, std::initializer_list<std::pair<int, const char*>> items) {
  p.title = title;
  std::vector<Row> rows;
  for (const auto& it : items) {
    Row r = mk(Row::Info, it.second, "");
    const int id = it.first;
    r.value = [&e, id] { return e.hw ? e.hw(id) : std::string("-"); };
    rows.push_back(std::move(r));
  }
  p.blocks.push_back(card(std::move(rows)));
}

}  // namespace

int dockFor(int page) { return page >= P_SET_ROOT ? ex::DOCK_SETTINGS : ex::DOCK_TOOLS; }
void g_previewStep(int step, int tab) {
  g_setupStep = step;
  g_transferTab = tab;
}
void g_previewWallpaperRemove(bool on) { g_wpRemove = on; }
void resetState() {
  g_setupStep = 0;
  g_transferTab = 0;
  g_wpRemove = false;
}

void build(int page, ex::Page& p, const Env& e) {
  const int keep = p.scroll, keepPg = p.pagerPg;
  p = ex::Page{};
  p.scroll = keep;
  p.pagerPg = keepPg;
  switch (page) {
    case P_TOOLS: buildTools(p, e); break;
    case P_TRANSFER: buildTransfer(p, e); break;
    case P_STATS: buildStats(p, e); break;
    case P_STATS_BOOKS: buildStatsBooks(p, e); break;
    case P_HIGHLIGHTS: buildHighlightsHub(p, e); break;
    case P_WALLPAPERS: buildWallpapers(p, e); break;
    case P_SET_ROOT: buildSettingsRoot(p, e); break;
    case P_CONTA: buildConta(p, e); break;
    case P_GERAL: buildGeral(p, e); break;
    case P_GERAL_LOCK: buildGeralLock(p, e); break;
    case P_SETUP: buildSetup(p, e); break;
    case P_ADV_STOCK: buildAdvStock(p, e); break;
    case P_TELA: buildTela(p, e); break;
    case P_TELA_LIGHT: buildTelaLight(p, e); break;
    case P_TELA_REFRESH: buildTelaRefresh(p, e); break;
    case P_TELA_CLOCK: buildTelaClock(p, e); break;
    case P_TELA_NIGHT: buildTelaNight(p, e); break;
    case P_REDE: buildRede(p, e); break;
    case P_REDE_SERV: buildRedeServ(p, e); break;
    case P_BOTOES: buildBotoes(p, e); break;
    case P_BTN_SIDE: buildBtnSide(p, e); break;
    case P_BTN_SIDE_L: buildSubset(p, "Bot\xC3\xA3o esquerdo", {"sideLeftTapAction", "sideLeftDoubleTapAction", "sideLeftHoldAction"}); break;
    case P_BTN_SIDE_R: buildSubset(p, "Bot\xC3\xA3o direito", {"sideRightTapAction", "sideRightDoubleTapAction", "sideRightHoldAction"}); break;
    case P_BTN_HOME: buildBtnHome(p, e); break;
    case P_BTN_TOUCH:
      buildSubset(p, "Toque na leitura", {"touchReaderControls", "pageTurnGesture", "previousPageGesture", "tapForReaderMenu", "longPressMenuFunction"});
      break;
    case P_BTN_LIGHT: buildBtnLight(p, e); break;
    case P_BTN_EDGE: buildSubset(p, "Gestos de borda", {"edgeBrightnessEnabled", "edgeWarmthEnabled", "edgeGesturesSwapped"}); break;
    case P_BTN_POWER: buildSubset(p, "Bot\xC3\xA3o ligar", {"doubleClickPwrLight", "shortPwrBtn"}); break;
    case P_LEITURA: buildLeitura(p, e); break;
    case P_LEIT_LAYOUT: buildLeitLayout(p, e); break;
    case P_LEIT_TOOLS: buildLeitTools(p, e); break;
    case P_SOBRE: buildSobre(p, e); break;
    case P_SOBRE_INFO: buildSobreInfo(p, e); break;
    case P_FIRMWARE: buildFirmware(p, e); break;
    case P_PLUGINS: buildPlugins(p, e); break;
    case P_SOBRE_DEV:
      buildSobreHw(p, e, "Dispositivo", {{0, "Device"}, {2, "Chip"}, {3, "Flash"}, {4, "Display Controller"}, {5, "Resolution"}, {6, "Touch"}});
      break;
    case P_SOBRE_SYS:
      buildSobreHw(p, e, "Sistema", {{1, "Firmware"}, {7, "Frontlight"}, {8, "RTC"}, {10, "MAC Address"}});
      break;
    case P_CREDITOS:
      p.title = "Cr\xC3\xA9""ditos";
      p.blocks.push_back(creditsCard());
      break;
    default: break;
  }
  ex::localize(p);
}

}  // namespace expages
