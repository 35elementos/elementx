#include <I18n.h>

#include <cstring>

#include "ExPage.h"
#include "ExUi.h"

// English for the ElementX screens that are written in Portuguese. ExPages builds pages in Portuguese; when the UI
// language is not PT/P2, localize() maps every user-visible string of a built Page through this table (unknown strings,
// e.g. already-localized setting labels, pass through unchanged).
namespace ex {
namespace {

struct Pair {
  const char* pt;
  const char* en;
};

constexpr Pair kTable[] = {
    {"Ajustes", "Settings"}, {"Conta", "Account"}, {"Geral", "General"}, {"Tela", "Display"}, {"Rede", "Network"},
    {"Botões", "Buttons"}, {"Leitura", "Reading"}, {"Sobre", "About"}, {"Nome do aparelho", "Device name"},
    {"Data e hora, idioma, bloqueio", "Date and time, language, lock"}, {"Luz, atualização, relógio", "Light, refresh, clock"},
    {"Wi-Fi, Bluetooth, serviços", "Wi-Fi, Bluetooth, services"}, {"Teclas laterais, gestos", "Side keys, gestures"},
    {"Layout, estilo de leitura", "Layout, reading style"}, {"Atualização, informações", "Update, information"},
    {"Seu nome", "Your name"}, {"Data e hora", "Date and time"}, {"Fuso horário e relógio", "Time zone and clock"},
    {"Formato de 24 horas", "24-hour format"}, {"Relógio", "Clock"}, {"Fuso horário", "Time zone"}, {"Horário de verão", "Daylight saving"}, {"Automático", "Automatic"}, {"Ligado", "On"}, {"Desligado", "Off"}, {"Sincronizar agora", "Sync now"}, {"Mostrar no topo", "Show in status bar"}, {"Estilo, fuso horário e formato", "Style, time zone and format"}, {"Simples", "Simple"}, {"Órbita", "Orbit"}, {"Contraste", "Contrast"}, {"Arco", "Arch"}, {"Não definido", "Not set"}, {"Minhas imagens", "My images"}, {"Idioma", "Language"}, {"Idioma da interface", "Interface language"},
    {"Bloqueio e senha", "Lock and passcode"}, {"Tempo até bloquear e PIN", "Time to lock and PIN"},
    {"Configuração inicial", "Initial setup"}, {"Idioma e luz em 2 passos", "Language and light in 2 steps"},
    {"Avançado", "Advanced"}, {"Ajustes originais do sistema", "Original system settings"},
    {"Bloqueio automático", "Auto lock"}, {"Tempo até a tela de bloqueio", "Time until the lock screen"},
    {"1 minuto", "1 minute"}, {"5 minutos", "5 minutes"}, {"15 minutos", "15 minutes"}, {"Nunca", "Never"},
    {"Senha de bloqueio", "Lock passcode"}, {"PIN de 4 dígitos ao desbloquear", "4-digit PIN to unlock"},
    {"Português (Brasil)", "Portuguese (Brazil)"}, {"Interface em português", "Interface in Portuguese"},
    {"Pular", "Skip"}, {"Concluir", "Done"}, {"Continuar", "Continue"}, {"IDIOMA", "LANGUAGE"}, {"LUZ FRONTAL", "FRONTLIGHT"},
    {"Ajustes do sistema", "System settings"}, {"Sistema", "System"}, {"Arquivos ocultos e opções gerais", "Hidden files and general options"},
    {"Biblioteca", "Library"}, {"Índice, arquivos ocultos, lidos", "Index, hidden files, read books"},
    {"Capa, filtro, retomada rápida", "Cover, filter, quick resume"}, {"Texto, imagens, barra de status", "Text, images, status bar"},
    {"Luz frontal", "Frontlight"}, {"Luz, modo escuro, brilho e temperatura", "Light, dark mode, brightness and warmth"},
    {"Liga e desliga a iluminação da tela", "Turns the screen light on and off"}, {"Modo escuro", "Dark mode"},
    {"Página escura com texto claro", "Dark page with light text"}, {"Brilho", "Brightness"}, {"Temperatura", "Warmth"},
    {"Fria", "Cool"}, {"Quente", "Warm"}, {"Neutra", "Neutral"},
    {"Luz noturna", "Night light"}, {"Luz mais quente em um horário", "Warmer light on a schedule"},
    {"Precisa de data e hora", "Needs date and time"}, {"Ajuste em Geral › Data e hora", "Set it in General › Date and time"},
    {"Esquenta a luz no horário escolhido", "Warms the light during the chosen hours"}, {"De", "From"}, {"Até", "Until"},
    {"Intensidade", "Intensity"},
    {"Tela e atualização", "Display and refresh"}, {"Limpeza anti-ghosting", "Anti-ghosting cleanup"},
    {"Atualização completa da tela", "Full screen refresh"}, {"A cada página", "Every page"}, {"A cada 5 páginas", "Every 5 pages"},
    {"A cada 10 páginas", "Every 10 pages"}, {"A cada 15 páginas", "Every 15 pages"}, {"A cada 30 páginas", "Every 30 pages"},
    {"Relógio do Desktop", "Desktop clock"}, {"Estilo do relógio", "Clock style"}, {"5 estilos", "5 styles"},
    {"Retrato 0°", "Portrait 0°"}, {"Paisagem 90°", "Landscape 90°"}, {"Invertido 180°", "Inverted 180°"}, {"Paisagem 270°", "Landscape 270°"},
    {"Caixa de ferramentas", "Toolbox"}, {"Arquivos", "Files"}, {"Cartão microSD", "microSD card"}, {"Transferência", "Transfer"},
    {"Wi-Fi e USB", "Wi-Fi and USB"}, {"Estatísticas", "Statistics"}, {"Tempo de leitura", "Reading time"},
    {"Destaques e vocabulário", "Highlights and vocabulary"}, {"Trechos e palavras", "Passages and words"},
    {"Papéis de parede", "Wallpapers"}, {"Tela de bloqueio", "Lock screen"},
    {"Prévia clicável do que vai para o aparelho", "Clickable preview of what is coming to the device"},
    {"Modo USB", "USB mode"}, {"RECEBER E ENVIAR", "RECEIVE AND SEND"}, {"Transferência por Wi-Fi", "Wi-Fi transfer"},
    {"Abre a página de envio do aparelho", "Opens the device upload page"}, {"Conecte o cabo USB-C para ativar", "Connect the USB-C cable to enable"},
    {"Indisponível neste aparelho", "Not available on this device"}, {"Ativar modo USB", "Enable USB mode"},
    {"Destaques", "Highlights"}, {"Vocabulário", "Vocabulary"}, {"Trechos marcados na leitura, por livro", "Passages marked while reading, by book"},
    {"Palavras salvas pelo dicionário, com a definição", "Words saved from the dictionary, with the definition"},
    {"Dicionário", "Dictionary"}, {"Nenhum", "None"}, {"Segurar uma palavra na leitura abre o verbete", "Holding a word while reading opens its entry"},
    {"Segurar uma palavra abre o verbete", "Holding a word opens its entry"},
    {"Copie um dicionário StarDict para /dictionaries (veja README-dicionario)", "Copy a StarDict dictionary to /dictionaries (see README-dicionario)"},
    {"Em breve", "Soon"}, {"EM BREVE", "SOON"}, {"Estatísticas de leitura", "Reading statistics"},
    {"As estatísticas de leitura chegam em uma próxima versão do ElementX.", "Reading statistics arrive in a future ElementX version."},
    {"A prévia clicável da versão de teste chega em uma próxima versão do ElementX.", "The clickable test version preview arrives in a future ElementX version."},
    {"Sem opções neste aparelho", "No options on this device"},
    {"Padrão", "Default"}, {"Adicionar", "Add"}, {"Descanso personalizado", "Custom sleep"}, {"IMAGENS PADRÃO", "DEFAULT IMAGES"}, {"SUAS IMAGENS", "YOUR IMAGES"},
    {"Nenhuma imagem escolhida", "No image chosen"},
    {"Toque em Adicionar para escolher fotos do cartão. Enquanto isso o aparelho usa as imagens padrão.",
     "Tap Add to pick photos from the card. Meanwhile the device uses the default images."},
    {"Toque em uma imagem para removê-la.", "Tap an image to remove it."}, {"Adicionar imagens", "Add images"}, {"Remover", "Remove"},
    {"Modo, troca a cada bloqueio, prévia", "Mode, change on every lock, preview"}, {"Logo escuro", "Dark logo"}, {"Logo claro", "Light logo"},
    {"Papel de parede", "Wallpaper"}, {"Capa", "Cover"}, {"Capa + papel de parede", "Cover + wallpaper"}, {"Nenhuma", "None"},
    {"Retomada rápida", "Quick resume"}, {"Transparente", "Transparent"}, {"Capa transparente", "Transparent cover"},
    {"Papel de parede é o padrão", "Wallpaper is the default"}, {"Trocar a cada bloqueio", "Change on every lock"},
    {"Desligado: mantém a imagem atual", "Off: keeps the current image"},
    {"Só a imagem aparece, sem relógio, progresso ou bateria", "Only the image shows, no clock, progress or battery"},
    {"Pré-visualizar", "Preview"}, {"Bloquear agora", "Lock now"}, {"Enviar pelo Wi-Fi", "Send over Wi-Fi"},
    {"Controle remoto para virar páginas", "Remote control to turn pages"}, {"Redes salvas e conexão", "Saved networks and connection"},
    {"Serviços de terceiros", "Third-party services"}, {"OPDS, Calibre, KOReader", "OPDS, Calibre, KOReader"},
    {"Catálogos OPDS", "OPDS catalogs"}, {"Servidores de livros · buscar e baixar", "Book servers · browse and download"},
    {"Enviar e receber da sua biblioteca no PC", "Send and receive from your library on the PC"},
    {"Sincronização de progresso", "Progress sync"},
    {"Teclas laterais", "Side keys"}, {"Botão esquerdo, direito e juntos", "Left, right and both together"},
    {"Botão Home", "Home button"}, {"Toque, toque duplo e segurar", "Tap, double tap and hold"},
    {"Toque na leitura", "Touch while reading"}, {"Gestos e zonas de toque", "Gestures and touch zones"},
    {"Atalhos de luz", "Light shortcuts"}, {"Formas de ligar a luz frontal", "Ways to turn on the frontlight"},
    {"Gestos de borda", "Edge gestures"}, {"Brilho e temperatura na borda", "Brightness and warmth on the edge"},
    {"Botão ligar", "Power button"}, {"Duplo toque e toque curto", "Double tap and short press"},
    {"Botão esquerdo", "Left button"}, {"Botão direito", "Right button"}, {"E + D juntos", "L + R together"},
    {"Atribuído a: ", "Assigned to: "},
    {"Texto e fontes", "Text and fonts"}, {"Fonte, tamanho, espaçamento e estilo", "Font, size, spacing and style"},
    {"Layout e estilo", "Layout and style"}, {"Alinhamento, margens e rotação", "Alignment, margins and rotation"},
    {"Ferramentas de leitura", "Reading tools"}, {"Leitura biônica e dicionário", "Bionic reading and dictionary"},
    {"Margens", "Margins"}, {"Largura do texto na página", "Text width on the page"}, {"Estreitas", "Narrow"}, {"Médias", "Medium"}, {"Largas", "Wide"},
    {"Alinhamento", "Alignment"}, {"Como o texto se distribui", "How the text is laid out"}, {"Justificado", "Justified"},
    {"À esquerda", "Left"}, {"Centralizado", "Centered"}, {"À direita", "Right"}, {"Estilo do livro", "Book style"},
    {"Rodapé da leitura", "Reading footer"}, {"Capítulo, horário e bateria", "Chapter, time and battery"},
    {"Leitura biônica", "Bionic reading"}, {"Primeiras letras em negrito guiam o olhar", "Bold first letters guide the eye"},
    {"Salvar palavras", "Save words"}, {"Cada consulta entra no vocabulário", "Every lookup goes into the vocabulary"},
    {"Atualizar firmware", "Update firmware"}, {"Pelo cartão SD", "From the SD card"}, {"Pelo cartão SD ou pela rede", "From the SD card or the network"}, {"Baixa a versão mais nova do ElementX", "Downloads the newest ElementX"}, {"Por livro", "By book"}, {"Servidores OPDS", "OPDS servers"},
    {"Adicionar, editar e pasta de download", "Add, edit and download folder"},
    {"Versão de teste (Beta)", "Test version (Beta)"}, {"Baixa a build de teste mais nova", "Downloads the newest test build"},
    {"Mais", "More"},
    {"Plugins", "Plugins"}, {"Extens\xC3\xB5""es do cart\xC3\xA3o SD", "SD card extensions"}, {"Plugins ligados", "Plugins on"},
    {"No aparelho e no site de envio", "On the device and the upload site"},
    {"Abrir plugins", "Open plugins"}, {"Pastas em /plugins no cart\xC3\xA3o SD", "Folders in /plugins on the SD card"},
    {"Loja", "Store"}, {"Total de páginas", "Total pages"}, {"Tempo total", "Total time"}, {"Livros concluídos", "Books finished"}, {"Nenhuma leitura ainda", "No reading yet"}, {"A contagem começa ao virar as páginas de um livro.", "Counting starts when you turn the pages of a book."}, {"Arquivos .bin na raiz ou em /firmware", ".bin files in the root or in /firmware"},
    {"Pela rede (Wi-Fi)", "Over the network (Wi-Fi)"},
    {"Versão atual", "Current version"}, {"Compilação", "Build"}, {"Sobre o aparelho", "About the device"},
    {"Nome, modelo, hardware e sistema", "Name, model, hardware and system"}, {"Créditos", "Credits"}, {"Quem criou o ElementX", "Who created ElementX"},
    {"Redefinir de fábrica", "Factory reset"}, {"Bateria", "Battery"}, {"Modelo", "Model"}, {"Meu X4 Pro", "My X4 Pro"},
    {"Dispositivo", "Device"}, {"Chip, memória, tela e toque", "Chip, memory, display and touch"},
    {"Firmware, luz, relógio e rede", "Firmware, light, clock and network"},
    {"ElementX — criado por", "ElementX — created by"}, {"Base: CrossPoint 2.0.0", "Based on CrossPoint 2.0.0"},
    {"imagem", "image"}, {"imagens", "images"}, {"a próxima aparece a cada bloqueio", "the next one shows on every lock"},
    {"minutos", "minutes"},
};

}  // namespace

bool isPortuguese() {
  const auto lang = I18n::getInstance().getLanguage();
  return lang == Language::PT || lang == Language::P2;
}

std::string toEn(const std::string& pt) {
  if (isPortuguese() || pt.empty()) return pt;
  for (const auto& p : kTable)
    if (pt == p.pt) return p.en;
  // "N minutos" / "N imagens ..." style: translate the part after a leading number.
  const auto sp = pt.find(' ');
  if (sp != std::string::npos && sp > 0 && pt[0] >= '0' && pt[0] <= '9') {
    const std::string rest = pt.substr(sp + 1);
    for (const auto& p : kTable)
      if (rest == p.pt) return pt.substr(0, sp + 1) + p.en;
  }
  return pt;
}

void localize(Page& p) {
  if (isPortuguese()) return;
  p.title = toEn(p.title);
  p.subtitle = toEn(p.subtitle);
  for (auto& b : p.blocks) {
    b.text = toEn(b.text);
    b.title = toEn(b.title);
    for (auto& o : b.options) o = toEn(o);
    for (auto& bt : b.btns) bt.label = toEn(bt.label);
    for (auto& t : b.tiles) {
      t.title = toEn(t.title);
      t.sub = toEn(t.sub);
    }
    for (auto& r : b.rows) {
      r.title = toEn(r.title);
      r.desc = toEn(r.desc);
      for (auto& o : r.options) o = toEn(o);
      if (r.value) {
        auto v = r.value;
        r.value = [v] { return toEn(v()); };
      }
    }
  }
}

}  // namespace ex
