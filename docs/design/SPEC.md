# SPEC.md — ElementX UI prototype (Xteink X4 Pro) — exhaustive specification

Conventions: coordinates are CSS px on the 454x774 screen (x right, y down, origin top-left of screen); firmware scales ×≈1.05 (see GLOBAL.md). "Screenshot:" cites files in `screens/` by name stem (number prefix omitted; see INDEX at end). All text is verbatim Portuguese. Gray levels g0–g255. Design tokens: GLOBAL.md; nav tree: NAV.md.

Initial state (defaults): screen=Desktop; clock style Clássico, scale 100%; reader font Newsreader 17.5pt (100%), line-height 1.66 (Normal), align justify, margin normal; brightness 70, warmth 45, light ON, dark OFF; Wi-Fi ON ("Casa_WiFi"), Bluetooth OFF; sort=recentes; library filter=todos; rotation 0°; auto-turn Off; bookmark none; PIN lock OFF (PIN 1234); Calibre disconnected; USB off; zoneLayout 0 (Clássico); left-hand off; shortcuts combo/power/home ON; edge R/L ON, invert OFF; bionic OFF; dictionary ON; footer ON; Kindle corner mark ON. User name shown: "Wellington". Fake date/time: real device clock; battery fixed "99%".

---------------------------------------------------------------
## 0. Global overlays/behaviour (apply everywhere)
- **Status bar** y0–36 (GLOBAL). Always on top except lock screen. Swipe down >22px starting on it → Control Center.
- **Dock** (GLOBAL) y690–758, x81–373. Tapping an icon = `showScreen(id)`; resets scroll to top; Settings returns to its main menu. Hidden in Reader.
- **Toast** top 52 (see GLOBAL) — used for confirmations (texts listed per screen).
- Screen background (non-reader): soft gray gradient (g228→g243→g236); in Reader the bg fades out and page bg is solid.
- Dark mode (`darkMode`) restyles every screen (GLOBAL dark theme) and persists across screens. Toggle sources: CC "Modo escuro", Luz sheet "Modo escuro" switch, Ajustes▸Tela "Modo escuro", setup step 2 "Modo escuro", bottom-button double tap (setting label only).
- **Orientation** (Rotation): 0°=portrait (default); 90°/270° = landscape (screen 754x474; library grid becomes 4 columns; Desktop clock 62px; reader margins +20; toolbar bottom 64; side zones top 40/bottom 84; bottom zone height 76; sheets max-height 92–94% scrollable; view side padding 26); 180°/270° = content rotated 180° (upside-down). Screenshots: rotacao-90/180/270-*.

---------------------------------------------------------------
## 1. Desktop ("Início") — dock 1 — screenshots: desktop-classico, desktop-modo-escuro, desktop-paisagem-90
Layout (portrait), all inside view padding 20:
1. Date: y84, centered, 13/500 ls .26 g107, first letter uppercase, format pt-BR long weekday: e.g. "Quinta-feira, 10 de dezembro" (`toLocaleDateString('pt-BR',{weekday:'long',day:'numeric',month:'long'})`).
2. Clock (style-dependent, y≈102–190): default **Clássico** = `HH:MM` 24h, Montserrat 84/300 ls -1.26 tabular, g37, line-height 1.04; centered, width 246.
3. Greeting y193: 12.5/500 g161 centered: "Bom dia, Wellington" (h<6 "Boa madrugada", <12 "Bom dia", <18 "Boa tarde", else "Boa noite" + ", Wellington").
4. Flexible spacer.
5. **Book card** (glass, radius 22, x20 y582 w414 h74, padding 13x15): left icon tile 42x42 radius 13 (white@.7, border) with `book-open` 23; middle: title "Dom Casmurro" 13.5/600 ellipsis; sub "Continuar lendo · **64%**" 11.5/500 g107 (bold part 600); progress bar 7px at 64% fill; right chevron-right 17 g161. Tap → Reader.
6. Dock.
Nothing else on Desktop (stat tiles / tool shortcuts / hint exist in CSS but are NOT rendered — owner decision: "Desktop voltou a ser só data, relógio e o livro atual").
Re-renders every 30 s (clock tick). Retro style ticks seconds every 1 s while Desktop visible.

### 1.1 Clock styles (long-press 480 ms on clock zone, or right-click, or Enter/Space when focused) — 7 styles
Sheet "Estilo do relógio" (screenshots desktop-relogio-folha-estilos[-rolada]): glass sheet, bottom 94 (above dock), left/right 14, padding 17x18, radius 22, max-height calc(100% - 116px), scrolls; transparent backdrop (tap closes); close ✕ (34 circle top-right). Title h3 "Estilo do relógio" 15.5/600; subtitle 11.5/500 g107 "Vale na hora para o Desktop — é o mesmo ajuste de Ajustes → Tela." Grid 3 columns gap 8 (cells ~122x110, radius 16, neumorphic; selected = dark gradient, white text), grid max-height 308 scrolls (7 cells → 3+3+1). Each cell: preview (46px tall) + name b 11.5/700 + small 9.5/600 (2 lines max). Below: "Tamanho do relógio" label 12.5/600 + value output right (e.g. "100%") and range 70–130 step 5 (live; scales via CSS zoom on the clock zone; also exists in Ajustes▸Tela and stays in sync). Picking a style applies immediately, closes the sheet, toast "Estilo do relógio: <Nome>".
Cells (order / name / subtitle / preview):
1. **Clássico** — "Digital grande" — "09:41" 23/300
2. **Digital retrô** — "LCD clássico, com segundos" — Share Tech Mono "09:41" in white@.72 rounded box
3. **Cartões** — "Hora e minuto em cartões" — two small cards "09" "41" bold
4. **Palavras** — "Hora por extenso em português" — "dez e **dezessete**" (light + bold)
5. **Minimalista** — "Números enormes empilhados, em degradê" — stacked "09" over "41" 20/800
6. **Arco do dia** — "O sol atravessa o arco" — small half-arc with dot
7. **Tipográfico** — "Hora e minuto empilhados" — "09" bold / short rule / "41" light
Rendering of each (portrait; screenshots desktop-relogio-*):
- Clássico: above.
- Retrô: glass card (radius 24, padding 13x24x12, margin 14 auto 4, max-width 94%): top meta row 10.5/700 UPPERCASE ls .14em g107: left `DOW · DD MON` (DOM SEG TER QUA QUI SEX SÁB; JAN FEV MAR ABR MAI JUN JUL AGO SET OUT NOV DEZ) and right "24H" (accent g61). Time row: ghost "88:88" at 8% under real digits `HH:MM` Share Tech Mono 64px color #23486B (g~71), then seconds `SS` 21px accent at right (margin 0 0 7 9).
- Cartões: two glass cards 88x110 radius 22 with digits 57/600 g37 separated by ":" 38/600 g107; faint 1px center line (fold) at 50%; gap 9; row margin-top 16.
- Palavras: centered block max-width 350; 41px/1.22 text; light(300, g107) part + strong(700, g37). Rules: m==0 → "<hora> horas"/"hora" (h==1) e.g. "treze horas", "uma hora"; midnight/noon → "meia-noite"/"meio-dia" (strong only); else "<hora por extenso> e <minuto por extenso>" ("dez e dezessete"). Hours: uma, duas, vinte e uma, vinte e duas, três…; numbers 0–59 by name (vinte e três, etc.). Below: date `D de <mês>` UPPERCASE 11/700 ls .14em accent g61 (e.g. "10 DE DEZEMBRO"). Screenshots palavras-12h0, 0h0, 13h5, 21h47.
- Minimalista: "HH" and "MM" stacked, 140px/800 line-height .92 ls -.03em, vertical gradient text (g~170 → g~100 → g~45 light theme; white→g~170 dark); below pt-BR date 13/500 g107.
- Arco do dia: SVG 300x160 viewBox, semicircle r116 center (150,148) stroke 5 round; track g~ rgba(27,39,51,.13), progress arc accent g61 from left to sun position; sun circle r9 fill g92 w/ white 2.5 stroke; end dots r4; time `HH:MM` 43/300 at 66% height; labels below: left "05:48" + caption "NASCER DO SOL", right "18:12" + "PÔR DO SOL" (fixed example times; p=(now-rise)/(set-rise) clamped 0–1). Width min(320, 90%).
- Tipográfico: "HH" 78/700 g37, rule 62x3 accent margin 10 0, "MM" 78/300 g107.
Landscape sizes: classic 62; retro digits 50/sec 17; flip 74x92/47; words 31; mini 78; arc width min(272,58%) time 35; typo 54.

---------------------------------------------------------------
## 2. Biblioteca — dock 2 — screenshots biblioteca-*
Layout:
- Header y58: h1 "Biblioteca" 23/600 left (x20); right search icon-button 40 circle (x394) → toggles search row.
- Search row (hidden by default, opens under header, margin-top 12): input pill placeholder "Buscar por título ou autor", live filtering (re-renders list; keeps focus/caret) on title+author (case-insens). Search button again hides it (not clearing text).
- Controls row (y102, height 32, centered, gap 12): **filters** (icon only, 32 circles, inactive g161 opacity .72, active g37 opacity 1 + 3px dot below): grid icon=Todos, book-open=Lendo, folder=Coleções (titles/aria: Todos, Lendo, Coleções). A 1px vertical divider, then **sort** icons: clock=Recentes, "AZ"=Título, user=Autor. NO text labels.
- Grid 2 columns gap 13, margin-top 16 (landscape 4 columns). Card (glass r22, padding 12/12/13, w200.5): cover 3:4 (174.5x232.7, r14, 1px border, light gradient) with, when no cover: book-open 30 icon (g161→) + "SEM COVER" i.e. "Sem capa" 8.5/700 UPPERCASE ls .09em g161. Title `.bt` 14/600 (margin-top 11) (current book has a 7px dot g43 with halo before the title); author 11.5/500 g107; if no cover: text button "+ Adicionar capa" 11/700 g61 (padding 4x2, h28); progress bar 5px (fill = pct) then caption 10.5/600 g161: "<n>% lido" | "Concluído" (100) | "Novo" (0). Current book ("Dom Casmurro") cover has a 2px dark ring (shadow 0 0 0 2px g43).
- Footer note: "4 livros · toque na capa para abrir · segure a capa para adicionar ou trocar a capa" 11.5/500 g161 centered (count = LIB length).
Data (LIB): Dom Casmurro / Machado de Assis / 64% / col "Machado de Assis"; Memórias Póstumas de Brás Cubas / Machado de Assis / 100 / same; O Cortiço / Aluísio Azevedo / 0 / "Clássicos brasileiros"; Iracema / José de Alencar / 23 / "Clássicos brasileiros". Books downloaded from OPDS/Calibre are appended (pct 0, no collection → "Sem coleção").
Behaviours:
- Tap card/cover → Reader (same sample book always), toast `Abrindo “<título>”`.
- Hold cover 550 ms → cover gets 2px ring (class holding) then opens file picker (image/*); chosen image becomes the cover (object-fit cover), toast `Capa adicionada a “<título>”`; "+ Adicionar capa" opens picker directly. Moving >10px cancels the hold. (Screenshots biblioteca-segurar-capa-estado-holding, biblioteca-com-capa-adicionada.)
- Filter Lendo: only 0<pct<100 (shows Dom Casmurro, Iracema); empty & no query → message "Nenhum livro em andamento. Toque em um livro em “Todos” para começar." (13/500 g107). Filter Coleções: groups with caption `lib-group` (10.5/800 UPPERCASE ls .07em g161) per collection name ("MACHADO DE ASSIS", "CLÁSSICOS BRASILEIROS"), cards under each, full-width heading rows.
- Sort Título: localeCompare pt-BR by title; Autor: by author then title; Recentes: original order.
- No match: "Nenhum livro encontrado." (13/500 g107).
- Dark mode variant: screenshot biblioteca-modo-escuro.

---------------------------------------------------------------
## 3. Caixa de ferramentas — dock 4 — screenshots ferramentas-p1/p2, ferramentas-calculadora-*
Header: back chevron (38 circle) + h2 "Caixa de ferramentas" 19/600 (back → Desktop). Grid 2 columns gap 11 margin-top 14; tile (glass r22, padding 15x13, column gap 9, h≈114): 40 circle icon (neumorphic, g61) + title b 13.5/700 + small 11/500 g107 (line-height 1.35). Tiles in order (icon | title | subtitle | action):
1. folder | Arquivos | Navegador do cartão microSD | → Arquivos
2. transfer | Transferência | Nuvem e modo USB | → Transferência
3. chart | Estatísticas | Seu tempo de leitura | → Estatísticas
4. mark | Destaques e vocabulário | Trechos marcados e palavras salvas | → Destaques
5. dict | Catálogos OPDS | Baixar livros de servidores | → Ajustes▸OPDS
6. book | Calibre | Enviar e receber do PC | → Ajustes▸Calibre
7. sliders | Calculadora | Mini-app embutido | toggles calculator panel under grid
8. display | Papéis de parede | Álbum da tela de bloqueio | → Ajustes▸Tela
9. sync (refresh) | Sincronizar | Progresso entre aparelhos | → Ajustes▸Conta
10. check | Versão de teste 1 | Prévia clicável do que vai para o aparelho · toque em cada item para testar | → Versão de teste 1 (spans both columns, row layout, icon left)
**Calculadora** (glass r22 padding 14, below grid, toggles on tile tap): display right-aligned 27/700 in inset field (min-h 52, r14, shows "0" initially); 4-column key grid gap 8, keys 46px high circles (r50%) 16/700: row1 `C ± % ÷`, row2 `7 8 9 ×`, row3 `4 5 6 −`, row4 `1 2 3 +`, row5 `0 . ⌫ =`; operators (÷ × − + % ±) text g26; "=" dark gradient white. Logic: digits append (leading 0 replaced); "." once; C reset; ⌫ delete last (min "0"); ± toggle sign; % divides by 100; operator chains evaluate previous; ÷0 keeps value; results rounded to 1e-10.

## 3.1 Arquivos — screenshots arquivos*
Header back (→ Ferramentas) + "Arquivos". Caption "Cartão microSD · toque em uma pasta para abrir (demonstração)" 12/500 g107. Search input "Buscar pasta" (pill; filters by name). Glass list (padding 6) of folder rows (file-row: 38 radius-12 icon tile with folder 20; name 13.5/600; description 11/500 g107; right count pill "<n> itens" 11/700 g161 on g221). Rows (name – description – count): AppFiles – Dados dos mini-apps – 12 | Fonts – Fontes instaladas – 18 | Pushed Books – Livros recebidos do celular – 6 | Pushed Fonts – Fontes recebidas – 3 | Pushed Images – Imagens recebidas – 9 | screenshots – Capturas de tela – 4 | wallpaper – Álbum da tela de bloqueio – 7 | XTApps – Mini-apps instalados – 5. Empty: "Nenhuma pasta encontrada." Bottom row: button "Atualizar" (flex 1) + "<total> arquivos no total" (total = 64) 12/700 g107. Tap folder → toast `Pasta “<nome>” (demonstração)` (folders do NOT open). Atualizar → toast `Arquivos atualizados · 64 no total`.

## 3.2 Transferência — screenshots transferencia-*
Header "Transferência". Segmented (full width, margin-top 12): **Nuvem** | **Modo USB**.
- Nuvem: sec "Tarefas"; task row(s): name b 12.5/700, progress bar, small "Transferência concluída" (100%) or "Transferindo… N%"; right status 10.5/800 ("Concluído" / "0%…"). Initial: "Memórias Póstumas de Brás Cubas.epub" 100%. Primary full button "Nova tarefa" → adds next of [O Alienista.epub, A Moreninha.epub, Fonte Newsreader.otf, wallpaper-montanhas.png], toast "Nova tarefa criada (simulada)", progresses +25% every 420 ms to "Concluído", then added to history as "<nome> · concluída agora". sec "Histórico": glass list rows with check icon + text: "Iracema.epub · recebido do celular · ontem", "Fonte Bitter.otf · enviada · segunda". Button "Atualizar" → toast "Transferências atualizadas".
- Modo USB: glass row: title "Modo USB", small "Desligado · conecte o cabo USB-C para ativar" / "Ativo · aparelho visível no computador como unidade USB", status dot 11px (g~200 off / g43 on). Primary button "Ativar modo USB" / "Desativar modo USB" (toasts "Modo USB ativo (simulado)" / "Modo USB desligado"). Note 11.5/500 g161: "No modo USB o X4 Pro aparece como um pendrive: arraste livros, fontes e imagens para as pastas Pushed do cartão."

## 3.3 Estatísticas — screenshots estatisticas-*
Header "Estatísticas de leitura" (back → Ferramentas). Segmented Semana | Mês | Ano. Big glass card (centered, padding 16x14): value 30/700 ("3h 42m") + key "TEMPO DE LEITURA" 10/800 UPPERCASE g161. Three cells (grid 3, gap 8; value 14/700, key 8.5/800 UPPERCASE): Média por dia | comparação (label "VS. SEMANA ANTERIOR"/"VS. MÊS ANTERIOR"/"VS. ANO ANTERIOR") | Maior leitura (value 11.5px multiline). Chart card: sec "Leitura por dia" (inside, margin 12x14), bars (flex gap 5, height 104, bar max-width 26, radius 6/6/3/3, fill dark gradient g76→g42; max bar darker) with label under (8.5/700 g161). Footer "Dados deste aparelho (demonstração)." 11.5/500 g161.
Data: Semana: total "3h 42m", média "32 min", comp "+18%", maior "Domingo · 58 min", bars seg25 ter42 qua18 qui55 sex36 sáb76 dom58 (max = sáb). Mês: "15h 20m", "31 min", "+9%", "Dia 14 · 1h 12m", bars sem 1 55, sem 2 72, sem 3 48, sem 4 86. Ano: "62h 05m", "29 min", "+24%", "Agosto · 9h 40m", bars jan30 fev38 mar45 abr52 mai60 jun55 jul70 ago92 set66 out74 nov80 dez58. Bar height = max(8, value/maxValue*100)%.

## 3.4 Destaques e vocabulário — screenshots destaques-*
Header "Destaques e vocabulário". sec "Destaques · Dom Casmurro". Each highlight = button note-row (neumorphic r16 padding 11x13): excerpt in Newsreader 14.5/1.5 g64 with highlighted words bold on pale-gray bg (adjacent highlighted words merge into one trecho; 5 words of context each side, "…" when truncated) + meta 10.5/700 g161 "Dom Casmurro · Capítulo I — Do título · pág. 42 — toque para voltar ao trecho". Tap → Reader at that page, toast "De volta ao trecho destacado". Empty: glass empty-state (52 circle icon bookmark 24; b "Nenhum destaque ainda"; p "Na leitura, segure e arraste sobre o texto para selecionar um trecho e toque em “Destacar trecho”. Os trechos marcados aparecem aqui.").
sec "Vocabulário": rows with word (Newsreader 17/600) + definition: "**<classe>.** <definição>" 12/500 g107. Empty: icon book-text, "Vocabulário vazio", "Segure uma palavra na leitura e toque em “Salvar palavra”. Ela fica guardada aqui com a definição."
Button "Exportar em Markdown" (block) + note "Baixa um arquivo .md com os destaques e o vocabulário desta sessão." Export file `elementx-destaques.md`: `# ElementX — Destaques e vocabulário` / `## Destaques · Dom Casmurro (Machado de Assis)` bullets `- “<excerpt>” — <Capítulo — título>, pág. <n>` (or `_Nenhum destaque nesta sessão._`) / `## Vocabulário` bullets `- **palavra** (classe): definição` (or `_Nenhuma palavra salva nesta sessão._`). Toast "Arquivo Markdown baixado".

## 3.5 Versão de teste 1 — screenshots versao-de-teste-1-p1..p3, teste1-item-*
Header "Versão de teste 1" (back → Ferramentas). Hero glass: badge "✓ FASE 1 · LEITURA" (dark pill 9.5/800 UPPERCASE with check 12) ; h3 "Exatamente o que vai para o seu X4 Pro" 17/700; p "Esta é a **prévia clicável** da primeira versão de teste do ElementX. Nada além destes 12 itens entra nesta versão — e **cada item abaixo é tocável**: ele abre a tela correspondente no protótipo, do mesmo jeito que vai ser no aparelho, para você testar o fluxo antes da instalação."; meta chips: "Base CrossPoint 2.0.0", "Instalação pelo cartão", "12 itens"; primary button "Começar pela Leitura" → Reader.
sec "Conteúdo desta versão · toque para testar". 12 items (test-item: r18 neumorphic, min-h 62; left 40 circle icon; title 13.5/700; description 11/500 g107 with bold g37; right "✓ INCLUÍDO" (8.5/800 UPPERCASE) + chevron). Items (icon | title | description | action on tap):
1. display | Rodapé mínimo | Só **capítulo — título** à esquerda, **horário** no centro e **bateria** à direita. Sem nome do livro em nenhuma página. | Reader + toast "Rodapé: só capítulo · horário · bateria — sem o nome do livro"
2. rotate | Rotação em 4 orientações | **Retrato 0° · Paisagem 90° · Retrato invertido 180° · Paisagem invertida 270°** — dentro do menu Texto (Aa), sincronizado com Ajustes → Tela e Ajustes → Leitura. | Reader + Texto sheet scrolled to rotation + toast "Rotação: 4 orientações aqui no menu Texto"
3. buttons | Botões configuráveis · seus padrões | E toque = próxima · E segurar = fonte maior · D toque = anterior · D segurar = fonte menor. Luz por **E+D juntos, Power 2× ou segurar Home** — tudo muda em Ajustes → Botões. | Ajustes▸Botões + toast "Botões: seus padrões — tudo reconfigurável aqui"
4. mark | Marcador estilo Kindle | Canto **superior direito**, invisível até tocar. Toque salva a página e a fitinha aparece; toque de novo remove. No modo canhoto, vai para a esquerda. | Reader + toast "Toque no canto superior direito da página para salvar"
5. dict | Dicionário em português + vocabulário | **Segure uma palavra** para ver o verbete em PT. “Salvar palavra” guarda no vocabulário, em Ferramentas → Destaques e vocabulário. | Reader + toast "Segure uma palavra no texto para abrir o dicionário"
6. check | Destaques com exportação Markdown | Segure e arraste sobre o texto para destacar um trecho. Trechos agrupados em um item só, com **exportar em .md**. | Destaques + toast "Destaques e vocabulário · exportar em Markdown no fim da tela"
7. "Aa" glyph (Newsreader 17/600) | Fontes · Montserrat + 4 serifadas | Interface e leitura em **Montserrat**; leitura também em **Newsreader, EB Garamond, Bitter e Playfair Display**. Tamanho de **70% a 220%**, com pinça e segurar a lateral. | Reader + Texto sheet scrolled to font chips + toast "Fontes: Montserrat + 4 serifadas · tamanho 70% a 220%"
8. bookOpen | Leitura biônica | Primeiras letras de cada palavra em **negrito** para guiar o olhar. Liga/desliga no menu Texto (Aa) e em Ajustes → Leitura. | Reader + Texto sheet scrolled to bionic row + toast "Leitura biônica: ligue a chave e veja o texto mudar"
9. list | Capítulos | Lista completa do livro com progresso por capítulo. Toque em um capítulo para ir direto a ele. | Reader + Capítulos sheet opened
10. clock | Ir para % | Dentro de Capítulos: deslize até a **porcentagem** do livro e toque em **Ir** para pular direto àquela página. | Capítulos sheet with slider focused + toast "Ir para %: deslize e toque em Ir"
11. info | Notas de rodapé em cartão | Toque em **[1]** ou **[2]** no texto e a nota abre em um cartão sobre a página — sem sair da leitura. | Reader page 0 + toast "Toque em [1] no texto para abrir a nota de rodapé"
12. refresh | Virada automática · pausa no menu | 15s · 30s · 45s · 60s no menu Texto. Ela **PAUSA** enquanto qualquer menu, folha ou cartão está aberto e **RETOMA sozinha ao fechar** — não desliga. | Reader + Texto sheet scrolled to auto-turn + toast "Virada auto: escolha 15s — ela pausa com o menu aberto e retoma ao fechar"
Footer glass "Como testar a virada que pausa" (b 13/700) ordered list 11.5/500: 1 "Abra o item **Virada automática** e escolha **15s** no menu Texto." 2 "Com a virada ligada, **abra qualquer menu** (centro, Aa ou Capítulos): a página **não vira** enquanto ele está aberto." 3 "**Feche o menu**: a contagem retoma sozinha e a página volta a virar — sem precisar ligar de novo." Then button "Voltar às Ferramentas".
Also reachable from Ajustes▸Sobre.

---------------------------------------------------------------
## 4. Leitura (Reader) — dock 3 — screenshots leitura-*
Full screen (status bar stays y0–36; dock hidden). Page `readerpage` y36–774, bg: light g253→(g237 at defaults via Light model) / dark g30; padding 24px (margin) 30 / 14. No header, no book title at top. 
- **Text** `#rtext` x30 y60 w394 h672 (flex fills), font per settings, color g44 (dark g230), line-height 1.66, justify with hyphenation (hyphens:auto; manual for left/center), paragraph margin-bottom 1em; bottom 22px fade mask. Margins: Estreita 18 | Normal 30 | Larga 46 px each side (+20 in landscape).
- **Footer** `pagefoot` (y732–760; 10.5/500 g161): left "`<Capítulo X> — <título>`" (e.g. "Capítulo I — Do título"), center `HH:MM`, right battery glyph (21x11) + "99%". Preceded by nothing else (progress bar CSS exists but unused). Hide with Ajustes▸Leitura "Rodapé da leitura" OFF.
- **Bookmark ribbon**: invisible touch target 44x52 at top 0 right 22 (inside view, i.e. y36–88, x388–432; left 22 in lefty). Tap toggles; when set a 26x40 ribbon (g~100, gradient-less) hangs at the top-right corner. Toasts "Página salva" / "Marcador removido"; when Kindle mark disabled: toast "Marcador de canto desligado em Ajustes → Leitura". Toolbar "Marcador" button toggles the same bookmark (button shows dark 'on' state when saved).
- **Edge handles** 20 px wide strips at x0 and x434, y116–654, each with a faint 3x52 bar (g108@.22) centered; drag vertically: 1.6 px = 1 unit; right = **Brilho**, left = **Temperatura** (swapped when "Inverter os lados"; sides swap with lefty; disabled when switch off). Feedback indicator pill (bottom 104, centered, dark g32@.88, white 12/600 with sun icon 14): "Brilho 70% · Neutra" (Neutra if 34≤warmth≤66, Fria <34, Quente >66) or "Luz desligada"; 1400 ms.
- **Tap zones** (device px): prev x0–100 / next x354–454 (y92–664); centre x100–354 (y92–664); bottom y678–774 (96px). Because the text layer sits above the zone buttons, taps on text are interpreted by x/y: x<22% → previous page (next if lefty), x>78% → next page, middle → toggle toolbar, y > screen height-96 → open Texto sheet. Side zone **hold** 480 ms → font size ±0.5 pt repeating every 140 ms (right = bigger, left = smaller; swaps in lefty? CSS flips positions so physical right in lefty = prev/smaller… prototype keeps `next=+`), shows indicator "Fonte 100% · 17,5 pt"; disabled by switch "Segurar botão de página muda a fonte". When a dictionary/footnote card is open any zone tap only closes the card.
- Turning pages: `turnPage(±1)` → e-ink flash then render. Page 0 + prev → toast "Início do capítulo"; last page (13 pages in sample) + next → toast "Fim desta amostra do protótipo". Turning closes sheets/footnote; keeps bookmark state (single global flag).
- **Text sample**: 13 pages from Dom Casmurro (caps. I–V: 2–3 pages each: pages 0-2 Cap. I "Do título", 3-4 Cap. II "Do livro", 5-6 Cap. III "A denúncia", 7-8 Cap. IV "A idéia", 9-10 Cap. V "O agregado", 11-12 Cap. XIII "Capitu"). Page numbers/pcts: pág.42/64%, 43/65, 44/66, 48/67, 49/68, 58/71, 59/72, 66/74, 67/75, 74/77, 75/78, 112/86, 113/87. Footnote markers [1] (page 0) and [2] (page 11). Jumping to chapters VI–XII, XIV shows the last page (13th) with overridden footer ("Capítulo VI — Tio Cosme") and pct = min(97, 60+2*n). Full text is embedded in the HTML (PAGES array); firmware uses real EPUB text instead.
- **Light model**: page background = rgb interpolated between (250,250,248) cool and (252,243,218) warm by warmth/100, multiplied by dim=.86+.14*brightness/100; plus a warm/cool veil (alpha ≤.20/.16) and black veil when brightness<62 (alpha (62-b)/100*.55); light OFF → page g237-ish (#EFF1F3) and veil .18; dark → g30. On firmware map to frontlight PWM/warmth; keep prototype only as preview.
- **Word interaction**: every word is a tappable span (`.word`, radius 3, padding 0 1). Highlighted words keep bg g198 (dark g94). Search hits use class hl (same gray).
- **Pinch** (2 pointers) on text: font size scales live (clamped 12.25–38.5), indicator shown, re-render at end; cards closed at start.
- **Auto page turn**: every N s (15/30/45/60) `turnPage(1)` while in Reader; paused (timer cleared/re-armed) while toolbar, any sheet, dictionary or footnote card is open; closing any of them re-arms the timer (hideSheets→scheduleAuto; toolbar closing via hideSheets; touching the reader re-arms). At last page: toast "Virada automática pausada — fim da amostra". Setting toast "Virada automática a cada 15s — pausa com o menu aberto e retoma ao fechar" / "Virada automática desligada".

### 4.1 Toolbar (centre tap toggles) — screenshots leitura-toolbar-aberta
Glass pill panel x14 y560 w426 h144 (bottom 86), radius 20, padding 10x8, flex-wrap; 6 buttons each ~96x56 (first row 4, second row 2 wider) radius 18 neumorphic, icon 20–21 over label 9.5/600 g82, gap 4. Order/labels: **Biblioteca** (grid icon) → closes menus and goes to Biblioteca; **Fonte** ("Aa" Newsreader 19/500 text) → Texto sheet; **Luz** (sun) → Luz sheet; **Marcador** (bookmark) → toggle (dark when on); **Capítulos** (list) → Capítulos sheet; **Buscar** (search) → Buscar sheet. Opening the toolbar pauses auto-turn; tapping centre again (or a side/bottom zone, or opening a card) closes it.
Sheet common style (`.sheet`): left/right 14, bottom 14, radius 22, padding 17x18x15, glass, ✕ close top-right; slides up .22s; only one open at a time; closing the toolbar closes sheets.

### 4.2 Texto (Aa) sheet — screenshots leitura-folha-texto-*, leitura-fonte-*, leitura-tamanho-*, leitura-espacamento-*, leitura-alinhamento-*, leitura-margem-*, leitura-atalho-*
Opened by bottom tap or toolbar "Fonte". `font-sheet` max-height 76% (landscape 92%), scrolls vertically, padding 14x16x12, bottom 14. Content top→bottom:
1. Head: h3 "Texto" 15/600 left; right label "PRÉVIA AO VIVO" 10/700 UPPERCASE ls .06em g161 (padding-right 36 for ✕).
2. Preview box (inset white@.72 r14, padding 9x12x10, single line ellipsis, font = chosen font at min(size,26)px, align/line-height follow): "Capitu olhou para mim com olhos de ressaca…" (bionic applies).
3. Font carousel (horizontal scroll, no scrollbar, gap 8, padding 10x2x4): chips 78x58 radius 16, "Aa" 23/500 in that font + name 8.5/700: **Newsreader**, **Garamond**, **Bitter**, **Playfair**, **Montserrat**; selected = dark chip, scrolls into view. Tap → toast "Fonte: <nome completo>" (Newsreader/EB Garamond/Bitter/Playfair Display/Montserrat), page re-renders.
4. Row "TAMANHO" (label 10.5/700 UPPERCASE w98 g161) + stepper: [A−] 36 circle, value pill 118 wide "100% · 17,5 pt" 12/700 (format `<pct>% · <pt com vírgula> pt`), [A+]. Step ±0.5 pt. Range 12.25–38.5 pt; 100% = 17.5.
5. Row "AJUSTE FINO": slider 70–220 step 1 (live), labels under ("70% · menor" left, "220% · maior" right; 9.5/700 g161, padding-left 108).
6. Hint: "Pinça sobre o texto também ajusta o tamanho. Segurar a lateral de página (› aumenta, ‹ diminui) idem — vale em toda a faixa, de 70% a 220%." 10.5/500 g161.
7. "ESPAÇAMENTO" segmented: **Compacto** (1.45) | **Normal** (1.66) | **Amplo** (1.9).
8. "ALINHAMENTO" segmented (icons 17x13): left-aligned lines icon = À esquerda, full lines = Justificado, centered = Centralizado. Toast "Alinhamento à esquerda"/"Alinhamento justificado"/"Texto centralizado".
9. "MARGENS" segmented: **Estreita** | **Normal** | **Larga**.
10. Bionic row (top border): label "LEITURA BIÔNICA" + desc "Primeiras letras em negrito guiam o olhar e aceleram a leitura" (10/500 g107) + switch. ON → toast "Leitura biônica ligada"; bold the first max(1, round(0.45*letters)) letters (1 letter if ≤2) of each word; synced with Ajustes▸Leitura.
11. "VIRADA AUTO" segmented: **Off** | **15s** | **30s** | **45s** | **60s**.
12. Separator row "ROTAÇÃO" + current label right (`rot-cur` 12/700): "Retrato · 0°" | "Paisagem · 90°" | "Retrato invertido · 180°" | "Paisagem invertida · 270°" | "Automática". 4 tiles in a row (92.8x72.6, r14; mini phone outline 20x28 rotated by the angle + two-line label 9/700): "Retrato 0°", "Paisagem 90°", "Invertido 180°", "Pais. inv. 270°"; selected dark. Tap → `setRotation` (device resizes/flips) + toast "<Label> · <deg>°". Row "AUTOMÁTICA" + switch (ON → toast "Rotação automática ativada", no tile selected).
13. "ATALHOS" row: three buttons **Conforto** (18pt, lh 1.78, margin normal, justify), **Compacto** (15.5pt, 1.45, estreita, left), **Acessível** (35pt = 200%, 1.9, larga, left). Toast "Atalho aplicado: Conforto" / "Compacto" / "Acessível · 200%".
14. Text button "← Voltar à Biblioteca" (11.5/600 g107, full width) → Biblioteca.
Closing (✕ / backdrop) resumes auto-turn.

### 4.3 Luz sheet — screenshots leitura-toolbar-luz-folha, leitura-luz-*
Title "Luz frontal", sub "Também dá para arrastar nas bordas da página." Rows: "Luz ligada" (switch, default ON); "Modo escuro" / "Página escura, texto claro" (switch). Label "Brilho" + output "70%"; slider 0–100 with value balloon; label "Temperatura" + output "Neutra"/"Fria"/"Quente" (<34 Fria, >66 Quente); slider 0–100 (default 45). Brightness slider >0 turns light ON. Toggling light/brightness/temp shows the bottom indicator. Dark toggle toast "Modo escuro ligado/desligado". All light controls (CC, Tela, setup, reader) stay in sync.

### 4.4 Buscar sheet — screenshots leitura-buscar-*
Title "Buscar no livro", sub "As ocorrências ficam destacadas na página." Input placeholder "Ex.: Capitu, ironia, lacuna…" + primary "Buscar" (Enter also). Result line (11.5/500 g107): "N ocorrência(s) nesta página." | "Nenhuma ocorrência nesta página." | empty: "Digite uma palavra para buscar." Search is substring, case-insens, current page only; matches get gray highlight. (Prototype limitation: single page.) Input autofocus on open.

### 4.5 Capítulos sheet — screenshots leitura-capitulos-*
Backdrop (transparent, tap closes). Sheet max-height 78% flex column: title "Capítulos", sub "Dom Casmurro · toque em um capítulo para ir até ele". Scrolling list (opens scrolled so current row is centered). Row (r16 neumorphic, min-h 52, padding 9x12x9x9): number circle 34 (12/800) | text: "Capítulo <romano> — <título>" 13/700 ellipsis + meta line: progress bar 5px + caption 10.5/600 ("Lendo · 42% · pág. 42" for current, "Lido · pág. N" for earlier, "pág. N" for later) | check icon 17 on read chapters. Current row = dark with white text and white number circle. Chapter progress: previous chapters 100%, later 0%, current 42% (first page of chapter) or 78% (later page) or 35% (override).
Chapters (n, roman, title, page): 1 I Do título 42; 2 II Do livro 48; 3 III A denúncia 58; 4 IV A idéia 66; 5 V O agregado 74; 6 VI Tio Cosme 80; 7 VII D. Paula 86; 8 VIII É tempo 90; 9 IX A ópera 94; 10 X Aceito a teoria 98; 11 XI Uma idéia saída 102; 12 XII Uma vara de marmelo 106; 13 XIII Capitu 112; 14 XIV O primeiro filho 118.
Tapping a row: closes everything, e-ink flash, jumps, toast "Capítulo <romano> — <título>".
Bottom block "Ir para" (b 13/700) + output "64%" (12.5/700); slider 0–100 + primary "Ir" (slider initial = current page's pct). "Ir": page index = round(p/100*12); toast "Você foi para <pct>% · página <n> de 318".

### 4.6 Cards (all absolute, z above page, width min(292, 100%-36), radius 22, padding 16x17x14, glass-ish white@.92, shadow, appear .18s scale .97→1)
- **Dictionary card** (hold word 380 ms; toolbar closes; positioned above the word, below if no room; clamp 10px from edges): ✕ (32) top-right; headword = normalized lowercase word, Newsreader 23/500; class line 10.5/700 UPPERCASE ls .06em g26 (e.g. "SUBSTANTIVO MASCULINO"); definition 13/500 g82 lh 1.55; buttons row: primary "Destacar" (highlights this word; toast "Palavra destacada na página") + "Salvar palavra" (adds to vocabulary, toast `“<palavra>” salva no vocabulário (<n>)`); full-width "Selecionar trecho a partir daqui" → shows top hint pill (sel-hint, y12, dark pill 11.5/600: "Arraste ou toque até a última palavra do trecho" + ✕ 26) and toast "Agora arraste ou toque até a última palavra do trecho"; then drag/tap on a later word extends the selection (anchor stays). Selected word bg g194 + 1px ring g106. Word not in dictionary → class "termo do texto" and definition "“<palavra>” aparece neste trecho de Dom Casmurro. No contexto da página, ajuda a compor a cena narrada por Bentinho — repare em como a palavra se liga às vizinhas na frase." Entries (norm word – class – def) are in the HTML `DICT`: ressaca, imaginação, pergunta, calou, mirá-la, mirar, página, olhos, voz, peso, pesasse, casmurro, título, livro, noite, trem, versos, ironia, lacuna, apelido (full texts in HTML; firmware needs a real pt dictionary). Hyphenated words fall back to first part. Dictionary can be disabled in Ajustes▸Leitura ("Dicionário").
- **Selection card** (long-press then drag across words; releasing with ≥2 words): class line "TRECHO SELECIONADO · N PALAVRAS"; text “…” (Newsreader 14.5, truncated at 150 chars + "…"); buttons primary "Destacar trecho" (toast "Trecho destacado (N palavras)"; stored per word) and "Copiar" (toast "Trecho copiado"); ✕. Releasing on a single word opens the dictionary instead. No rotation controls in cards.
- **Footnote card** (tap superscript "[1]"/"[2]"; tap again closes): class line (Nota title, UPPERCASE) and Newsreader 14.5 body. Nota 1 title "Nota 1 · os versos do trem": "Os versos recitados pelo rapaz do trem nunca são reproduzidos no romance. Machado deixa a lacuna de propósito: o que importa não é o poema, e sim o cochilo de Bentinho — é dele que nasce o apelido Dom Casmurro." Nota 2 title "Nota 2 · olhos de ressaca": "“Olhos de ressaca” é a expressão de José Dias para os olhos de Capitu: olhos que puxam para dentro, como a vaga que se retira da praia e arrasta o que está na areia. Bentinho retoma a imagem ao longo de todo o livro."
- Tapping anywhere else closes an open card first (selection > dict > footnote), before any other tap action.

### 4.7 Left-hand mode (Ajustes▸Botões / setup): swaps prev/next zones, swaps edge handles, moves ribbon to top-left. Screenshot leitura-canhoto-*.
### 4.8 Reader in dark mode: page g30, text g230; sheets g40; see leitura-modo-escuro-*.

---------------------------------------------------------------
## 5. Central de Controle (pull-down) — screenshots central-de-controle*
Open: drag down >22px on the status bar (any screen); close: swipe up >36px on panel, tap backdrop (rgba(20,32,46,.18)), or "Bloquear tela".
Panel x10 y8 w434 h≈422 radius 26 padding 14x16x13, glass (white@.72 blur). Top→bottom: handle 44x4 centered; header row: "Central de Controle" 14/700 | "Bateria 99%" 11/600 g107; label "Brilho" + "70%", slider with balloon; label "Temperatura" + "Neutra", slider, caption row "FRIA" … "QUENTE" 10/700 g161; 2x2 grid gap 8 of tiles (196x56 r18; 34 circle icon (inactive inset g221, active dark with white icon) + name 12/700 + state 10/600 g107): **Wi-Fi** (icon wifi; "Casa_WiFi"/"Desligado"), **Bluetooth** (bt rune; "Ligado"/"Desligado"), **Modo escuro** (moon; "Ligado"/"Desligado"), **Luz frontal** (sun; "Ligada"/"Desligada"); primary full button "Bloquear tela" (→ closes panel, lock); caption "Deslize para cima ou toque fora para fechar" 10/600 g161. Tapping tiles toggles + toast ("Wi-Fi ligado/desligado", "Bluetooth ligado/desligado", "Modo escuro ligado/desligado"; light shows indicator). Each of the 6 items can be hidden via Ajustes▸Tela▸Itens da Central (hidden item vanishes, grid reflows: screenshot central-de-controle-itens-ocultos).

## 6. Tela de bloqueio — screenshots bloqueio-*
Triggered by: CC "Bloquear tela", Ajustes▸Tela "Bloquear tela agora", or preview "Pré-visualizar papel atual" (forces the current wallpaper). Covers entire screen incl. status bar. Without PIN: ONLY the wallpaper image (no clock/battery/text — owner decision); invisible full-screen button; tap = unlock (no toast). With PIN (Geral▸Senha de bloqueio ON): wallpaper + white scrim from 30%→62% height; block at bottom (y403–774): title "Tela bloqueada · digite seu PIN" 12.5/600 g82; 4 dots 13px (2px ring g~45%; filled g43 as digits entered); 3x4 pad of 58 circle keys (gap 9): 1–9, bottom row "Sair" (clears entry), "0", "Apagar" (backspace); key 19/600 (act keys 12/700 g107). After 4 digits: correct (1234) → unlocks, toast "Desbloqueado"; wrong → dots shake .3s, toast "PIN incorreto — tente de novo", clears after 380 ms.
Wallpapers (album, 4 built-in SVG 480x800, light grays): "Montanhas ao amanhecer" (bg g234, sun disc g205, three mountain layers g162/g119/g78), "Ondas concêntricas" (concentric circles r40..310 strokes g~150/g~170 + center dot g78), "Folha" (leaf shape g~180 with veins), "Geometria ElementX" (X mark g78/g~150 + small dot + rounded frame). Selection each lock: random without repeat until all used ("Trocar a cada bloqueio" ON); uploaded photos join the album. Screenshots bloqueio-wallpaper-1..4.

---------------------------------------------------------------
## 7. Ajustes — dock 5 — screenshots ajustes-*
Main (ajustes-menu-principal): h1 "Ajustes" 23/600; p "Toque em um item para abrir os ajustes dele." 12/500 g107; glass list (padding 6) of 7 rows (set-item: padding 13x10, hair divider): 38 circle icon + title 14.5/600 + sub 11.5/500 g107 + chevron-right. Rows: **Conta** (user) "Vincular / sincronizar dados"; **Geral** (globe) "Data e hora, idioma, bloqueio"; **Tela** (monitor) "Bloqueio, atualização, luz"; **Rede** (wifi) "Wi-Fi, Bluetooth, Link"; **Botões** (device) "Teclas laterais, gestos"; **Leitura** (book-open) "Layout, estilo de leitura"; **Sobre** (info) "Atualização, informações". Sub-panel header = back chevron + h2; back → menu.
Row grammar: card-list with `srow`s (title + optional desc + switch/select/button). Section labels (`.sec`). Select options are native dropdowns (firmware: popup list).

### 7.1 Conta (ajustes-conta*)
Card: avatar circle "W" (dark circle 38, white 15/700) | "Wellington" / "Conta ElementX vinculada a este aparelho"; switch row "Sincronização automática" / "Progresso, marcadores e destaques" (ON); row "Última sincronização" / "Hoje, às 03:12 · tudo em dia". sec "Sincronização de progresso"; paragraph "Estilo CrossPoint Sync / KOReader: o progresso viaja entre aparelhos com a sua chave. O que você lê aqui continua no outro aparelho, na mesma página." Card: "Chave de sincronização" / "caju-8f3k-29qx · toque em Copiar para usar no outro aparelho" + button "Copiar" (toast "Chave copiada: caju-8f3k-29qx"); "Neste aparelho" / "Dom Casmurro · 64% · página 42" (live with reading position); "Na nuvem" / "Dom Casmurro · 64% · sincronizado". Buttons row: primary "Sincronizar agora" (label → "Sincronizando…" disabled 900 ms; then last-sync = "Hoje, às HH:MM · tudo em dia", cloud = current pct, toast "Progresso sincronizado · Dom Casmurro <pct>%") and "Vincular aparelho" (toast "Código de vínculo: 482 913").

### 7.2 Geral (ajustes-geral*)
Card: switch "Data e hora automáticas" / "Usa a rede para acertar o relógio" (ON); switch "Formato de 24 horas" (ON, no desc); select "Idioma" / "Idioma da interface": Português (Brasil)*, English, Español. sec "Bloquear e desbloquear": select "Bloqueio automático" / "Tempo até a tela de bloqueio": 1 minuto, 5 minutos, 15 minutos*, Nunca; switch "Senha de bloqueio" / "PIN de 4 dígitos ao desbloquear" (OFF; toggling toast "Bloqueio com PIN ligado · PIN do protótipo: 1234" / "Bloqueio com PIN desligado"). Card with nav rows: "Configuração inicial" / "Idioma, luz e gestos em 3 passos" → Setup; "Avançado" / "Resposta dos botões, tempos de toque" → Avançado.
**Configuração inicial** (ajustes-setup*): intro "Três passos rápidos para deixar o ElementX do seu jeito. Pode pular e voltar quando quiser."; progress dots (3 bars 26x5, filled up to step); caption "Passo N de 3 · Idioma|Luz frontal|Gestos" 11/800 UPPERCASE g161. Step 1: three option cards (name b + small, check circle 24 at right): Português (Brasil) "Interface e dicionário em português"; English "Interface in English"; Español "Interfaz en español"; legend "O idioma vale para a interface inteira. Dá para trocar depois em Ajustes → Geral." Step 2: glass slider block (Brilho %, Temperatura Fria/Neutra/Quente) + card with switches "Luz frontal ligada" and "Modo escuro" / "Página escura com texto claro"; legend "Na leitura, arrastar a borda da página ajusta brilho e temperatura sem sair do livro." Step 3: mini touch map (see 7.5) + switch "Modo canhoto" / "Inverte páginas, bordas de luz e o canto do marcador"; legend "Laterais viram a página, o centro abre a barra de ferramentas, tocar embaixo abre as fontes, segurar uma palavra abre o dicionário e segurar e arrastar sobre o texto seleciona um trecho. Tudo ajustável em Ajustes → Botões." Footer: buttons "Pular" (→ back, toast "Configuração inicial pulada — dá para voltar quando quiser") and primary "Continuar" (last step "Concluir" → back, toast "Configuração inicial concluída").
**Avançado**: card of selects: "Resposta do botão" / "Velocidade de reação das teclas" [Rápida*, Padrão]; "Tempo de segurar o botão" / "Até o gesto “segurar” valer" [Curto, Padrão*, Longo]; "Velocidade do toque duplo" / "Janela entre os dois toques" [Curta, Padrão*, Longa]; "Tempo de toque longo" / "Vale para o dicionário e atalhos" [Curto, Padrão*, Longo] (non-functional in prototype).

### 7.3 Tela (ajustes-tela-p1..p4, ajustes-tela-papeis-parede-final)
sec "Luz frontal": card switches "Luz frontal" / "Liga e desliga a iluminação da tela" (ON); "Modo escuro" / "Página escura com texto claro; interface escurecida" (OFF); "Night Shift" / "Luz mais quente ao anoitecer" (OFF; ON → warmth 68 + light on, toast "Night Shift ligado · luz quente"; OFF → warmth 45, "Night Shift desligado"). Slider block: Brilho (value%) + Temperatura (Fria/Neutra/Quente), 0–100.
sec "Tela e atualização": select "Modo de atualização" / "Equilíbrio entre nitidez e velocidade do e-ink" [Rápido, Equilibrado*, Suave]; "Limpeza anti-ghosting" / "Atualização completa da tela e-ink" [A cada 5 páginas, A cada 10 páginas*, A cada 20 páginas]; switch "Melhoria de tela" / "Contraste e nitidez adaptativos" (ON); select "Fonte do sistema" / "Fonte da interface ElementX" [Montserrat*, Sistema]; select "Porcentagem da bateria" / "Onde o número aparece na barra" [Externa*, Interna, Ocultar].
sec "Rotação": select "Rotação da tela" / "4 orientações · também no menu Texto da leitura" [Automática, Retrato · 0°*, Paisagem · 90°, Retrato invertido · 180°, Paisagem invertida · 270°]; 4 rot-tiles (same as sheet); switch "Automática" / "Segue o sensor ao virar o aparelho".
sec "Relógio do Desktop": 7-style grid (same cells; scroll box max-height 332) + slider "Tamanho do relógio" 70–130 + note "Estilo e tamanho valem na hora, para os 7 estilos. Segurar o relógio no Desktop abre os mesmos ajustes."
sec "Central de Controle": nav row "Itens da Central" / "Escolha os itens que aparecem ao deslizar de cima" → sub-page "Itens da Central": intro "Os itens ligados aparecem na Central de Controle ao deslizar de cima para baixo." + switches (all ON): "Brilho"/"Controle deslizante de brilho"; "Temperatura"/"Controle deslizante de temperatura"; "Wi-Fi"/"Botão liga/desliga"; "Bluetooth"/"Botão liga/desliga"; "Modo escuro"/"Botão liga/desliga"; "Luz frontal"/"Botão liga/desliga".
sec "Tela de bloqueio · Wallpapers": switch "Trocar a cada bloqueio" / "Sorteia sem repetir até o álbum acabar" (ON); info row "Sobre o wallpaper" / "Só a imagem aparece — sem relógio, progresso ou bateria por cima (sua escolha)". Primary "Adicionar do aparelho" (multi-image picker; toast "Foto adicionada ao álbum e em uso" / "<n> fotos adicionadas ao álbum"); note "Abre o seletor de imagens do celular ou do computador — dá para escolher várias de uma vez. As fotos entram no álbum e na rotação da tela de bloqueio, só nesta sessão."; count "4 papéis no álbum · toque em um para usar · ✕ remove os seus" (adds " · N enviado(s) por você"); **album grid** 2 cols gap 10, cells 202x94 r16 (selected = 1px dark border+ring) with image and name caption (9.5/600 white on bottom gradient): the 4 wallpaper names; custom ones have a ✕ (28 circle, red-ish → gray) delete (toast "Papel de parede removido"); tap selects (toast "Papel de parede atual: <nome>"). Buttons: "Pré-visualizar papel atual" (→ lock preview) and primary "Bloquear tela agora".

### 7.4 Rede (ajustes-rede*)
Switches: "WLAN 2.4G" / "Casa_WiFi · conectado" (ON); "Bluetooth" / "Para fones e controles de página" (OFF); "Interconexão (Beta)" / "Parear com o celular Android" (OFF; toast "Interconexão ligada · procurando o celular…"/"desligada"); "Modo avião" / "Desliga todas as conexões" (OFF, no effect). Wi-Fi/BT sync with CC. sec "Link · Receber arquivos": QR box (glass, QR 168 in white 190 square r12 — pseudo-random decorative QR), "elementx.local/receber" 13.5/600, "Aponte a câmera do celular Android para o QR code e envie livros, fontes e wallpapers — sem instalar nada.", "Código temporário 482 913" (accent 11.5/600); button "Abrir página de envio" (toast "Aguardando arquivos do celular…"). sec "Serviços de terceiros": nav rows with icon: "Catálogos OPDS" / "Servidores de livros · buscar e baixar" → OPDS; "Calibre" / "Enviar e receber da sua biblioteca no PC" → Calibre; "KOReader / CrossPoint Sync" / "Sincronização de progresso com chave" → Conta.
**Catálogos OPDS** (ajustes-opds*): intro "Servidores salvos neste aparelho (demonstração). Busque e baixe — o livro cai direto na Biblioteca."; servers card: "Biblioteca Pública Digital" / "opds.biblioteca.exemplo · conectado" + "ATIVO" (11/700); "Clássicos em Português" / "opds.classicos.exemplo · conectado"; "Servidor de casa" / "192.168.0.12:8080 · calibre local". Search input "Buscar nos catálogos…"; sec "Catálogo"; rows (cat-row: title 13/700, small "<autor> · <servidor>" + button primary "Baixar" or disabled "Na Biblioteca"): O Alienista (Machado de Assis · Clássicos em Português); A Moreninha (Joaquim Manuel de Macedo · Biblioteca Pública Digital); O Guarani (José de Alencar · Clássicos em Português); Triste Fim de Policarpo Quaresma (Lima Barreto · Biblioteca Pública Digital); Capitães da Areia (Jorge Amado · Biblioteca Pública Digital); Vidas Secas (Graciliano Ramos · Servidor de casa). Baixar → added to Biblioteca, toast `“<título>” baixado para a Biblioteca`. Empty: "Nenhum livro encontrado nos catálogos." Button "+ Adicionar servidor" (toast "Cole o endereço do servidor OPDS para salvar (demonstração)").
**Calibre** (ajustes-calibre*): card "Estado da conexão" / "Desconectado · calibre fechado no PC" (↔ "Conectado · calibre aberto no PC (simulado)") with 11px dot; "Última transferência" / "Nenhuma nesta sessão". Primary "Conectar ao Calibre"/"Desconectar" (toasts "Calibre conectado (simulado)"/"Calibre desconectado"); buttons "Enviar livro atual" (needs connection else toast "Conecte ao Calibre primeiro"; sets "Enviado “Dom Casmurro” · Hoje, às HH:MM", toast "Livro atual enviado ao Calibre (simulado)") and "Receber livros" (adds next OPDS book not owned; "Recebido “<título>” · Hoje, às HH:MM", toast "“<título>” recebido na Biblioteca"; none left: "Nada novo para receber · …", toast "Nenhum livro novo no Calibre"); note "Demonstração: a conexão e as transferências são simuladas neste protótipo."

### 7.5 Botões (ajustes-botoes-p1..p4, mapa-toques-*)
sec "Teclas laterais": selects: "E · toque" / "Botão esquerdo, toque curto" [Próxima página*, Página anterior, Sem ação]; "E · segurar" / "Botão esquerdo, toque longo" [Texto maior*, Texto menor, Sem ação]; "D · toque" / "Botão direito, toque curto" [Página anterior*, Próxima página, Sem ação]; "D · segurar" / "Botão direito, toque longo" [Texto menor*, Texto maior, Sem ação].
sec "Área de toque inferior": "Toque" / "Botão físico inferior" [Voltar*, Início, Sem ação]; "Toque duplo" / "Dois toques seguidos" [Alternar escuro*, Alternar luz, Sem ação]; "Segurar" / "Toque longo no botão" [Início*, Voltar, Sem ação].
sec "Power duas vezes": "Ação do duplo Power" / "Pressionar o Power duas vezes seguidas" [Sem ação, Atualizar, Alternar escuro, Suavização, Barra de status, Luz, Nuvem*].
sec "Atalhos de luz frontal": text "As três formas podem ficar ativas ao mesmo tempo. Cada uma tem sua própria chave."; switches (ON): "E + D juntos" / "Alternar a luz em todas as telas"; "Power duas vezes" / "Duplo toque no botão Power"; "Segurar Home" / "Pressionar e segurar o Home por 1 segundo" (toast "Atalho ativado/desativado").
sec "Fonte e gestos de borda": switches: "Segurar botão de página muda a fonte" / "Segurar próxima página aumenta; anterior diminui" (ON); "Borda direita · brilho" / "Arrastar na borda direita durante a leitura" (ON); "Borda esquerda · temperatura" / "Arrastar na borda esquerda durante a leitura" (ON); "Inverter os lados" / "Brilho à esquerda, temperatura à direita" (OFF; toast "Lados dos gestos invertidos/no padrão"); "Modo canhoto" / "Inverte de uma vez: páginas, bordas de luz e o canto do marcador" (OFF; toast "Modo canhoto ligado — páginas, bordas de luz e marcador invertidos"/"Modo canhoto desligado").
sec "Mapa de toques · leitura": live **touch map** (tmap: 414x352, border 2px, r22): top strip (h30, dashed bottom) "DESLIZAR DE CIMA · CENTRAL DE CONTROLE"; left/right edge bars (18 wide, dark g~85@.55, vertical text "BRILHO"/"TEMPERATURA", or "DESLIGADA" faded when switch off; swapped by invert/lefty); two side boxes (23% wide, dashed, r14) "Página anterior"/"Próxima página" + small "TOQUE NA LATERAL" (swapped in lefty; hidden when layout Deslizar); centre box "Barra de ferramentas" + "TOQUE NO CENTRO" (or "Deslize para o lado" + "VIRAR A PÁGINA" for layout Deslizar); marker pill (dark, with bookmark icon) "Marcador" top-right (top-left in lefty; faded "Marcador off" when disabled); bottom strip (h46, dashed top) "Toque embaixo" + "FONTES · AA". Legend: "**Segurar uma palavra** abre o dicionário" (or "Dicionário desligado em Ajustes → Leitura") + " · **segurar a lateral** muda o tamanho da fonte" (if enabled) + ". Layout de zonas: **<Clássico|Inferior|Livro|Deslizar>**" + " · **modo canhoto ligado**" + ". O mapa acompanha as suas escolhas ao vivo." Mini version (262px high, no legend) used in setup step 3.
sec "Zonas de toque": 4 options in 2x2 grid (zone-opt r16, mini diagram 86px tall with shaded areas + label 10.5/700): **Clássico** (3 vertical thirds), **Inferior** (left 30% / right 70% / bottom strip), **Livro** (left 38% / right top / right bottom), **Deslizar** (full area + bottom strip). Selected = 2px dark border; toast "Layout de zonas aplicado". (Only affects the map in the prototype; real reader keeps the classic 22/56/22 zones — decide in firmware.) Nav row "Avançado" / "Resposta do botão, tempos de segurar e de toque".

### 7.6 Leitura (ajustes-leitura*)
sec "Fonte padrão": select "Fonte do livro" / "Vale para livros novos e atuais" [Newsreader, EB Garamond, Bitter, Playfair Display, Montserrat] (toast "Fonte padrão: <nome>"); glass preview paragraph (Newsreader 16.5, justify, lh 1.6): "Uma noite destas, vindo da cidade para o Engenho Novo, encontrei no trem da Central um rapaz aqui do bairro, que eu conheço de vista e de chapéu." (follows font & bionic); slider block "Tamanho da fonte" + output "100% · 17,5 pt", range 70–220 step 2 with labels "70% · menor"/"220% · maior" (applies live).
sec "Layout e estilo": select "Alinhamento" / "Como o texto se distribui na página" [Justificado*, À esquerda, Centralizado] (toast "Alinhamento: …"); select "Direção de leitura" / "Orientação da página · 4 posições, igual a Tela e ao menu Texto da leitura" [Automática, Retrato · 0°*, Paisagem · 90°, Retrato invertido · 180°, Paisagem invertida · 270°]; select "Margens" / "Largura do texto na página" [Estreitas, Médias*, Largas]; switch "Rodapé da leitura" / "Só capítulo, horário e bateria — sem o nome do livro nas páginas" (ON; toast "Rodapé da leitura ligado/desligado").
sec "Ferramentas de leitura": switches: "Leitura biônica" / "Primeiras letras de cada palavra em negrito para guiar o olhar" (OFF); "Dicionário" / "Segurar uma palavra abre o verbete em português" (ON; toast "Dicionário ativado — segure uma palavra na leitura"/"desativado"); "Destacar trechos" / "Marcar trechos e palavras" (ON, no effect); "Marcador estilo Kindle" / "Toque no canto superior cria a fitinha · o lado segue o modo canhoto" (ON; OFF removes the current bookmark; toast "Marcador de canto ligado/desligado"); "Estatísticas de leitura" / "Tempo e ritmo registrados neste aparelho" (ON). Button "Ver estatísticas de leitura" → Estatísticas.

### 7.7 Sobre (ajustes-sobre*, ajustes-creditos)
Logo card: 54x54 rounded-square logo (X cross strokes + dot), "Element**X**" 19/600 (X accent g61), "Versão 0.9.0 · protótipo". Card rows: "Atualização do sistema" / "ElementX 0.9.0 · base XTOS Licorice 26112401"; "Nome do aparelho" / "Meu X4 Pro"; "Modelo" / "Xteink X4 Pro"; "Armazenamento" / "1,9 GB livres de 4 GB · cartão SD 214 MB usados"; "Bateria" / "99% · estimativa de 3 semanas de leitura". Nav row "Créditos" / "Quem criou o ElementX" → Créditos (logo + "ElementX — criado por Wellington Henrique de Freitas" 15.5/600 + "@35elementos" accent 13.5/600). Buttons: primary "Versão de teste 1 · ver prévia clicável"; "Verificar atualização" (toast "Você está na versão mais recente"); "Redefinir de fábrica" (red-ish text; first tap → label "Toque de novo para confirmar" for 2.6 s; second tap → toast "Demonstração: nada foi apagado").

---------------------------------------------------------------
## 8. Implementation notes / things NOT reachable or purely decorative
- Sample-only: the book text, 13 pages, chapter list, dictionary (20 words), stats numbers, OPDS/Calibre/Transfer/Files data are fixtures.
- Prototype-only (not firmware): neumorphic shadows, glass blur, gradients, browser pickers.
- Not interactive/unreachable: Date/time automation, language switching (select has no effect), refresh/anti-ghosting/system-font/battery-percent selects, advanced timings, side-key selects, Power select, "Modo avião", "Destacar trechos", "Estatísticas de leitura" switches, zone layouts beyond the map. Pinch gestures can't be exercised with a mouse (code path read: two pointers, scale = distance ratio). Pull-down CC verified by drag. Selection via touch long-press relies on `contextmenu` on Android as backup.
- Unused CSS (not rendered): desk-stats, desk-tool mini-app row, desk-hint, library "continue strip"/"lib-nowbar", sort pills with text, cover-btn, nav of file rows.

## INDEX of screenshots (screens/)
- 01-desktop-classico.png
- 02-desktop-relogio-folha-estilos.png
- 03-desktop-relogio-folha-estilos-rolada.png
- 04-desktop-relogio-retro.png
- 05-desktop-relogio-cartoes.png
- 06-desktop-relogio-palavras.png
- 07-desktop-relogio-minimalista.png
- 08-desktop-relogio-arco.png
- 09-desktop-relogio-tipografico.png
- 10-desktop-relogio-escala-70.png
- 100-ajustes-calibre-recebido.png
- 101-ajustes-sobre-redefinir-armado.png
- 102-ajustes-tela-papeis-parede-final.png
- 103-ajustes-tela-previsualizar-papel.png
- 104-ajustes-botoes-mapa-toques-layout-deslizar.png
- 105-ajustes-botoes-mapa-toques-canhoto-invertido-off.png
- 106-leitura-pagina-capI-p1.png
- 107-leitura-toolbar-aberta.png
- 108-leitura-toolbar-luz-folha.png
- 109-leitura-luz-brilho-30.png
- 11-desktop-relogio-escala-130.png
- 110-leitura-luz-quente-85.png
- 111-leitura-luz-fria-10.png
- 112-leitura-luz-desligada.png
- 113-leitura-luz-modo-escuro.png
- 114-leitura-modo-escuro-pagina.png
- 115-leitura-modo-escuro-toolbar.png
- 116-leitura-modo-escuro-folha-texto-p1.png
- 117-leitura-buscar-folha.png
- 118-leitura-buscar-sem-ocorrencia.png
- 119-leitura-buscar-com-ocorrencias-capXIII.png
- 12-central-de-controle.png
- 120-leitura-buscar-vazio-aviso.png
- 121-leitura-capitulos-folha.png
- 122-leitura-capitulos-lista-fim.png
- 123-leitura-capitulos-irpara-90.png
- 124-leitura-capitulos-irpara-90-resultado.png
- 125-leitura-capitulo-VI-via-lista.png
- 126-leitura-marcador-salvo-toolbar.png
- 127-leitura-marcador-fitinha-canto.png
- 128-leitura-folha-texto-p1.png
- 129-leitura-folha-texto-p2.png
- 13-central-de-controle-estados-alt.png
- 130-leitura-fonte-newsreader.png
- 131-leitura-fonte-eb-garamond.png
- 132-leitura-fonte-bitter.png
- 133-leitura-fonte-playfair-display.png
- 134-leitura-fonte-montserrat.png
- 135-leitura-tamanho-70pct.png
- 136-leitura-tamanho-220pct.png
- 137-leitura-espacamento-1.45.png
- 138-leitura-espacamento-1.9.png
- 139-leitura-alinhamento-left.png
- 14-central-de-controle-via-gesto-statusbar.png
- 140-leitura-alinhamento-center.png
- 141-leitura-margem-estreita.png
- 142-leitura-margem-larga.png
- 143-leitura-biônica-ligada.png
- 144-leitura-atalho-conforto.png
- 145-leitura-atalho-compacto.png
- 146-leitura-atalho-acessivel.png
- 147-leitura-virada-auto-15s-toast.png
- 148-leitura-folha-texto-fim-rotacao-atalhos.png
- 149-leitura-dicionario-trem.png
- 15-desktop-modo-escuro.png
- 150-leitura-dicionario-destacar-toast.png
- 151-leitura-dicionario-salvar-palavra-toast.png
- 152-leitura-dicionario-palavra-generica.png
- 153-leitura-selecao-arrastando-em-andamento.png
- 154-leitura-selecao-cartao-trecho.png
- 155-leitura-selecao-destacar-toast.png
- 156-leitura-selecao-a-partir-daqui-dica.png
- 157-leitura-selecao-a-partir-daqui-cartao.png
- 158-leitura-nota-rodape-1.png
- 16-central-de-controle-modo-escuro.png
- 163-leitura-toque-centro-toolbar.png
- 167-leitura-borda-direita-arrastar-brilho.png
- 168-leitura-borda-esquerda-arrastar-temperatura.png
- 169-leitura-capitulo-VI-rodape.png
- 17-bloqueio-wallpaper-1.png
- 170-leitura-biônica-na-pagina.png
- 171-leitura-sem-rodape.png
- 172-leitura-marcador-desligado-toast.png
- 173-leitura-marcador-toque-canto-salvo.png
- 174-leitura-marcador-toque-canto-removido.png
- 175-leitura-canhoto-marcador-esquerda.png
- 176-leitura-canhoto-toolbar.png
- 177-leitura-virada-auto-15s-com-toolbar-aberta-pausa.png
- 178-leitura-modo-escuro-dicionario.png
- 179-leitura-modo-escuro-capitulos.png
- 18-bloqueio-wallpaper-2.png
- 180-leitura-modo-escuro-luz.png
- 181-leitura-luz-desligada-pagina.png
- 182-leitura-destaque-na-pagina.png
- 183-toolbar-biblioteca-vai-para-biblioteca.png
- 184-biblioteca-toque-livro-abre-leitura-toast.png
- 185-desktop-continuar-lendo-abre-leitura.png
- 186-teste1-item-footer.png
- 187-teste1-item-buttons.png
- 188-teste1-item-bookmark.png
- 189-teste1-item-dict.png
- 19-bloqueio-wallpaper-3.png
- 190-teste1-item-highlights.png
- 191-teste1-item-autoturn.png
- 192-teste1-item-goto.png
- 193-teste1-item-footnote.png
- 194-teste1-item-rotation.png
- 195-teste1-item-fonts.png
- 196-teste1-item-bionic.png
- 197-teste1-item-chapters.png
- 198-leitura-pagina-capI-p2.png
- 199-leitura-inicio-do-capitulo-toast.png
- 20-bloqueio-wallpaper-4.png
- 200-leitura-fim-da-amostra-toast.png
- 201-leitura-pagina-capXIII-p1-nota-2.png
- 202-leitura-pagina-capII-p1.png
- 203-leitura-segurar-lateral-direita-fonte-maior-indicador.png
- 204-leitura-segurar-lateral-esquerda-fonte-menor-indicador.png
- 205-leitura-toque-lateral-direita-real-pagina-seguinte.png
- 206-rotacao-90-desktop.png
- 207-rotacao-90-biblioteca.png
- 208-rotacao-90-ajustes.png
- 209-rotacao-90-leitura.png
- 21-bloqueio-pin.png
- 210-rotacao-90-leitura-toolbar.png
- 211-rotacao-90-leitura-folha-texto.png
- 212-rotacao-90-leitura-capitulos.png
- 213-rotacao-90-central-de-controle.png
- 214-rotacao-180-desktop.png
- 215-rotacao-180-biblioteca.png
- 216-rotacao-180-ajustes.png
- 217-rotacao-180-leitura.png
- 218-rotacao-180-leitura-toolbar.png
- 219-rotacao-180-leitura-folha-texto.png
- 22-bloqueio-pin-2-digitos.png
- 220-rotacao-180-leitura-capitulos.png
- 221-rotacao-180-central-de-controle.png
- 222-rotacao-270-desktop.png
- 223-rotacao-270-biblioteca.png
- 224-rotacao-270-ajustes.png
- 225-rotacao-270-leitura.png
- 226-rotacao-270-leitura-toolbar.png
- 227-rotacao-270-leitura-folha-texto.png
- 228-rotacao-270-leitura-capitulos.png
- 229-rotacao-270-central-de-controle.png
- 23-bloqueio-pin-errado.png
- 230-rotacao-automatica-toast.png
- 231-ajustes-itens-da-central-padrao.png
- 232-ajustes-itens-da-central-alguns-desligados.png
- 233-central-de-controle-itens-ocultos.png
- 234-ajustes-tela-papel-enviado-com-x.png
- 235-desktop-relogio-palavras-12h0.png
- 236-desktop-relogio-palavras-0h0.png
- 237-desktop-relogio-palavras-13h5.png
- 238-desktop-relogio-palavras-21h47.png
- 239-desktop-relogio-arco-0630.png
- 24-bloqueio-pin-desbloqueado-toast.png
- 240-desktop-relogio-arco-1920.png
- 241-biblioteca-6-livros-p1.png
- 242-biblioteca-6-livros-p2.png
- 243-biblioteca-6-livros-p3.png
- 244-biblioteca-filtro-lendo-vazio.png
- 25-dock-biblioteca.png
- 26-dock-leitura.png
- 27-dock-ferramentas.png
- 28-dock-ajustes.png
- 29-biblioteca-todos-recentes.png
- 30-biblioteca-segurar-capa-estado-holding.png
- 31-biblioteca-busca-aberta.png
- 32-biblioteca-busca-machado.png
- 33-biblioteca-busca-sem-resultado.png
- 34-biblioteca-filtro-lendo.png
- 35-biblioteca-filtro-colecoes.png
- 36-biblioteca-ordem-titulo.png
- 37-biblioteca-ordem-autor.png
- 38-biblioteca-com-capa-adicionada.png
- 39-biblioteca-modo-escuro.png
- 40-ferramentas-p1.png
- 41-ferramentas-p2.png
- 42-ferramentas-calculadora-aberta.png
- 43-ferramentas-calculadora-7x8.png
- 44-arquivos.png
- 45-arquivos-busca-pushed.png
- 46-arquivos-busca-vazia.png
- 47-arquivos-pasta-toque-toast.png
- 48-arquivos-atualizar-toast.png
- 49-transferencia-nuvem.png
- 50-transferencia-nuvem-nova-tarefa.png
- 51-transferencia-nuvem-tarefa-concluida.png
- 52-transferencia-usb-desligado.png
- 53-transferencia-usb-ativo.png
- 54-estatisticas-semana.png
- 55-estatisticas-mes.png
- 56-estatisticas-ano.png
- 57-destaques-vocabulario-vazio-p1.png
- 58-destaques-vocabulario-preenchido-p1.png
- 59-destaques-vocabulario-preenchido-p2.png
- 60-destaques-exportar-toast.png
- 61-versao-de-teste-1-p1.png
- 62-versao-de-teste-1-p2.png
- 63-versao-de-teste-1-p3.png
- 64-ajustes-menu-principal.png
- 65-ajustes-conta-p1.png
- 66-ajustes-geral-p1.png
- 67-ajustes-setup-p1.png
- 68-ajustes-avancado-p1.png
- 69-ajustes-tela-p1.png
- 70-ajustes-tela-p2.png
- 71-ajustes-tela-p3.png
- 72-ajustes-tela-p4.png
- 73-ajustes-cccfg-p1.png
- 74-ajustes-rede-p1.png
- 75-ajustes-rede-p2.png
- 76-ajustes-opds-p1.png
- 77-ajustes-opds-p2.png
- 78-ajustes-calibre-p1.png
- 79-ajustes-botoes-p1.png
- 80-ajustes-botoes-p2.png
- 81-ajustes-botoes-p3.png
- 82-ajustes-botoes-p4.png
- 83-ajustes-leitura-p1.png
- 84-ajustes-leitura-p2.png
- 85-ajustes-sobre-p1.png
- 86-ajustes-sobre-p2.png
- 87-ajustes-creditos-p1.png
- 88-ajustes-setup-passo1-english.png
- 89-ajustes-setup-passo2-luz.png
- 90-ajustes-setup-passo3-gestos.png
- 91-ajustes-setup-concluir-toast.png
- 92-ajustes-conta-sincronizando.png
- 93-ajustes-conta-sincronizado-toast.png
- 94-ajustes-conta-copiar-chave-toast.png
- 95-ajustes-geral-pin-ligado-toast.png
- 96-ajustes-opds-busca-machado.png
- 97-ajustes-opds-baixado-toast.png
- 98-ajustes-calibre-enviar-sem-conexao-toast.png
- 99-ajustes-calibre-conectado-enviado.png
