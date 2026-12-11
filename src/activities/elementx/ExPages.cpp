#include "ExPages.h"

#include <GfxRenderer.h>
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
#include "util/DictionaryRegistry.h"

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

// ---- logo (Sobre / Créditos): rounded square with an X and a dot
void drawLogo(const GfxRenderer& r, int x, int y) {
  const int s = 54;
  r.fillRoundedRect(x, y, s, s, 14, Color::Black);
  r.drawLine(x + 15, y + 15, x + s - 15, y + s - 15, 4, false);
  r.drawLine(x + s - 15, y + 15, x + 15, y + s - 15, 4, false);
  disc(r, x + s - 12, y + 12, 8, false);
}

Block aboutLogoCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 96;
  b.draw = [](const GfxRenderer& r, int y) {
    card(r, Box{22, y, 436, 96}, 22, false);
    drawLogo(r, 44, y + 21);
    textCY(r, F_20_SB, 114, y + 34, "ElementX");
    char v[64];
    snprintf(v, sizeof(v), "Vers\xC3\xA3o %s \xC2\xB7 base CrossPoint", CROSSPOINT_VERSION);
    textCY(r, F_12_MD, 114, y + 60, v);
  };
  return b;
}

Block creditsCard() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 220;
  b.draw = [](const GfxRenderer& r, int y) {
    card(r, Box{22, y, 436, 220}, 22, false);
    drawLogo(r, 213, y + 28);
    const char* lines[] = {"ElementX \xE2\x80\x94 criado por", "Wellington Henrique de Freitas"};
    textCY(r, F_14_SB, 240, y + 122, lines[0], Align::Center);
    textCY(r, F_14_SB, 240, y + 144, lines[1], Align::Center);
    textCY(r, F_13_SB, 240, y + 176, "@35elementos", Align::Center);
  };
  return b;
}

Block setupProgress() {
  Block b;
  b.kind = Block::Custom;
  b.customH = 44;
  b.draw = [](const GfxRenderer& r, int y) {
    for (int i = 0; i < 3; ++i) {
      const Box bar{26 + i * 32, y + 4, 26, 5};
      if (i <= g_setupStep) r.fillRoundedRect(bar.x, bar.y, bar.w, bar.h, 2, Color::Black);
      else roundBox(r, bar, 2, true, 1, 3);
    }
    static const char* const names[] = {"IDIOMA", "LUZ FRONTAL", "GESTOS"};
    char cap[64];
    snprintf(cap, sizeof(cap), "PASSO %d DE 3 \xC2\xB7 %s", g_setupStep + 1, names[g_setupStep]);
    textCY(r, F_11_B, 26, y + 30, cap);
  };
  return b;
}

// ============================================================ pages
void buildTools(ex::Page& p, const Env& e) {
  p.title = "Caixa de ferramentas";
  Block b;
  b.kind = Block::Tiles;
  auto tile = [&](Ic ic, const char* t, const char* s, std::function<void()> go, bool wide = false) {
    Tile x;
    x.icon = ic;
    x.title = t;
    x.sub = s;
    x.wide = wide;
    x.go = std::move(go);
    b.tiles.push_back(std::move(x));
  };
  tile(Ic::Folder, "Arquivos", "Cart\xC3\xA3o microSD", [&e] { e.launch(A_FILES); });
  tile(Ic::Transfer, "Transfer\xC3\xAAncia", "Nuvem e modo USB", [&e] { e.push(P_TRANSFER); });
  tile(Ic::Chart, "Estat\xC3\xADsticas", "Tempo de leitura", [&e] { e.push(P_SOON_STATS); });
  tile(Ic::Bookmark, "Destaques e vocabul\xC3\xA1rio", "Trechos e palavras", [&e] { e.push(P_HIGHLIGHTS); });
  tile(Ic::BookText, "Cat\xC3\xA1logos OPDS", "Baixar livros", [&e] { e.launch(A_OPDS); });
  tile(Ic::Book, "Calibre", "Enviar e receber", [&e] { e.launch(A_CALIBRE); });
  tile(Ic::Monitor, "Pap\xC3\xA9is de parede", "Tela de bloqueio", [&e] { e.push(P_WALLPAPERS); });
  tile(Ic::Refresh, "Sincronizar", "Entre aparelhos", [&e] { e.push(P_CONTA_SYNC); });
  tile(Ic::Check, "Vers\xC3\xA3o de teste 1", "Pr\xC3\xA9via clic\xC3\xA1vel do que vai para o aparelho", [&e] { e.push(P_SOON_TEST1); }, true);
  p.blocks.push_back(std::move(b));
}

void buildTransfer(ex::Page& p, const Env& e) {
  p.title = "Transfer\xC3\xAAncia";
  Block seg;
  seg.kind = Block::Seg;
  seg.options = {"Nuvem", "Modo USB"};
  seg.index = [] { return g_transferTab; };
  seg.choose = [&e](int i) {
    g_transferTab = i;
    e.rebuild();
  };
  p.blocks.push_back(std::move(seg));
  if (g_transferTab == 0) {
    p.blocks.push_back(sec("RECEBER E ENVIAR"));
    p.blocks.push_back(card({nav("Transfer\xC3\xAAncia por Wi-Fi", "Abre a p\xC3\xA1gina de envio do aparelho", [&e] { e.launch(A_WEB_TRANSFER); }),
                             nav("Calibre", "Enviar e receber da sua biblioteca no PC", [&e] { e.launch(A_CALIBRE); })}));
    p.blocks.push_back(note("Livros, fontes e imagens enviados entram no cart\xC3\xA3o microSD, nas pastas Pushed."));
  } else {
    Row st = mk(Row::Info, "Modo USB", e.hasUsb ? "Conecte o cabo USB-C para ativar" : "Indispon\xC3\xADvel neste aparelho");
    p.blocks.push_back(card({st}));
    p.blocks.push_back(buttons({btn("Ativar modo USB", true, [&e] { e.launch(A_USB); }, !e.hasUsb)}));
    p.blocks.push_back(note("No modo USB o X4 Pro aparece como um pendrive: arraste livros, fontes e imagens para as pastas Pushed do cart\xC3\xA3o."));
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
  p.blocks.push_back(note("Cada palavra consultada fica salva no vocabul\xC3\xA1rio. Segure uma palavra no vocabul\xC3\xA1rio para excluir ou exportar (Markdown, Anki)."));
}

void buildSoon(ex::Page& p, const char* title, Ic icon, const char* what) {
  p.title = title;
  p.blocks.push_back(empty(icon, "Em breve", what));
}

// Navigation row that opens another Ajustes page.
Row navTo(const Env& e, const char* t, const char* d, PageId pg, Ic ic = Ic::Count) {
  return nav(t, d, [&e, pg] { e.push(pg); }, ic);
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
  if (intro) p.blocks.push_back(note(intro));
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

void buildSettingsRoot(ex::Page& p, const Env& e) {
  p.root = true;
  p.title = "Ajustes";
  p.subtitle = "Toque em um item para abrir os ajustes dele.";
  p.bottomPad = 123;
  p.blocks.push_back(card({navTo(e, "Conta", "Vincular / sincronizar dados", P_CONTA, Ic::User),
                           navTo(e, "Geral", "Data e hora, idioma, bloqueio", P_GERAL, Ic::Globe),
                           navTo(e, "Tela", "Luz, atualiza\xC3\xA7\xC3\xA3o, rota\xC3\xA7\xC3\xA3o, rel\xC3\xB3gio", P_TELA, Ic::Monitor),
                           navTo(e, "Rede", "Wi-Fi, Bluetooth, Link", P_REDE, Ic::Wifi),
                           navTo(e, "Bot\xC3\xB5""es", "Teclas laterais, gestos", P_BOTOES, Ic::Smartphone),
                           navTo(e, "Leitura", "Layout, estilo de leitura", P_LEITURA, Ic::BookOpen),
                           navTo(e, "Sobre", "Atualiza\xC3\xA7\xC3\xA3o, informa\xC3\xA7\xC3\xB5""es", P_SOBRE, Ic::Info)},
                          6));
}

void buildConta(ex::Page& p, const Env& e) {
  p.title = "Conta";
  Row who = mk(Row::Nav, SETTINGS.userName[0] ? SETTINGS.userName : "Seu nome", "Conta ElementX vinculada a este aparelho");
  const char* nm = SETTINGS.userName[0] ? SETTINGS.userName : "S";
  who.avatar = std::string(1, static_cast<char>(toupper(static_cast<unsigned char>(nm[0]))));
  who.go = [&e] { e.launch(A_EDIT_NAME); };
  p.blocks.push_back(card({who, soonSw("Sincroniza\xC3\xA7\xC3\xA3o autom\xC3\xA1tica", "Progresso, marcadores e destaques", true),
                           navTo(e, "Sincroniza\xC3\xA7\xC3\xA3o de progresso", "Chave, KOReader e CrossPoint Sync", P_CONTA_SYNC)}));
  p.blocks.push_back(buttons({btn("Sincronizar agora", true, {}, true), btn("Vincular aparelho", false, [&e] { e.launch(A_KOSYNC); })}));
}

void buildContaSync(ex::Page& p, const Env&) {
  p.title = "Sincroniza\xC3\xA7\xC3\xA3o";
  p.blocks.push_back(note("Estilo CrossPoint Sync / KOReader: o progresso viaja entre aparelhos com a sua chave e continua na mesma p\xC3\xA1gina."));
  p.blocks.push_back(card({soonInfo("\xC3\x9Altima sincroniza\xC3\xA7\xC3\xA3o", "Hoje, \xC3\xA0s 03:12 \xC2\xB7 tudo em dia"),
                           soonInfo("Chave de sincroniza\xC3\xA7\xC3\xA3o", "caju-8f3k-29qx"),
                           soonInfo("Neste aparelho", "Dom Casmurro \xC2\xB7 64% \xC2\xB7 p\xC3\xA1gina 42"),
                           soonInfo("Na nuvem", "Dom Casmurro \xC2\xB7 64% \xC2\xB7 sincronizado")}));
}

void buildGeral(ex::Page& p, const Env& e) {
  p.title = "Geral";
  Row dt = nav("Data e hora", "Fuso, rel\xC3\xB3gio e sincroniza\xC3\xA7\xC3\xA3o", [&e] { e.launch(A_CLOCK); });
  Row fmt = sw("Formato de 24 horas", "", [] { return SETTINGS.clockFormat == 0; },
               [](bool v) { SETTINGS.clockFormat = v ? 0 : 1; save(); });
  Row lang = nav("Idioma", "Idioma da interface", [&e] { e.launch(A_LANGUAGE); });
  lang.value = [] { return std::string(I18N.getLanguageName(I18N.getLanguage())); };
  p.blocks.push_back(card({dt, fmt, lang, navTo(e, "Bloqueio e senha", "Tempo at\xC3\xA9 bloquear e PIN", P_GERAL_LOCK),
                           nav("Configura\xC3\xA7\xC3\xA3o inicial", "Idioma, luz e gestos em 3 passos", [&e] { g_setupStep = 0; e.push(P_SETUP); }),
                           navTo(e, "Avan\xC3\xA7""ado", "Tempos de toque e ajustes do sistema", P_AVANCADO)}));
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
    snprintf(b, sizeof(b), "%d minutos", SETTINGS.sleepTimeoutMinutes);
    return std::string(b);
  };
  Row pin = sw("Senha de bloqueio", "PIN de 4 d\xC3\xADgitos ao desbloquear", [] { return SETTINGS.lockPinEnabled != 0; },
               [&e](bool) { e.launch(A_LOCKPIN); });
  p.blocks.push_back(card({auto_, pin}));
}

void buildSetup(ex::Page& p, const Env& e) {
  p.title = "Configura\xC3\xA7\xC3\xA3o inicial";
  p.blocks.push_back(note("Tr\xC3\xAAs passos r\xC3\xA1pidos para deixar o ElementX do seu jeito. Pode pular e voltar quando quiser."));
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
    p.blocks.push_back(card({radio("Portugu\xC3\xAAs (Brasil)", "Interface e dicion\xC3\xA1rio em portugu\xC3\xAAs",
                                   [] { return I18N.getLanguage() == Language::PT || I18N.getLanguage() == Language::P2; }, A_LANG_PT),
                             radio("English", "Interface in English", [] { return I18N.getLanguage() == Language::EN; }, A_LANG_EN),
                             radio("Espa\xC3\xB1ol", "Interfaz en espa\xC3\xB1ol", [] { return I18N.getLanguage() == Language::ES; }, A_LANG_ES)}));
    p.blocks.push_back(note("O idioma vale para a interface inteira. D\xC3\xA1 para trocar depois em Ajustes > Geral."));
  } else if (g_setupStep == 1) {
    p.blocks.push_back(card({brightnessSlider(), warmthSlider()}));
    p.blocks.push_back(card({lightSwitch(), darkSwitch("P\xC3\xA1gina escura com texto claro")}));
    p.blocks.push_back(note("Na leitura, arrastar a borda da p\xC3\xA1gina ajusta brilho e temperatura."));
  } else {
    p.blocks.push_back(card({soonSw("Modo canhoto", "Inverte p\xC3\xA1ginas, bordas de luz e marcador")}));
    p.blocks.push_back(note("Laterais viram a p\xC3\xA1gina, o centro abre a barra de ferramentas, tocar embaixo abre as fontes e segurar uma palavra abre o dicion\xC3\xA1rio. Tudo ajust\xC3\xA1vel em Ajustes > Bot\xC3\xB5""es."));
  }
  auto next = [&e] {
    if (g_setupStep >= 2) e.back();
    else {
      ++g_setupStep;
      e.rebuild();
    }
  };
  p.blocks.push_back(buttons({btn("Pular", false, [&e] { e.back(); }), btn(g_setupStep >= 2 ? "Concluir" : "Continuar", true, next)}));
}

void buildAvancado(ex::Page& p, const Env& e) {
  p.title = "Avan\xC3\xA7""ado";
  p.blocks.push_back(card({navTo(e, "Tempos de toque", "Resposta, segurar e toque duplo", P_ADV_TIMES),
                           navTo(e, "Ajustes do sistema", "Todas as se\xC3\xA7\xC3\xB5""es originais", P_ADV_STOCK)}));
}

void buildAdvTimes(ex::Page& p, const Env&) {
  p.title = "Tempos de toque";
  p.blocks.push_back(card({soonSel("Resposta do bot\xC3\xA3o", "Velocidade de rea\xC3\xA7\xC3\xA3o das teclas", {"R\xC3\xA1pida", "Padr\xC3\xA3o"}, 0),
                           soonSel("Tempo de segurar", "At\xC3\xA9 o gesto \xE2\x80\x9Csegurar\xE2\x80\x9D valer", {"Curto", "Padr\xC3\xA3o", "Longo"}, 1),
                           soonSel("Toque duplo", "Janela entre os dois toques", {"Curta", "Padr\xC3\xA3o", "Longa"}, 1),
                           soonSel("Toque longo", "Vale para o dicion\xC3\xA1rio e atalhos", {"Curto", "Padr\xC3\xA3o", "Longo"}, 1)}));
}

// The original settings sections, kept reachable (each opens its own screen).
void buildAdvStock(ex::Page& p, const Env& e) {
  p.title = "Ajustes do sistema";
  p.blocks.push_back(card({nav("Sistema", "Idioma, teclado, sono, atualiza\xC3\xA7\xC3\xB5""es", [&e] { e.launch(A_STOCK_GENERAL); }),
                           nav("Biblioteca", "\xC3\x8Dndice, arquivos ocultos, lidos", [&e] { e.launch(A_STOCK_LIBRARY); }),
                           nav("Tela", "Capa, filtro, retomada r\xC3\xA1pida", [&e] { e.launch(A_STOCK_DISPLAY); }),
                           nav("Leitura", "Texto, imagens, barra de status", [&e] { e.launch(A_STOCK_READER); }),
                           nav("Rede", "Wi-Fi, plugins, OPDS", [&e] { e.launch(A_STOCK_NETWORK); }),
                           nav("Controles", "Teclas e gestos originais", [&e] { e.launch(A_STOCK_CONTROLS); })}));
}

void buildTela(ex::Page& p, const Env& e) {
  p.title = "Tela";
  p.blocks.push_back(card({navTo(e, "Luz frontal", "Luz, modo escuro, brilho e temperatura", P_TELA_LIGHT),
                           navTo(e, "Tela e atualiza\xC3\xA7\xC3\xA3o", "Atualiza\xC3\xA7\xC3\xA3o, fonte e bateria", P_TELA_REFRESH),
                           rotateRow("Girar a tela", "Cada toque gira 90\xC2\xB0 no sentido hor\xC3\xA1rio"),
                           navTo(e, "Rel\xC3\xB3gio do Desktop", "Estilo e tamanho do rel\xC3\xB3gio", P_TELA_CLOCK),
                           navTo(e, "Central de Controle", "Itens ao deslizar de cima", P_CENTRAL)}));
}

void buildTelaLight(ex::Page& p, const Env&) {
  p.title = "Luz frontal";
  p.blocks.push_back(card({lightSwitch(), darkSwitch("P\xC3\xA1gina escura com texto claro"), soonSw("Night Shift", "Luz mais quente ao anoitecer"),
                           brightnessSlider(), warmthSlider()}));
}

void buildTelaRefresh(ex::Page& p, const Env&) {
  p.title = "Tela e atualiza\xC3\xA7\xC3\xA3o";
  p.blocks.push_back(card({soonSel("Modo de atualiza\xC3\xA7\xC3\xA3o", "Nitidez ou velocidade do e-ink", {"R\xC3\xA1pido", "Equilibrado", "Suave"}, 1),
                           selU8("Limpeza anti-ghosting", "Atualiza\xC3\xA7\xC3\xA3o completa da tela", &CrossPointSettings::refreshFrequency,
                                 {"A cada p\xC3\xA1gina", "A cada 5 p\xC3\xA1ginas", "A cada 10 p\xC3\xA1ginas", "A cada 15 p\xC3\xA1ginas", "A cada 30 p\xC3\xA1ginas", "Nunca"}),
                           soonSw("Melhoria de tela", "Contraste e nitidez adaptativos", true),
                           soonSel("Fonte do sistema", "Fonte da interface ElementX", {"Montserrat", "Sistema"}, 0),
                           selU8("Porcentagem da bateria", "Onde o n\xC3\xBA""mero aparece", &CrossPointSettings::hideBatteryPercentage,
                                 {"Externa", "Interna", "Ocultar"})}));
}

void buildTelaClock(ex::Page& p, const Env& e) {
  p.title = "Rel\xC3\xB3gio do Desktop";
  Row clk = nav("Estilo do rel\xC3\xB3gio", "7 estilos \xC2\xB7 tamb\xC3\xA9m segurando o rel\xC3\xB3gio no Desktop", [&e] { e.launch(A_CLOCK); });
  Row csz = mk(Row::Slider, "Tamanho do rel\xC3\xB3gio", "");
  csz.soon = true;
  p.blocks.push_back(card({clk, csz}));
}

void buildWallpapers(ex::Page& p, const Env& e) {
  p.title = "Pap\xC3\xA9is de parede";
  Block seg;
  seg.kind = Block::Seg;
  seg.options = {"Descanso padr\xC3\xA3o", "Descanso personalizado"};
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

  auto photoTile = [](const std::string& title) {
    Tile t;
    t.title = title;
    return t;
  };
  if (SETTINGS.wallpaperMode == 0) {
    p.blocks.push_back(sec("IMAGENS PADR\xC3\x83O"));
    p.blocks.push_back(note("Quatro samambaias que se alternam a cada bloqueio, s\xC3\xB3 a imagem."));
    Block g;
    g.kind = Block::Tiles;
    g.perPage = 4;
    for (int i = 0; i < wallpaper::kBuiltinCount; ++i) {
      Tile t = photoTile(wallpaper::builtinName(i));
      t.photo = [i](const GfxRenderer& r, int x, int y, int w, int h) { wallpaper::drawBuiltinThumb(r, i, x, y, w, h); };
      g.tiles.push_back(std::move(t));
    }
    p.blocks.push_back(std::move(g));
  } else {
    const auto sel = wallpaper::selection();
    p.blocks.push_back(sec("SUAS IMAGENS"));
    if (sel.empty()) {
      p.blocks.push_back(empty(Ic::Image, "Nenhuma imagem escolhida",
                               "Toque em Adicionar imagens para escolher fotos do cart\xC3\xA3o. Enquanto isso o aparelho usa o descanso padr\xC3\xA3o."));
    } else {
      char cnt[96];
      snprintf(cnt, sizeof(cnt), "%d %s \xC2\xB7 a pr\xC3\xB3xima aparece a cada bloqueio", static_cast<int>(sel.size()), sel.size() == 1 ? "imagem" : "imagens");
      p.blocks.push_back(note(g_wpRemove ? "Toque em uma imagem para remov\xC3\xAA-la." : cnt));
      Block g;
      g.kind = Block::Tiles;
      g.perPage = 4;
      for (const auto& path : sel) {
        Tile t = photoTile(wallpaper::baseName(path));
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
    std::vector<Btn> bs = {btn("Adicionar imagens", true, [&e] { e.launch(A_WALLPAPER_PICK); })};
    if (!sel.empty()) {
      bs.push_back(btn(g_wpRemove ? "Concluir" : "Remover", false, [&e] {
        g_wpRemove = !g_wpRemove;
        e.rebuild();
      }));
    }
    p.blocks.push_back(buttons(std::move(bs)));
  }
  p.blocks.push_back(card({navTo(e, "Tela de bloqueio", "Modo, troca a cada bloqueio, pr\xC3\xA9via", P_WP_LOCK)}));
}

void buildWpLock(ex::Page& p, const Env& e) {
  p.title = "Tela de bloqueio";
  const std::vector<std::string> sl = {"Escuro", "Claro", "Papel de parede", "Capa", "Capa + papel de parede", "Nenhuma",
                                       "Retomada r\xC3\xA1pida", "Transparente", "Capa transparente"};
  p.blocks.push_back(card({selU8("Tela de bloqueio", "Papel de parede \xC3\xA9 o padr\xC3\xA3o", &CrossPointSettings::sleepScreen, sl),
                           swU8("Trocar a cada bloqueio", "Desligado: mant\xC3\xA9m a imagem atual", &CrossPointSettings::wallpaperRotate),
                           mk(Row::Info, "Sobre o wallpaper", "S\xC3\xB3 a imagem aparece, sem rel\xC3\xB3gio, progresso ou bateria")}));
  p.blocks.push_back(buttons({btn("Pr\xC3\xA9-visualizar", false, [&e] { e.launch(A_WALLPAPER_PREVIEW); }),
                              btn("Bloquear agora", true, [&e] { e.launch(A_LOCK_NOW); })}));
  p.blocks.push_back(buttons({btn("Adicionar do aparelho", false, [&e] { e.launch(A_WALLPAPER_ADD); })}));
}

void buildCentral(ex::Page& p, const Env&) {
  p.title = "Itens da Central";
  p.blocks.push_back(note("Os itens ligados aparecem ao deslizar de cima para baixo."));
  p.blocks.push_back(card({soonSw("Brilho", "Controle deslizante de brilho", true), soonSw("Temperatura", "Controle deslizante de temperatura", true),
                           soonSw("Wi-Fi", "Bot\xC3\xA3o liga/desliga", true), soonSw("Bluetooth", "Bot\xC3\xA3o liga/desliga", true),
                           soonSw("Modo escuro", "Bot\xC3\xA3o liga/desliga", true), soonSw("Luz frontal", "Bot\xC3\xA3o liga/desliga", true)}));
}

void buildRede(ex::Page& p, const Env& e) {
  p.title = "Rede";
  Row ble = nav("Bluetooth", "Para fones e controles de p\xC3\xA1gina", [&e] { e.launch(A_BLE); });
  ble.soon = !e.hasBle;
  p.blocks.push_back(card({nav("WLAN 2.4G", "Redes salvas e conex\xC3\xA3o", [&e] { e.launch(A_WIFI); }), ble,
                           soonSw("Interconex\xC3\xA3o (Beta)", "Parear com o celular Android"), soonSw("Modo avi\xC3\xA3o", "Desliga todas as conex\xC3\xB5""es"),
                           navTo(e, "Link \xC2\xB7 receber arquivos", "Enviar livros e fontes pelo celular", P_REDE_LINK),
                           navTo(e, "Servi\xC3\xA7os de terceiros", "OPDS, Calibre, KOReader", P_REDE_SERV)}));
}

void buildRedeLink(ex::Page& p, const Env& e) {
  p.title = "Link \xC2\xB7 receber arquivos";
  p.blocks.push_back(note("Abra a p\xC3\xA1gina de envio e, no celular, aponte a c\xC3\xA2mera para o endere\xC3\xA7o mostrado para enviar livros, fontes e wallpapers \xE2\x80\x94 sem instalar nada."));
  p.blocks.push_back(buttons({btn("Abrir p\xC3\xA1gina de envio", true, [&e] { e.launch(A_WEB_TRANSFER); })}));
}

void buildRedeServ(ex::Page& p, const Env& e) {
  p.title = "Servi\xC3\xA7os de terceiros";
  p.blocks.push_back(card({nav("Cat\xC3\xA1logos OPDS", "Servidores de livros \xC2\xB7 buscar e baixar", [&e] { e.launch(A_OPDS); }, Ic::BookText),
                           nav("Calibre", "Enviar e receber da sua biblioteca no PC", [&e] { e.launch(A_CALIBRE); }, Ic::Book),
                           nav("KOReader / CrossPoint Sync", "Sincroniza\xC3\xA7\xC3\xA3o de progresso", [&e] { e.launch(A_KOSYNC); }, Ic::Refresh)},
                          6));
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
  rows.push_back(navTo(e, "Bot\xC3\xA3o Power", "Duplo toque e toque curto", P_BTN_POWER));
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
  p.blocks.push_back(note("As formas podem ficar ativas ao mesmo tempo; cada uma tem a sua chave."));
  struct Item {
    StrId label;
    uint8_t CrossPointSettings::* field;
  };
  static const Item items[] = {{StrId::STR_BTN_BOTH_TOGETHER, &CrossPointSettings::lightShortcutChordEnabled},
                               {StrId::STR_DBL_CLICK_PWR_LIGHT, &CrossPointSettings::doubleClickPwrLight},
                               {StrId::STR_LIGHT_SHORTCUT_HOME_HOLD, &CrossPointSettings::lightShortcutHomeHoldEnabled}};
  std::vector<Row> rows;
  for (int i = 0; i < 3; ++i) {
    bool applicable = true;
    uint8_t raw = 0;
    if (i == 0) {
      applicable = SETTINGS.sideChordAction == static_cast<uint8_t>(HomeButtonAction::ToggleFrontlight);
      raw = SETTINGS.sideChordAction;
    } else if (i == 2) {
      const auto c = static_cast<HomeButtonAction>(SETTINGS.homeButtonLongPressAction);
      applicable = c == HomeButtonAction::Ignore || c == HomeButtonAction::ToggleFrontlight;
      raw = SETTINGS.homeButtonLongPressAction;
    }
    if (applicable) {
      rows.push_back(swU8(I18N.get(items[i].label), "", items[i].field));
    } else {
      const size_t a = raw < static_cast<uint8_t>(HomeButtonAction::Count) ? raw : static_cast<size_t>(HomeButtonAction::Ignore);
      rows.push_back(mk(Row::Info, I18N.get(items[i].label), (std::string("Atribu\xC3\xAD""do a: ") + I18N.get(home_button::ACTION_LABELS[a])).c_str()));
    }
  }
  p.blocks.push_back(card(std::move(rows)));
}

void buildLeitura(ex::Page& p, const Env& e) {
  p.title = "Leitura";
  p.blocks.push_back(card({nav("Texto e fontes", "Fonte, tamanho, espa\xC3\xA7""amento e estilo", [&e] { e.launch(A_STOCK_READER); }),
                           navTo(e, "Layout e estilo", "Alinhamento, margens e rota\xC3\xA7\xC3\xA3o", P_LEIT_LAYOUT),
                           navTo(e, "Ferramentas de leitura", "Leitura bi\xC3\xB4nica, dicion\xC3\xA1rio, marcador", P_LEIT_TOOLS),
                           navTo(e, "Estat\xC3\xADsticas de leitura", "Tempo e ritmo de leitura", P_SOON_STATS)}));
}

void buildLeitLayout(ex::Page& p, const Env&) {
  p.title = "Layout e estilo";
  Row marg = sel("Margens", "Largura do texto na p\xC3\xA1gina", {"Estreitas", "M\xC3\xA9""dias", "Largas"},
                 [] { const int m = SETTINGS.screenMargin; return m <= 10 ? 0 : (m <= 20 ? 1 : 2); },
                 [](int i) { SETTINGS.screenMargin = rs::marginSetting(i); save(); });
  p.blocks.push_back(card({selU8("Alinhamento", "Como o texto se distribui", &CrossPointSettings::paragraphAlignment,
                                 {"Justificado", "\xC3\x80 esquerda", "Centralizado", "\xC3\x80 direita", "Estilo do livro"}),
                           marg, rotateRow("Girar a tela", "Cada toque gira 90\xC2\xB0 no sentido hor\xC3\xA1rio"),
                           soonSw("Rodap\xC3\xA9 da leitura", "Cap\xC3\xADtulo, hor\xC3\xA1rio e bateria", true)}));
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
                           nav("Destaques e vocabul\xC3\xA1rio", "Trechos marcados e palavras salvas", [&e] { e.push(P_HIGHLIGHTS); }, Ic::Bookmark),
                           swU8("Marcador estilo Kindle", "Toque no canto superior cria a fitinha", &CrossPointSettings::cornerBookmarkEnabled),
                           soonSw("Estat\xC3\xADsticas de leitura", "Tempo e ritmo neste aparelho", true)}));
}

void buildSobre(ex::Page& p, const Env& e) {
  p.title = "Sobre";
  p.blocks.push_back(aboutLogoCard());
  p.blocks.push_back(card({nav("Atualiza\xC3\xA7\xC3\xA3o do sistema", "ElementX \xC2\xB7 base CrossPoint 2.0.0", [&e] { e.launch(A_OTA); }),
                           navTo(e, "Sobre o aparelho", "Nome, modelo, hardware e sistema", P_SOBRE_INFO),
                           navTo(e, "Cr\xC3\xA9""ditos", "Quem criou o ElementX", P_CREDITOS)}));
  p.blocks.push_back(buttons({btn("Vers\xC3\xA3o de teste 1 \xC2\xB7 ver pr\xC3\xA9via", true, [&e] { e.push(P_SOON_TEST1); })}));
  p.blocks.push_back(buttons({btn("Redefinir de f\xC3\xA1""brica", false, {}, true)}));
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
    case P_SOON_STATS: buildSoon(p, "Estat\xC3\xADsticas de leitura", ex::Ic::Chart, "As estat\xC3\xADsticas de leitura chegam em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_HIGHLIGHTS: buildHighlightsHub(p, e); break;
    case P_SOON_TEST1: buildSoon(p, "Vers\xC3\xA3o de teste 1", ex::Ic::Check, "A pr\xC3\xA9via clic\xC3\xA1vel da vers\xC3\xA3o de teste chega em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_WALLPAPERS: buildWallpapers(p, e); break;
    case P_WP_LOCK: buildWpLock(p, e); break;
    case P_SET_ROOT: buildSettingsRoot(p, e); break;
    case P_CONTA: buildConta(p, e); break;
    case P_CONTA_SYNC: buildContaSync(p, e); break;
    case P_GERAL: buildGeral(p, e); break;
    case P_GERAL_LOCK: buildGeralLock(p, e); break;
    case P_SETUP: buildSetup(p, e); break;
    case P_AVANCADO: buildAvancado(p, e); break;
    case P_ADV_TIMES: buildAdvTimes(p, e); break;
    case P_ADV_STOCK: buildAdvStock(p, e); break;
    case P_TELA: buildTela(p, e); break;
    case P_TELA_LIGHT: buildTelaLight(p, e); break;
    case P_TELA_REFRESH: buildTelaRefresh(p, e); break;
    case P_TELA_CLOCK: buildTelaClock(p, e); break;
    case P_CENTRAL: buildCentral(p, e); break;
    case P_REDE: buildRede(p, e); break;
    case P_REDE_LINK: buildRedeLink(p, e); break;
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
    case P_BTN_POWER: buildSubset(p, "Bot\xC3\xA3o Power", {"doubleClickPwrLight", "shortPwrBtn"}); break;
    case P_LEITURA: buildLeitura(p, e); break;
    case P_LEIT_LAYOUT: buildLeitLayout(p, e); break;
    case P_LEIT_TOOLS: buildLeitTools(p, e); break;
    case P_SOBRE: buildSobre(p, e); break;
    case P_SOBRE_INFO: buildSobreInfo(p, e); break;
    case P_SOBRE_DEV:
      buildSobreHw(p, e, "Dispositivo", {{0, "Device"}, {2, "Chip"}, {3, "Flash"}, {4, "Display Controller"}, {5, "Resolution"}, {6, "Touch"}});
      break;
    case P_SOBRE_SYS:
      buildSobreHw(p, e, "Sistema", {{1, "Firmware"}, {7, "Frontlight"}, {8, "RTC"}, {9, "Tilt Sensor (IMU)"}, {10, "MAC Address"}});
      break;
    case P_CREDITOS:
      p.title = "Cr\xC3\xA9""ditos";
      p.blocks.push_back(creditsCard());
      break;
    default: break;
  }
}

}  // namespace expages
