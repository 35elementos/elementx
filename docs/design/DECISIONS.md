# Decisões do dono (sobrepõem SPEC.md)

Lido por todo lote futuro. Onde isto conflitar com `SPEC.md` / `GLOBAL.md`, vale isto.

## 1. Acabamento visual: B + C
- Linhas e contornos: **hairline sólido de 1 px**, preto. Nada de dither/tracejado em linhas.
- Texto preto (sem cinzas para texto de conteúdo).
- **Sombra dura** só em elementos flutuantes (folhas, dock, popups, indicadores). Cartões planos não têm sombra.

## 2. Folha Fonte/Texto da leitura (redesenho, sem rolagem)
- Tudo cabe na tela **sem rolar**; altura da folha ≈ 52% da tela (416 px), para a página continuar visível acima.
- **Sem texto de prévia** ("Capitu olhou para mim…"): as mudanças já aparecem na página ao vivo.
- **Tamanho: só passos** A− / valor (ex. "100%") / A+. Sem slider de ajuste fino. Os passos seguem os tamanhos da fonte.
- **Fontes**: botões redondos pequenos numa linha, cada um com "Aa" desenhado **na própria fonte**; selecionada = preenchida de preto com "Aa" branco. Se não couberem (mais de 7), a linha pagina com setas, sem cortar chip. "Aa" vem de bitmaps embutidos (`tools/gen_font_chips.py` → `ExFontChips.cpp`); família desconhecida mostra as iniciais.
- Espaçamento, Alinhamento, Margens: controles segmentados só com ícones (3 opções). Leitura biônica: um interruptor compacto. Atalhos (Conforto/Compacto/Acessível) e Virada auto numa linha cada.
- Rotação (botão) e "Mais opções" → Ajustes › Leitura dividem a última linha da folha.
- **Sem piscar**: a folha não fecha. Mudanças são agrupadas (~600 ms após o último toque); o capítulo é repaginado uma vez e página + folha são redesenhadas juntas em **um único** refresh rápido (FAST). Um "…" aparece no canto da folha enquanto repagina.
- Teclas físicas: setas movem o foco entre os controles, Confirmar ativa, Voltar fecha a folha.

## 3. Gestos da página (leitura)
- **Pinça** (dois dedos, GT911 reporta multitoque): um passo de tamanho por gesto, aplicado quando os dedos levantam.
- **Arrastar na borda** (faixa de 26 px): direita = brilho, esquerda = temperatura; a luz muda ao vivo, a tela não é redesenhada a cada passo. O modo canhoto ainda não existe no firmware (itens "em breve"); quando existir, inverte as bordas.

## 4. Rotação: um botão que gira 90° a cada toque, em vez de 4 opções
- Um único botão (ícone rotate-cw + rótulo "Retrato 0°", "Paisagem 90°", "Invertido 180°", "Paisagem 270°") gira a tela 90° no sentido horário a cada toque. Ordem = enum de orientação (0 → 1 → 2 → 3 → 0). Substitui os seletores de 4 opções em Ajustes › Leitura, Ajustes › Tela e no menu Texto (Layout).
- Na folha Fonte fica na última linha, ao lado de "Mais opções". Vários toques seguidos são agrupados (~600 ms): só a orientação final é aplicada, uma vez.
- Na folha, a paisagem (480 px de altura) não comporta a folha de 416 px: ao aplicar, a folha **fecha** e a página gira inteira. Como a rotação muda todos os pixels, usa-se **um** refresh HALF no final (em vez de FAST, que deixaria fantasmas).
- Teclas físicas: o botão é focável; Confirmar gira.
- **Rotação automática removida**: o X4 Pro não tem sensor de movimento. A única função automática de leitura é a virada automática de página por tempo.

## Papéis de parede (tela própria)
- Papéis de parede: tela própria na Caixa de ferramentas; Ajustes › Tela só com ajustes de tela (sem linha de atalho para os papéis).
- Papéis de parede padrão: 6 fotos do dono, as mesmas da Loja (Estação, Via Láctea, Ramo florido, Capim, Árvore, Lenha), só imagem (sem logo nem informações). Até a 1.0.3 eram 6 imagens feitas por IA (Flux, Axis, Contour, Arch, Orbit, Intersections); o dono trocou pelas fotos na 1.0.4. Imagens baixadas da internet não entram no firmware nem no repositório. Os modos originais do CrossPoint (logo, capa etc.) ficam só como opção explícita em "Tela de bloqueio".
- Dois modos no topo da tela: **Descanso padrão** (as 6 fotos embutidas, padrão de fábrica) e **Descanso personalizado** (imagens do cartão escolhidas em qualquer pasta, seleção múltipla; lista em /.crosspoint/wallpapers.txt). Seleção vazia ou arquivos ausentes: volta ao padrão em silêncio.
- "Trocar a cada bloqueio" (ligado por padrão) vale para os dois modos: sequencial, próxima imagem a cada bloqueio; desligado mantém a atual. "Sobre o wallpaper": só a imagem, sem relógio/progresso/bateria.

## Origem: código original do Muse integrado (merge de muse-original)

O código original do Muse (ramo `muse-original`) foi integrado por merge em `elementx`. UI/UX e decisões do dono do ElementX prevalecem; as funcionalidades do Muse foram mantidas (botões configuráveis, atalhos de luz, dicionário e vocabulário, destaques com exportação Markdown, subconjuntos de ajustes, créditos, migração do rodapé, correção do auto-virar, motor de leitura biônica, fontes de UI Montserrat). Duplicados (arrasto de brilho/calor nas bordas, marcador de canto, pausa do auto-virar, rodapé padrão, rotação) ficam com o comportamento do ElementX ativo e o do Muse inerte até a reconciliação (B2).

## Menus sem rolagem (regra global do dono)

Menus sem rolagem: nenhum menu ou tela de ajustes rola; quando não couber, dividir em submenus (máx. 5–6 linhas por tela); títulos de linha 17–18 px e descrições 13–14 px; listas de conteúdo (livros, capítulos, arquivos, destaques, vocabulário) usam paginação por página inteira com indicador "x/y" em vez de rolagem; Caixa de ferramentas cabe numa tela. (Implementação prevista em B3.)

## Calculadora removida

Calculadora removida da Caixa de ferramentas (decisão do dono). A caixa tem 9 blocos; a faixa larga "Versão de teste 1" é mantida.

## B5/B6: seleção, destaques e diálogos
- **Cartão de seleção único** (toque longo): palavra = Destacar, Dicionário, Copiar, Estender; trecho = Destacar trecho, Copiar, Dicionário. O dicionário fica a um toque. **Marcador saiu do cartão** (o marcador de canto estilo Kindle já cobre).
- **Destaque na página**: sublinhado sólido preto de 2 px sob cada trecho destacado (o preenchimento dither em 1 bit ficava ruidoso e podia comer pixels do glifo). Texto permanece preto nítido.
- **"Salvar palavras"** liga/desliga o salvamento automático de vocabulário ao consultar o dicionário.
- **Ir a um destaque** (lista de Destaques) atualiza o progresso de leitura do livro.
- **Diálogos/popups** (`OptionPopup`, central: confirmações, avisos, menus de opção): cartão branco, borda 1 px preta, sombra dura, título Montserrat 20, corpo 14, botões em pílula (primário = preenchido preto, secundário = contorno; com 3+ opções, vertical e a opção em foco preenchida). Caminhos longos quebram em `/` ou `-`, no máx. 3 linhas, reticências no meio.
- Textos novos de UI passam por `ex::T(pt, en)` ou pelas tabelas i18n (PT padrão, EN presente); nada de literal só em PT.
- Fontes: `montserrat_*` (UI, com Hebraico/Árabe) e `exm_*` (redesenho, só Latim, outros tamanhos/pesos) **não são duplicatas** de dados; mesclar exigiria perder cobertura ou regerar conjuntos — decisão do dono pendente.

## Paisagem: painéis do leitor viram faixa inferior de largura total, só ícones (B7)
- Em paisagem (800x480) a folha de texto (Fonte) vira uma faixa inferior de largura total (~272 px) que deixa o texto do livro visível acima: coluna esquerda com chips "Aa" e tamanho A−/valor/A+; coluna direita com três segmentos só de ícones (espaçamento, alinhamento, margens); linha inferior com girar, mais opções, leitura biônica ("B") e fechar. Sem rótulos de seção. Predefinições e virada automática ficam só no retrato (e em Ajustes). Alvos de toque >= 44 px; teclas físicas percorrem todos os controles.
- Toda a geometria usa a largura/altura lógicas do renderer, nunca 480/800 fixos. Rodapé da página e pílula de brilho seguem a altura lógica.
- Retrato: a folha de texto cresce até deixar só a barra de status e ~2 linhas do livro; controles maiores, sem rolagem.

## Sem textos de dica nos painéis (B7)
Decisão do dono: nenhum parágrafo de dica/explicação solto em painéis do leitor nem nas telas de Ajustes (ex.: "Pinça sobre o texto também ajusta o tamanho…" e as notas de rodapé das páginas de Ajustes). Descrições de linha dentro de menus continuam.

## Folha de texto v2: presets, painel "Mais", teclas e fechar (B8)
- Painel principal: presets de estilo (Padrão, Conforto, Compacto, Grande, Meu estilo), fontes (chips "Aa"), tamanho A− valor A+ e espaçamento. Margens, alinhamento, leitura biônica, virada automática, girar e Ajustes ficam no painel "Mais ›" (volta com "‹"). Sem rolagem, mesmo estilo B+C.
- Preset aplica tamanho + espaçamento + margens; "Meu estilo" guarda também a fonte: toque longo salva o estado atual, toque aplica (persistido em CrossPointSettings.myStyle*). O preset ativo fica preto; se os valores não casam com nenhum, nenhum fica ativo.
- Teclas de página enquanto a folha está aberta = A+ / A−. Segurar A+/A− (toque ou tecla) repete: 300 ms de atraso, depois ~150 ms por passo; uma única repaginação (debounce 600 ms) no fim.
- Cada alteração repinta só a folha (FAST diferencial; o texto do livro só reflui uma vez, depois do debounce ou ao fechar). Fechar: toque no texto acima da folha ou arrastar a folha para baixo; não há botão de fechar.

## B9: folha de texto, barra rápida, dicionário, marcador (decisões do dono)
- **Marcador de canto estilo Kindle sempre ativo**, sem opção em Ajustes: toque no canto superior direito alterna o marcador da página (zona lógica quadrada de 80x80 px; as faixas de arrasto de brilho/temperatura começam em y=96 e terminam 100 px acima do fim, e o puxar-do-topo não começa dentro do canto, vale em retrato e nas duas paisagens). A opção `cornerBookmarkEnabled` foi removida (valores antigos no arquivo de ajustes são ignorados).
- **Folha de texto**: predefinições só com ícones, sem palavras: Conforto = 128 % (A pequeno), Padrão = 142 % (A médio), Grande = 192 % (A grande), Meu estilo (estrela; toque longo salva). "Compacto" saiu. Os % são os mesmos exibidos no controle de tamanho. Girar saiu do painel "Mais" (vai para a barra rápida). O par A−/A+ virou um controle deslizante compacto de 70 a 220 % com o valor ao lado: o polegar acompanha o dedo, o livro reflui uma vez (debounce) depois de soltar; as teclas de página continuam dando passos de tamanho.
- **Sem popup "Indexando" após redimensionar** (pinça ou folha): a página atual é montada primeiro e o resto do capítulo continua em segundo plano; só um pontinho de 10 px no rodapé indica a montagem. "Indexando dicionário…" (primeira consulta) fica como está.
- **Barra rápida (puxar do topo)** redesenhada no estilo ElementX (cartão B+C com sombra dura, Montserrat, ícones Lucide, botões em pílula): sliders de brilho e temperatura que acompanham o dedo (toque na trilha salta), botões Noite, Atualizar tela, **Girar** (90° por toque, também em paisagem), Trava de toque, Bluetooth e "Bloquear tela". Desenho e toque em `QuickBarUi` (compartilhado com o preview).
- **Dicionário na seleção**: toque longo numa palavra abre direto o cartão do dicionário, com altura ajustada à definição (abaixo ou acima da palavra; só pagina x/y se ainda for longa) e linha de ícones sem texto: Destacar, Copiar, Estender. Fechar tocando fora. Sem dicionário ou sem verbete: mesmo cartão com "Sem definição" e a mesma linha de ícones. Depois de Estender, o cartão do trecho também só tem ícones (Destacar, Copiar, Dicionário).

## B10-B12 (dono)
- **Dock maior** (B10): 332x80 px (antes 292x68), botões de 56 px, ícones de 28 px; vale em todas as telas porque vem de um só lugar (`ex::dock`).
- **Baixa definição** (B10): ícones com traço de 2 px em todos os tamanhos (antes 1,5 e 1,8 px em 16/18 px, que quebravam no limiar de 1 bit); ícones agora existem em 16/18/20/22/24/28/32 px e são centralizados pelo bitmap realmente desenhado.
- **Atualizar firmware** (B11): Ajustes › Sobre › Atualizar firmware, com versão atual e "Pelo cartão SD" (arquivos .bin da raiz ou de /firmware; validação, confirmação com nome e tamanho, barra de progresso, bloqueio abaixo de 20 % de bateria sem USB). "Pela rede (Wi-Fi)" fica como "Em breve": o caminho OTA existente baixa releases do CrossPoint original e trocaria o ElementX pelo firmware padrão. O atalho de 3 botões (modo recuperação) continua.
- **Mapa de gestos** (B12-5): `docs/design/GESTOS.md` + `src/GestureMap.h` como árbitro único.
- **Folha de texto ("Aa") abre por deslize para cima** a partir dos 80 px de baixo (vertical, >= 40 px, sem conflito com deslize horizontal nem com arrasto de borda, que termina 100 px acima do fim). Tocar na área de baixo agora só vira página. Toque no centro continua abrindo a barra do leitor.

## B12/B13/B14 (dono)
- **B12**: gestos centralizados (`GestureMap`), escala de texto/ícones/espaçamento do ElementX (`kText*`, `kIcon*`, `kSp*`, alvos de toque >= 52), folhas e listas na escala, marcador pendurado na borda superior, feedback de toque central (`ExUi::pressFlash` / `PressTracker`).
- **B13**: identidade **ElementX 0.16.0**; limpeza do sistema. Itens removidos de Ajustes: duplicatas e opções sem função no aparelho. **Um lugar por função**: cada ajuste aparece em uma única tela (a Luz frontal fica em Tela, Bluetooth em Rede, botões em Botões). **Redefinir de fábrica mantém os dados do cartão SD** (livros, destaques, vocabulário e dicionários).
- **B14** (**0.17.0**): tabelas pt-BR e pt-PT completas (script `tools/i18n_missing.py` lista chaves faltantes); telas ElementX em inglês quando o idioma não é português (`ex::localize` e `ex::T`); feedback de toque em linhas de UiListActivity e nos ícones dos cartões de dicionário/seleção.
- **Luz noturna** (Ajustes › Tela › Luz noturna): liga/desliga, De, Até (horas) e Intensidade (temperatura). Dentro da janela a temperatura da luz vai ao nível escolhido; fora, volta à temperatura normal do usuário. Verificada uma vez por minuto no laço principal, sem repintar a tela. O arrasto de borda de temperatura vale e sobrepõe temporariamente até a próxima mudança de janela. Depende do relógio (RTC ou NTP): sem data válida a linha mostra "Precisa de data e hora" e fica inativa.
- **Relógios do Desktop (dez/2026, proposta do dono)**: 5 estilos no lugar dos 7 antigos (o Eclipse saiu em dez/2026), nesta ordem: **Simples** (padrão; antes "Onda": só data, hora e saudação, sem a fita de linhas), **Órbita** (horas sobre minutos dentro de um círculo; arco cheio = minutos passados, pontilhado = restante, ponto no minuto atual), **Contraste** (horas em ExtraBold, ":minutos" em Light, só a hora; as 5 barrinhas do dia saíram; sem data), **Arco** (versão minimalista do papel de parede "Arch": 3 arcos finos concêntricos, hora na abertura, pequeno sol preto acima; substituiu o "Diagonal", que parecia uma data), **Brilho** (hora numa moldura arredondada com dois cantos retos abertos, cada um com uma estrela de quatro pontas). Regras comuns: dígitos Montserrat Light, data em duas linhas de maiúsculas espaçadas, saudação embaixo. Sem relógio analógico. Toque longo em qualquer ponto da área livre acima do cartão abre o estilo. Fontes antigas (retrô Share Tech Mono, cartões, palavras, arco, minimalista) saíram do firmware. Substitui a seção 1.1 de SPEC.md.
- **Fontes de leitura: 2 serifadas + 2 sem serifa** (dez/2026, dono): Libron e Garamond (EB Garamond); Inter e Montserrat. Newsreader e Baskerville saíram. **A fonte padrão é a Noto Sans embutida** (dono: monta as páginas mais rápido, inclusive ao girar); as do cartão são opcionais, e o chip da embutida é sempre o primeiro do painel de texto, com borda mais grossa; depois as sem serifa (Inter, Montserrat) e por fim as serifadas (Garamond, Libron). Quem usava uma família removida volta para a embutida.
- **Relógio: uma página ElementX** (dez/2026, dono): fuso horário, horário de verão, formato 24 h, sincronizar agora, estilo do relógio e mostrar no topo numa só página (Ajustes → Tela → Relógio, Geral → Data e hora, ou toque longo no relógio). Substitui a tela em lista herdada do CrossPoint.
- **Papéis de parede: uma página** (dez/2026, dono): 3 imagens grandes por página, tocar abre a prévia daquela imagem; as opções de tela de bloqueio ficam embaixo, sem submenu.
- **Girar** (dez/2026, dono): botão com "90°" dentro da seta. Um toque = um quarto de volta: o botão fica preto (sinal de que está trabalhando), a barra fecha e a página gira em seguida.

## Fonte sheet presets, alignment order, library card (teste34)
- The three size presets (Conforto / Padrão / Grande) change only the text size; spacing and margins stay as set.
- Default margin is the middle option (screenMargin 15).
- Alinhamento segment order: Esquerda | Centro | Justificado (centre in the middle, as the owner expected).
- Fonte changes re-paginate 400 ms after the last tap (was 600 ms).
- "Versão de teste 1" placeholder removed from Caixa de ferramentas.
- Library card: cover slot 104×156 (2:3), thumbnail scaled to fill (no more centre-crop of the 186 px thumb);
  percentage, bar and status sit at the bottom of the right column; title + author anchored to the card's bottom.

## ElementX 1.0.0 (teste35)
- Version 1.0.0: the first complete version; fixes follow as 1.0.1, 1.0.2...
- **Estatísticas** (Caixa de ferramentas): this week (pages, reading time, day streak), pages per day for the last
  7 days, totals (pages, time, books finished) and "Por livro" (last 8 books, 5 per page). Counted by the reader base
  class: a forward turn = 1 page; time = gap since the previous turn, capped at 3 min; finishing = turning past the
  last page. Kept in RAM and written to `/.crosspoint/stats.bin` only when leaving a book or going to sleep. Without
  date/time the totals still count; the per-day chart asks for the clock. Counting starts with this version.
- **Atualizar firmware › Pela rede (Wi-Fi)** is live: it reads the latest release of `35elementos/elementx` on GitHub
  and installs the asset `elementx-x4pro.bin` when its tag (`1.0.1` or `v1.0.1`) is newer than the installed version.
  Upstream CrossPoint releases are never used. No "Em breve" items remain in the menus.

## Loja de papéis de parede (dez/2026, dono)
- Papéis de parede › Minhas imagens › **Loja**: entra no Wi-Fi, lê `wallpapers/catalog.txt` do ramo `gh-pages`
  (raw.githubusercontent.com, funciona com ou sem GitHub Pages ligado), mostra 6 miniaturas por página e baixa a
  imagem escolhida para `/wallpaper/<id>.bmp`, adicionando-a às "Minhas imagens" (modo passa a Minhas imagens).
  Imagens baixadas ganham o selo de check. Sem textos de dica; catálogo vazio mostra "Novas imagens em breve".
- As imagens da loja são só as do dono (destaques "Wallpapers" do Instagram @35elementos), preparadas com
  `tools/wallpapers/add_wallpapers.py`. Publicar = commit no `gh-pages`.
- O site mostra a mesma lista numa vitrine, escondida enquanto o catálogo está vazio.
- Primeira leva (19 fotos, prints dos destaques recortados só na área da foto; a repetida com corações do "curtir"
  ficou de fora). Dono: **só preto e branco, sem outro tratamento** — o arquivo é cinza puro de 8 bits (recorte 3:5,
  redimensionamento Lanczos, conversão para cinza; sem contraste, nitidez ou pontilhado).
- Dono: **sem a trama quadriculada** nas fotos; transições suaves. Miniaturas, prévia e tela de PIN passaram do
  pontilhado ordenado (Bayer) para difusão de erro Floyd-Steinberg em serpentina, lendo BMPs de 8 bits com todos os
  tons. A tela de descanso (4 cinzas) também trocou Atkinson por Floyd-Steinberg no `BmpToBmpConverter`: Atkinson
  descarta 1/4 do erro e cria faixas chapadas com borda dura em céus e pele.
- Rodapé da Loja (aparelho) e da vitrine do site: "Todas as imagens foram fotografadas por @35elementos" (dono).

## Aviso de nova versão (dez/2026, dono)
- Sem canal de push e com o Wi-Fi normalmente desligado, o aparelho confere o último release do GitHub sempre que
  uma conexão Wi-Fi dá certo (qualquer função; uma vez por ligação; só com memória livre). O resultado fica em
  `/.crosspoint/update.txt`. Com versão nova: ícone de download na barra de status, e "Nova versão X disponível" em
  Ajustes › Sobre, Sobre › Atualizar firmware e Atualizar firmware › Pela rede. Some sozinho após instalar.
- Só releases publicados contam (não os testes enviados no chat).

## Paridade com o CrossPoint (dez/2026, dono)
- Menu do leitor ganhou o 7º botão **Mais** (linha de baixo: Capítulos | Buscar | Mais), que abre o menu clássico em
  lista (marcadores, ir para %, recortes, notas, QR, captura, KOReader, limpar cache) sem depender do toque longo.
- Rede › Serviços de terceiros › **Servidores OPDS**: a lista de configuração do CrossPoint (adicionar, editar,
  apagar, pasta de download e formato do nome), antes só alcançável sem servidor ou com 2+.
- **Plugins** voltaram (dono), só os do cartão SD: Rede › Serviços de terceiros › Plugins (chave + Abrir plugins).
  O catálogo Plugin Hub do CrossPoint continua fora. Abrir a lista liga os plugins se estiverem desligados.
- Versão **1.0.1**: primeira atualização entregue pelo Wi-Fi.
- Versão **1.0.2**: troca de tamanho de fonte mais rápida e botões − / + na barra de tamanho.
- **Tamanho da fonte (folha de texto)**: botões redondos − e + nas pontas do controle deslizante, em passos de 10 % (100, 110, 120 %… arredondado ao tamanho inteiro mais próximo; segurar repete). O deslizante continua para ajuste rápido e as teclas de página dão um tamanho por passo. Trocas de tamanho guardam até 4 paginações por capítulo: voltar a um tamanho já usado é imediato.
- **Canal Beta** (dono): Ajustes › Sobre › Atualizar firmware › Versão de teste (Beta) instala pelo Wi-Fi a build de teste mais nova, publicada no branch `beta` do repositório (`beta.txt` com `build=`, `version=`, `size=` + `elementx-x4pro.bin`, lidos de raw.githubusercontent). Instala só se o número da build (`ELEMENTX_BUILD`, o NN de testeNN) for maior que o instalado. A versão atual mostra "1.0.2 · teste 43". Releases do GitHub continuam sendo o canal estável.
- **Velocidade da paginação** (troca de fonte/tamanho): medida no computador com o código real de layout e as fontes embutidas, 36 % do tempo ia para buscas de kerning e 7 % para buscas de glifo. Cada fonte embutida guarda agora (1 KB, sob demanda) a classe de kerning e o glifo dos códigos < 256, e o UTF-8 decodifica ASCII direto: layout 43 % mais rápido no teste com leitura biônica, páginas idênticas byte a byte.
- **Trava do toque só manual** (dono): o toque duplo no Home não liga/desliga mais o toque da leitura (desligava sem querer). Padrão agora é "Ignorar"; quem tinha o atalho volta para Ignorar uma vez, com o toque religado. A trava continua no tile Toque da barra rápida, no menu do leitor e na chave lateral (se escolhida).
- **Pinça vence a borda**: se um segundo dedo encosta enquanto o primeiro arrasta a borda (brilho/tom), o arrasto de luz é cancelado e desfeito, e a pinça muda o tamanho da letra.
- **Noto além de 128 %** (dono): a Noto Sans embutida só tem 12–18 pt na memória (cada tamanho a mais custaria ~300 KB dos ~740 KB livres). O pacote de fontes do SD ganhou a pasta `NotoSans` (20, 22, 24, 27 e 31 pt, mesma letra, mesmos caracteres das outras fontes do pacote). Com a Noto embutida escolhida, os tamanhos acima de 18 pt vêm dessa pasta automaticamente (barra, − / +, pinça e teclas); a pasta não aparece como fonte separada.
- **Papéis de parede sem pontilhado** (dono): fotos do usuário viram BMP de 4 cinzas pelo tom mais próximo, sem difusão de erro nem ajuste de contraste. Áreas lisas ficam lisas. Só a tela de repouso; a prévia em tela cheia e a tela do PIN continuam em preto e branco (pontilhado fino), porque a interface não usa cinza.
- **Versão final 1.0.2** (dono): build 48. A tela Firmware mostra "1.0.2 · build N" (versão final: build 50).
- **Contraste automático nos papéis de parede: testado e descartado** (dono, build 49 → 50). Os níveis automáticos (esticar do 1º ao 99º percentil) ficaram piores no aparelho; volta o mapeamento direto para os 4 cinzas, sem pontilhado e sem ajuste de tons (build 48).
- **Tela cheia do papel de parede** (dono): barra inferior com Voltar, posição (2 / 5) e Excluir (só em Minhas imagens, com confirmação). Excluir tira da lista e apaga as conversões; o arquivo só é apagado se estiver em `/wallpaper` (Loja e Wi-Fi). Deslizar / teclas laterais passam as imagens; tocar na foto esconde a barra. Build 51.
- **Visualizador de imagens (Arquivos)** (dono): botão redondo ‹ (volta para a pasta) e "Aplicar" sobre a imagem. Aplicar (e o toque longo) põe a imagem no álbum Minhas imagens como a próxima da tela de bloqueio, em vez da cópia para `/sleep.bmp` do CrossPoint, que o álbum ignorava e era o caminho do travamento relatado ao "segurar para aplicar". A cópia antiga fica só para os modos de repouso transparentes, pela tecla Confirmar. Build 52.
- **Excluir no visualizador** (dono): botão Excluir ao lado de Aplicar; confirma, apaga o arquivo do cartão, tira do álbum e das conversões, e mostra a próxima imagem da pasta (ou volta para a pasta). Redesenho feito no loop, nunca dentro do retorno da confirmação.
- **Versão 1.0.3** (dono): a 1.0.2 nunca foi publicada; a atualização fechada é a 1.0.3 (build 53) com tudo da 1.0.2 mais os botões de voltar / Aplicar / Excluir.
- **Tela de bloqueio igual ao visualizador** (dono): o modo de 4 cinzas lisos criava manchas e degraus em fotos escuras; o dono comparou com o visualizador de imagens e preferiu o visualizador. Papéis de parede JPG/PNG agora passam pela mesma conversão do visualizador (pontilhado fino ordenado 4x4) e viram um BMP do tamanho da tela, desenhado como está.
- **Canal oficial por branch** (dono): a página de Releases do GitHub só pode ser criada à mão pelo dono. A partir da 1.0.3 o aparelho procura primeiro o branch `stable` (`stable.txt` com build/version/size + `elementx-x4pro.bin`, mesmo formato do `beta`) e usa a versão de lá se for mais nova; senão, consulta a última Release, como antes. Assim as próximas versões oficiais podem ser publicadas com um simples push.
- **Aplicar na tela cheia dos papéis de parede** (dono): sem a troca automática não havia como escolher a imagem do bloqueio. A barra ganhou Aplicar (vira "Aplicado" na imagem escolhida); o Voltar virou um botão redondo para caber.
- **Menu na tela deitada** (dono: "toco no centro e nada acontece"): o menu de blocos e os painéis Luz/Capítulos/Buscar só têm desenho para a tela em pé e abriam fora da tela na horizontal. Na horizontal o toque no centro (e a puxada de cima) abre o menu clássico em tela cheia; o painel Fonte, que tem desenho horizontal, continua.
- **BMP da Loja na tela de bloqueio** (dono: ainda havia manchas e degraus): as imagens da Loja são BMP de 8 bits e passavam pelo modo de 4 cinzas lisos. A conversão de BMP da tela de bloqueio agora usa o mesmo pontilhado ordenado 4x4 do visualizador.
- **Loja atualizada pelo site do GitHub** (dono): fotos enviadas para `wallpapers/enviar` no ramo `gh-pages` entram na Loja sozinhas. Uma automação do GitHub roda `tools/wallpapers/add_wallpapers.py` (do ramo `elementx`), atualiza o catálogo e esvazia a pasta. Nome igual substitui a imagem; aceita HEIC do iPhone. Recorte sempre no centro: capturas de tela do Instagram continuam passando por recorte manual.
- **Botão Baixar do site pelo canal oficial** (dono): o botão Baixar e a linha "Versão atual" do site seguem o branch `stable` (`stable.txt` e `elementx-x4pro.bin`), sem depender da página de Releases. A lista de novidades continua vindo das Releases.
- **Fotos como papéis de parede padrão** (dono, 1.0.4): saem as 6 imagens de IA; entram 6 fotos da Loja (Estação, Via Láctea, Ramo florido, Capim, Árvore, Lenha), guardadas no firmware como JPEG (cerca de 510 KB). Na primeira vez o aparelho grava a foto no cartão e a mostra pela mesma conversão das fotos do usuário, igual ao visualizador.
- **Raio na bateria ao carregar** (dono: aviso visual de que conectou): com o cabo USB ligado, a bateria da barra de cima mostra um raio preto no lugar da barra de nível (a bateria tem 24 x 13 px; raio sobre o nível ficava confuso). A porcentagem continua ao lado. A barra é redesenhada ao ligar/desligar o cabo (fora da leitura, como já acontecia).
- **Versão 1.0.4** (dono): build 60. Fotos da Loja como papéis de parede padrão (no lugar das imagens de IA) e raio na bateria ao carregar. Publicada direto no canal oficial (branch `stable`).
