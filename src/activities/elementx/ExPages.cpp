#include "ExPages.h"

#include <GfxRenderer.h>
#include <HalFrontlight.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "CrossPointSettings.h"
#include "activities/reader/ReaderSheets.h"
#include "components/elementx/ExWallpaper.h"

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

std::vector<std::string> homeActionLabels() {
  // Order of HomeButtonAction.
  return {"In\xC3\xAD""cio", "Ignorar", "Virar p\xC3\xA1gina", "Atualizar tela", "Notas de rodap\xC3\xA9", "Confirmar",
          "Sincronizar", "Marcador", "Dicion\xC3\xA1rio", "Menu de leitura", "Alternar luz", "Salvar trecho"};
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
  tile(Ic::Folder, "Arquivos", "Navegador do cart\xC3\xA3o microSD", [&e] { e.launch(A_FILES); });
  tile(Ic::Transfer, "Transfer\xC3\xAAncia", "Nuvem e modo USB", [&e] { e.push(P_TRANSFER); });
  tile(Ic::Chart, "Estat\xC3\xADsticas", "Seu tempo de leitura", [&e] { e.push(P_SOON_STATS); });
  tile(Ic::Bookmark, "Destaques e vocabul\xC3\xA1rio", "Trechos marcados e palavras salvas",
       [&e] { e.push(P_SOON_HIGHLIGHTS); });
  tile(Ic::BookText, "Cat\xC3\xA1logos OPDS", "Baixar livros de servidores", [&e] { e.launch(A_OPDS); });
  tile(Ic::Book, "Calibre", "Enviar e receber do PC", [&e] { e.launch(A_CALIBRE); });
  tile(Ic::Sliders, "Calculadora", "Mini-app embutido", [&e] { e.push(P_SOON_CALC); });
  tile(Ic::Monitor, "Pap\xC3\xA9is de parede", "\xC3\x81lbum da tela de bloqueio", [&e] { e.push(P_WALLPAPERS); });
  tile(Ic::Refresh, "Sincronizar", "Progresso entre aparelhos", [&e] { e.push(P_CONTA); });
  tile(Ic::Check, "Vers\xC3\xA3o de teste 1",
       "Pr\xC3\xA9via clic\xC3\xA1vel do que vai para o aparelho \xC2\xB7 toque em cada item para testar",
       [&e] { e.push(P_SOON_TEST1); }, true);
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

void buildSoon(ex::Page& p, const char* title, Ic icon, const char* what) {
  p.title = title;
  p.blocks.push_back(empty(icon, "Em breve", what));
}

void buildSettingsRoot(ex::Page& p, const Env& e) {
  p.root = true;
  p.title = "Ajustes";
  p.subtitle = "Toque em um item para abrir os ajustes dele.";
  p.bottomPad = 123;
  auto n = [&e](const char* t, const char* d, Ic ic, PageId pg) { return nav(t, d, [&e, pg] { e.push(pg); }, ic); };
  p.blocks.push_back(card({n("Conta", "Vincular / sincronizar dados", Ic::User, P_CONTA),
                           n("Geral", "Data e hora, idioma, bloqueio", Ic::Globe, P_GERAL),
                           n("Tela", "Luz, atualiza\xC3\xA7\xC3\xA3o, rota\xC3\xA7\xC3\xA3o, rel\xC3\xB3gio", Ic::Monitor, P_TELA),
                           n("Rede", "Wi-Fi, Bluetooth, Link", Ic::Wifi, P_REDE),
                           n("Bot\xC3\xB5""es", "Teclas laterais, gestos", Ic::Smartphone, P_BOTOES),
                           n("Leitura", "Layout, estilo de leitura", Ic::BookOpen, P_LEITURA),
                           n("Sobre", "Atualiza\xC3\xA7\xC3\xA3o, informa\xC3\xA7\xC3\xB5""es", Ic::Info, P_SOBRE)},
                          6));
}

void buildConta(ex::Page& p, const Env& e) {
  p.title = "Conta";
  Row who = mk(Row::Nav, SETTINGS.userName[0] ? SETTINGS.userName : "Seu nome", "Conta ElementX vinculada a este aparelho");
  const char* nm = SETTINGS.userName[0] ? SETTINGS.userName : "S";
  who.avatar = std::string(1, static_cast<char>(toupper(static_cast<unsigned char>(nm[0]))));
  who.go = [&e] { e.launch(A_EDIT_NAME); };
  p.blocks.push_back(card({who, soonSw("Sincroniza\xC3\xA7\xC3\xA3o autom\xC3\xA1tica", "Progresso, marcadores e destaques", true),
                           soonInfo("\xC3\x9Altima sincroniza\xC3\xA7\xC3\xA3o", "Hoje, \xC3\xA0s 03:12 \xC2\xB7 tudo em dia")}));
  p.blocks.push_back(sec("SINCRONIZA\xC3\x87\xC3\x83O DE PROGRESSO"));
  p.blocks.push_back(note("Estilo CrossPoint Sync / KOReader: o progresso viaja entre aparelhos com a sua chave. O que voc\xC3\xAA l\xC3\xAA aqui continua no outro aparelho, na mesma p\xC3\xA1gina."));
  p.blocks.push_back(card({soonInfo("Chave de sincroniza\xC3\xA7\xC3\xA3o", "caju-8f3k-29qx \xC2\xB7 toque em Copiar para usar no outro aparelho"),
                           soonInfo("Neste aparelho", "Dom Casmurro \xC2\xB7 64% \xC2\xB7 p\xC3\xA1gina 42"),
                           soonInfo("Na nuvem", "Dom Casmurro \xC2\xB7 64% \xC2\xB7 sincronizado")}));
  p.blocks.push_back(buttons({btn("Sincronizar agora", true, {}, true), btn("Vincular aparelho", false, [&e] { e.launch(A_KOSYNC); })}));
}

void buildGeral(ex::Page& p, const Env& e) {
  p.title = "Geral";
  Row dt = nav("Data e hora autom\xC3\xA1ticas", "Usa a rede para acertar o rel\xC3\xB3gio", [&e] { e.launch(A_CLOCK); });
  Row fmt = sw("Formato de 24 horas", "", [] { return SETTINGS.clockFormat == 0; },
               [](bool v) { SETTINGS.clockFormat = v ? 0 : 1; save(); });
  Row lang = nav("Idioma", "Idioma da interface", [&e] { e.launch(A_LANGUAGE); });
  lang.value = [] { return std::string(I18N.getLanguageName(I18N.getLanguage())); };
  p.blocks.push_back(card({dt, fmt, lang}));
  p.blocks.push_back(sec("BLOQUEAR E DESBLOQUEAR"));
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
  p.blocks.push_back(card({nav("Configura\xC3\xA7\xC3\xA3o inicial", "Idioma, luz e gestos em 3 passos", [&e] { g_setupStep = 0; e.push(P_SETUP); }),
                           nav("Avan\xC3\xA7""ado", "Resposta dos bot\xC3\xB5""es, tempos de toque", [&e] { e.push(P_AVANCADO); })},
                          6));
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
    p.blocks.push_back(note("Na leitura, arrastar a borda da p\xC3\xA1gina ajusta brilho e temperatura sem sair do livro."));
  } else {
    p.blocks.push_back(card({soonSw("Modo canhoto", "Inverte p\xC3\xA1ginas, bordas de luz e o canto do marcador")}));
    p.blocks.push_back(note("Laterais viram a p\xC3\xA1gina, o centro abre a barra de ferramentas, tocar embaixo abre as fontes, segurar uma palavra abre o dicion\xC3\xA1rio e segurar e arrastar sobre o texto seleciona um trecho. Tudo ajust\xC3\xA1vel em Ajustes > Bot\xC3\xB5""es."));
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
  p.blocks.push_back(card({soonSel("Resposta do bot\xC3\xA3o", "Velocidade de rea\xC3\xA7\xC3\xA3o das teclas", {"R\xC3\xA1pida", "Padr\xC3\xA3o"}, 0),
                           soonSel("Tempo de segurar o bot\xC3\xA3o", "At\xC3\xA9 o gesto \xE2\x80\x9Csegurar\xE2\x80\x9D valer", {"Curto", "Padr\xC3\xA3o", "Longo"}, 1),
                           soonSel("Velocidade do toque duplo", "Janela entre os dois toques", {"Curta", "Padr\xC3\xA3o", "Longa"}, 1),
                           soonSel("Tempo de toque longo", "Vale para o dicion\xC3\xA1rio e atalhos", {"Curto", "Padr\xC3\xA3o", "Longo"}, 1)}));
  p.blocks.push_back(sec("MAIS AJUSTES"));
  p.blocks.push_back(card({nav("Sistema", "Idioma, teclado, rel\xC3\xB3gio, atualiza\xC3\xA7\xC3\xB5""es, sono", [&e] { e.launch(A_STOCK_GENERAL); }),
                           nav("Biblioteca", "\xC3\x8Dndice, arquivos ocultos, livros lidos", [&e] { e.launch(A_STOCK_LIBRARY); })},
                          6));
}

void buildTela(ex::Page& p, const Env& e) {
  p.title = "Tela";
  p.blocks.push_back(sec("LUZ FRONTAL"));
  p.blocks.push_back(card({lightSwitch(), darkSwitch("P\xC3\xA1gina escura com texto claro; interface escurecida"),
                           soonSw("Night Shift", "Luz mais quente ao anoitecer"), brightnessSlider(), warmthSlider()}));
  p.blocks.push_back(sec("TELA E ATUALIZA\xC3\x87\xC3\x83O"));
  p.blocks.push_back(card({soonSel("Modo de atualiza\xC3\xA7\xC3\xA3o", "Equil\xC3\xAD""brio entre nitidez e velocidade do e-ink", {"R\xC3\xA1pido", "Equilibrado", "Suave"}, 1),
                           selU8("Limpeza anti-ghosting", "Atualiza\xC3\xA7\xC3\xA3o completa da tela e-ink", &CrossPointSettings::refreshFrequency,
                                 {"A cada p\xC3\xA1gina", "A cada 5 p\xC3\xA1ginas", "A cada 10 p\xC3\xA1ginas", "A cada 15 p\xC3\xA1ginas", "A cada 30 p\xC3\xA1ginas", "Nunca"}),
                           soonSw("Melhoria de tela", "Contraste e nitidez adaptativos", true),
                           soonSel("Fonte do sistema", "Fonte da interface ElementX", {"Montserrat", "Sistema"}, 0),
                           selU8("Porcentagem da bateria", "Onde o n\xC3\xBA""mero aparece na barra", &CrossPointSettings::hideBatteryPercentage,
                                 {"Externa", "Interna", "Ocultar"})}));
  p.blocks.push_back(sec("ROTA\xC3\x87\xC3\x83O"));
  p.blocks.push_back(card({rotateRow("Girar a tela", "Cada toque gira 90\xC2\xB0 no sentido hor\xC3\xA1rio")}));
  p.blocks.push_back(sec("REL\xC3\x93GIO DO DESKTOP"));
  Row clk = nav("Estilo do rel\xC3\xB3gio", "7 estilos \xC2\xB7 tamb\xC3\xA9m segurando o rel\xC3\xB3gio no Desktop", [&e] { e.launch(A_CLOCK); });
  Row csz = mk(Row::Slider, "Tamanho do rel\xC3\xB3gio", "");
  csz.soon = true;
  p.blocks.push_back(card({clk, csz}));
  p.blocks.push_back(sec("CENTRAL DE CONTROLE"));
  p.blocks.push_back(card({nav("Itens da Central", "Escolha os itens que aparecem ao deslizar de cima", [&e] { e.push(P_CENTRAL); })}, 6));
  p.blocks.push_back(card({nav("Mais ajustes de tela", "Capa, filtro, retomada r\xC3\xA1pida, tema", [&e] { e.launch(A_STOCK_DISPLAY); })}, 6));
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
    p.blocks.push_back(note("Quatro samambaias que se alternam a cada bloqueio \xE2\x80\x94 s\xC3\xB3 a imagem, sem logo nem informa\xC3\xA7\xC3\xB5""es."));
    Block g;
    g.kind = Block::Tiles;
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
      p.blocks.push_back(note(g_wpRemove ? "Toque em uma imagem para remov\xC3\xAA-la da sele\xC3\xA7\xC3\xA3o." : cnt));
      Block g;
      g.kind = Block::Tiles;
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
  p.blocks.push_back(buttons({btn("Adicionar do aparelho", false, [&e] { e.launch(A_WALLPAPER_ADD); })}));
  p.blocks.push_back(note("Envia imagens do celular ou do computador por Wi-Fi para a pasta wallpaper do cart\xC3\xA3o; depois escolha-as em Adicionar imagens. Aceita BMP, JPG e PNG."));
  p.blocks.push_back(sec("TELA DE BLOQUEIO"));
  const std::vector<std::string> sl = {"Escuro", "Claro", "Papel de parede", "Capa", "Capa + papel de parede", "Nenhuma",
                                       "Retomada r\xC3\xA1pida", "Transparente", "Capa transparente"};
  p.blocks.push_back(card({selU8("Tela de bloqueio", "Papel de parede \xC3\xA9 o padr\xC3\xA3o; as demais op\xC3\xA7\xC3\xB5""es s\xC3\xA3o do sistema", &CrossPointSettings::sleepScreen, sl),
                           swU8("Trocar a cada bloqueio", "Desligado: mant\xC3\xA9m a imagem atual", &CrossPointSettings::wallpaperRotate),
                           mk(Row::Info, "Sobre o wallpaper", "S\xC3\xB3 a imagem aparece \xE2\x80\x94 sem rel\xC3\xB3gio, progresso ou bateria por cima")}));
  p.blocks.push_back(buttons({btn("Pr\xC3\xA9-visualizar papel atual", false, [&e] { e.launch(A_WALLPAPER_PREVIEW); })}));
  p.blocks.push_back(buttons({btn("Bloquear tela agora", true, [&e] { e.launch(A_LOCK_NOW); })}));
}

void buildCentral(ex::Page& p, const Env&) {
  p.title = "Itens da Central";
  p.blocks.push_back(note("Os itens ligados aparecem na Central de Controle ao deslizar de cima para baixo."));
  p.blocks.push_back(card({soonSw("Brilho", "Controle deslizante de brilho", true), soonSw("Temperatura", "Controle deslizante de temperatura", true),
                           soonSw("Wi-Fi", "Bot\xC3\xA3o liga/desliga", true), soonSw("Bluetooth", "Bot\xC3\xA3o liga/desliga", true),
                           soonSw("Modo escuro", "Bot\xC3\xA3o liga/desliga", true), soonSw("Luz frontal", "Bot\xC3\xA3o liga/desliga", true)}));
}

void buildRede(ex::Page& p, const Env& e) {
  p.title = "Rede";
  Row ble = nav("Bluetooth", "Para fones e controles de p\xC3\xA1gina", [&e] { e.launch(A_BLE); });
  ble.soon = !e.hasBle;
  p.blocks.push_back(card({nav("WLAN 2.4G", "Redes salvas e conex\xC3\xA3o", [&e] { e.launch(A_WIFI); }), ble,
                           soonSw("Interconex\xC3\xA3o (Beta)", "Parear com o celular Android"), soonSw("Modo avi\xC3\xA3o", "Desliga todas as conex\xC3\xB5""es")}));
  p.blocks.push_back(sec("LINK \xC2\xB7 RECEBER ARQUIVOS"));
  p.blocks.push_back(note("Abra a p\xC3\xA1gina de envio e, no celular, aponte a c\xC3\xA2mera para o endere\xC3\xA7o mostrado para enviar livros, fontes e wallpapers \xE2\x80\x94 sem instalar nada."));
  p.blocks.push_back(buttons({btn("Abrir p\xC3\xA1gina de envio", true, [&e] { e.launch(A_WEB_TRANSFER); })}));
  p.blocks.push_back(sec("SERVI\xC3\x87OS DE TERCEIROS"));
  p.blocks.push_back(card({nav("Cat\xC3\xA1logos OPDS", "Servidores de livros \xC2\xB7 buscar e baixar", [&e] { e.launch(A_OPDS); }, Ic::BookText),
                           nav("Calibre", "Enviar e receber da sua biblioteca no PC", [&e] { e.launch(A_CALIBRE); }, Ic::Book),
                           nav("KOReader / CrossPoint Sync", "Sincroniza\xC3\xA7\xC3\xA3o de progresso com chave", [&e] { e.launch(A_KOSYNC); }, Ic::Refresh)},
                          6));
  p.blocks.push_back(card({nav("Mais ajustes de rede", "Wi-Fi, Bluetooth, plugins, OPDS", [&e] { e.launch(A_STOCK_NETWORK); })}, 6));
}

void buildBotoes(ex::Page& p, const Env& e) {
  p.title = "Bot\xC3\xB5""es";
  const std::vector<std::string> pageAct = {"Pr\xC3\xB3xima p\xC3\xA1gina", "P\xC3\xA1gina anterior", "Sem a\xC3\xA7\xC3\xA3o"};
  const std::vector<std::string> fontAct = {"Texto maior", "Texto menor", "Sem a\xC3\xA7\xC3\xA3o"};
  p.blocks.push_back(sec("TECLAS LATERAIS"));
  p.blocks.push_back(card({soonSel("E \xC2\xB7 toque", "Bot\xC3\xA3o esquerdo, toque curto", pageAct, 0),
                           soonSel("E \xC2\xB7 segurar", "Bot\xC3\xA3o esquerdo, toque longo", fontAct, 0),
                           soonSel("D \xC2\xB7 toque", "Bot\xC3\xA3o direito, toque curto", {"P\xC3\xA1gina anterior", "Pr\xC3\xB3xima p\xC3\xA1gina", "Sem a\xC3\xA7\xC3\xA3o"}, 0),
                           soonSel("D \xC2\xB7 segurar", "Bot\xC3\xA3o direito, toque longo", {"Texto menor", "Texto maior", "Sem a\xC3\xA7\xC3\xA3o"}, 0)}));
  p.blocks.push_back(sec("\xC3\x81REA DE TOQUE INFERIOR"));
  const auto acts = homeActionLabels();
  p.blocks.push_back(card({selU8("Toque", "Bot\xC3\xA3o f\xC3\xADsico inferior", &CrossPointSettings::homeButtonTapAction, acts),
                           selU8("Toque duplo", "Dois toques seguidos", &CrossPointSettings::homeButtonDoubleTapAction, acts),
                           selU8("Segurar", "Toque longo no bot\xC3\xA3o", &CrossPointSettings::homeButtonLongPressAction, acts)}));
  p.blocks.push_back(sec("POWER DUAS VEZES"));
  p.blocks.push_back(card({soonSel("A\xC3\xA7\xC3\xA3o do duplo Power", "Pressionar o Power duas vezes seguidas", {"Sem a\xC3\xA7\xC3\xA3o", "Atualizar", "Alternar escuro", "Suaviza\xC3\xA7\xC3\xA3o", "Barra de status", "Luz", "Nuvem"}, 5)}));
  p.blocks.push_back(sec("ATALHOS DE LUZ FRONTAL"));
  p.blocks.push_back(note("As tr\xC3\xAAs formas podem ficar ativas ao mesmo tempo. Cada uma tem sua pr\xC3\xB3pria chave."));
  p.blocks.push_back(card({soonSw("E + D juntos", "Alternar a luz em todas as telas", true),
                           swU8("Power duas vezes", "Duplo toque no bot\xC3\xA3o Power", &CrossPointSettings::doubleClickPwrLight),
                           soonSw("Segurar Home", "Pressionar e segurar o Home por 1 segundo", true)}));
  p.blocks.push_back(sec("FONTE E GESTOS DE BORDA"));
  p.blocks.push_back(card({soonSw("Segurar bot\xC3\xA3o de p\xC3\xA1gina muda a fonte", "Segurar pr\xC3\xB3xima p\xC3\xA1gina aumenta; anterior diminui", true),
                           soonSw("Borda direita \xC2\xB7 brilho", "Arrastar na borda direita durante a leitura", true),
                           soonSw("Borda esquerda \xC2\xB7 temperatura", "Arrastar na borda esquerda durante a leitura", true),
                           soonSw("Inverter os lados", "Brilho \xC3\xA0 esquerda, temperatura \xC3\xA0 direita"),
                           soonSw("Modo canhoto", "Inverte de uma vez: p\xC3\xA1ginas, bordas de luz e o canto do marcador")}));
  p.blocks.push_back(sec("MAPA DE TOQUES \xC2\xB7 LEITURA"));
  p.blocks.push_back(note("O mapa de toques e as zonas de toque (Cl\xC3\xA1ssico, Inferior, Livro, Deslizar) chegam em breve."));
  p.blocks.push_back(card({nav("Avan\xC3\xA7""ado", "Resposta do bot\xC3\xA3o, tempos de segurar e de toque", [&e] { e.push(P_AVANCADO); }),
                           nav("Mais ajustes de bot\xC3\xB5""es", "Teclas laterais, gestos, vibra\xC3\xA7\xC3\xA3o", [&e] { e.launch(A_STOCK_CONTROLS); })},
                          6));
}

void buildLeitura(ex::Page& p, const Env& e) {
  p.title = "Leitura";
  p.blocks.push_back(sec("FONTE PADR\xC3\x83O"));
  Row font = nav("Fonte do livro", "Fam\xC3\xADlia, tamanho e espa\xC3\xA7""amento do texto", [&e] { e.launch(A_STOCK_READER); });
  Row size = mk(Row::Slider, "Tamanho da fonte", "");
  size.soon = true;
  p.blocks.push_back(card({font, size}));
  p.blocks.push_back(sec("LAYOUT E ESTILO"));
  Row marg = sel("Margens", "Largura do texto na p\xC3\xA1gina", {"Estreitas", "M\xC3\xA9""dias", "Largas"},
                 [] { const int m = SETTINGS.screenMargin; return m <= 10 ? 0 : (m <= 20 ? 1 : 2); },
                 [](int i) { SETTINGS.screenMargin = rs::marginSetting(i); save(); });
  p.blocks.push_back(card({selU8("Alinhamento", "Como o texto se distribui na p\xC3\xA1gina", &CrossPointSettings::paragraphAlignment,
                                 {"Justificado", "\xC3\x80 esquerda", "Centralizado", "\xC3\x80 direita", "Estilo do livro"}),
                           rotateRow("Girar a tela", "Cada toque gira 90\xC2\xB0 no sentido hor\xC3\xA1rio"),
                           marg, soonSw("Rodap\xC3\xA9 da leitura", "S\xC3\xB3 cap\xC3\xADtulo, hor\xC3\xA1rio e bateria \xE2\x80\x94 sem o nome do livro nas p\xC3\xA1ginas", true)}));
  p.blocks.push_back(sec("FERRAMENTAS DE LEITURA"));
  p.blocks.push_back(card({swU8("Leitura bi\xC3\xB4nica", "Primeiras letras de cada palavra em negrito para guiar o olhar", &CrossPointSettings::focusReadingEnabled),
                           soonSw("Dicion\xC3\xA1rio", "Segurar uma palavra abre o verbete em portugu\xC3\xAAs", true),
                           soonSw("Destacar trechos", "Marcar trechos e palavras", true),
                           soonSw("Marcador estilo Kindle", "Toque no canto superior cria a fitinha \xC2\xB7 o lado segue o modo canhoto", true),
                           soonSw("Estat\xC3\xADsticas de leitura", "Tempo e ritmo registrados neste aparelho", true)}));
  p.blocks.push_back(buttons({btn("Ver estat\xC3\xADsticas de leitura", false, [&e] { e.push(P_SOON_STATS); })}));
  p.blocks.push_back(card({nav("Mais ajustes de leitura", "Texto, imagens, barra de status, cache", [&e] { e.launch(A_STOCK_READER); })}, 6));
}

void buildSobre(ex::Page& p, const Env& e) {
  p.title = "Sobre";
  p.blocks.push_back(aboutLogoCard());
  Row bat = mk(Row::Info, "Bateria", "");
  char bd[64];
  snprintf(bd, sizeof(bd), "%d%%", static_cast<int>(powerManager.getBatteryPercentage()));
  bat.desc = bd;
  p.blocks.push_back(card({nav("Atualiza\xC3\xA7\xC3\xA3o do sistema", "ElementX \xC2\xB7 base CrossPoint 2.0.0", [&e] { e.launch(A_OTA); }),
                           mk(Row::Info, "Nome do aparelho", "Meu X4 Pro"), mk(Row::Info, "Modelo", "Xteink X4 Pro"),
                           mk(Row::Info, "Armazenamento", "Cart\xC3\xA3o microSD"), bat}));
  p.blocks.push_back(card({nav("Cr\xC3\xA9""ditos", "Quem criou o ElementX", [&e] { e.push(P_CREDITOS); }),
                           nav("Informa\xC3\xA7\xC3\xB5""es do sistema", "Vers\xC3\xA3o, mem\xC3\xB3ria, armazenamento", [&e] { e.launch(A_ABOUT); })},
                          6));
  p.blocks.push_back(buttons({btn("Vers\xC3\xA3o de teste 1 \xC2\xB7 ver pr\xC3\xA9via clic\xC3\xA1vel", true, [&e] { e.push(P_SOON_TEST1); })}));
  p.blocks.push_back(buttons({btn("Verificar atualiza\xC3\xA7\xC3\xA3o", false, [&e] { e.launch(A_OTA); })}));
  p.blocks.push_back(buttons({btn("Redefinir de f\xC3\xA1""brica", false, {}, true)}));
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
  const int keep = p.scroll;
  p = ex::Page{};
  p.scroll = keep;
  switch (page) {
    case P_TOOLS: buildTools(p, e); break;
    case P_TRANSFER: buildTransfer(p, e); break;
    case P_SOON_STATS: buildSoon(p, "Estat\xC3\xADsticas de leitura", ex::Ic::Chart, "As estat\xC3\xADsticas de leitura chegam em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_SOON_HIGHLIGHTS: buildSoon(p, "Destaques e vocabul\xC3\xA1rio", ex::Ic::Bookmark, "Os destaques e o vocabul\xC3\xA1rio chegam em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_SOON_CALC: buildSoon(p, "Calculadora", ex::Ic::Sliders, "A calculadora embutida chega em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_SOON_TEST1: buildSoon(p, "Vers\xC3\xA3o de teste 1", ex::Ic::Check, "A pr\xC3\xA9via clic\xC3\xA1vel da vers\xC3\xA3o de teste chega em uma pr\xC3\xB3xima vers\xC3\xA3o do ElementX."); break;
    case P_WALLPAPERS: buildWallpapers(p, e); break;
    case P_SET_ROOT: buildSettingsRoot(p, e); break;
    case P_CONTA: buildConta(p, e); break;
    case P_GERAL: buildGeral(p, e); break;
    case P_SETUP: buildSetup(p, e); break;
    case P_AVANCADO: buildAvancado(p, e); break;
    case P_TELA: buildTela(p, e); break;
    case P_CENTRAL: buildCentral(p, e); break;
    case P_REDE: buildRede(p, e); break;
    case P_BOTOES: buildBotoes(p, e); break;
    case P_LEITURA: buildLeitura(p, e); break;
    case P_SOBRE: buildSobre(p, e); break;
    case P_CREDITOS:
      p.title = "Cr\xC3\xA9""ditos";
      p.blocks.push_back(creditsCard());
      break;
    default: break;
  }
}

}  // namespace expages
