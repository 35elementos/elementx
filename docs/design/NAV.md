# NAV.md — Navigation map

Entry: boots on **Desktop**. Dock (5 icons) always visible except in Reader.

```
Desktop (Início)  [dock 1]
 ├─ card "Dom Casmurro · Continuar lendo · 64%" ───────────────► Reader
 └─ long-press clock (480ms) ─► Clock-style sheet (7 styles + size slider) ─ ✕/backdrop/pick closes

Biblioteca [dock 2]
 ├─ search icon ─► search field (live filter title/author)
 ├─ filters (icons): Todos | Lendo | Coleções     sort (icons): Recentes | Título (A–Z) | Autor
 ├─ tap card/cover ─► Reader (toast Abrindo “<título>”)
 ├─ hold cover 550ms / "+ Adicionar capa" ─► system image picker (adds cover)

Leitura [dock 3 — dock hidden]
 ├─ centre tap ─► Toolbar: Biblioteca→Biblioteca | Fonte→Texto sheet | Luz→Luz sheet | Marcador (toggle) | Capítulos→Capítulos sheet | Buscar→Buscar sheet
 ├─ bottom 96px tap ─► Texto (Aa) sheet [font chips, size, spacing, align, margins, bionic, auto-turn, rotation 4 tiles + Automática, presets Conforto/Compacto/Acessível, "← Voltar à Biblioteca"]
 ├─ side taps: prev / next page (lefty swaps); hold side margin: font ±
 ├─ top-right corner: bookmark ribbon toggle
 ├─ edges (20px strips): drag vertical → right = brilho, left = temperatura (invert/disable in Ajustes→Botões)
 ├─ hold word (380ms) ─► Dictionary card [Destacar | Salvar palavra | Selecionar trecho a partir daqui | ✕]
 ├─ hold+drag over text ─► Selection card [Destacar trecho | Copiar | ✕]
 ├─ tap [1]/[2] ─► Footnote card
 ├─ pinch ─► font size live
 └─ swipe down from status bar ─► Control Center (also from any screen)

Ferramentas [dock 4] = "Caixa de ferramentas" (10 tiles)
 ├─ Arquivos ─► Arquivos (folders list, search, Atualizar)            [back→Ferramentas]
 ├─ Transferência ─► tabs Nuvem | Modo USB                            [back→Ferramentas]
 ├─ Estatísticas ─► tabs Semana | Mês | Ano                           [back→Ferramentas]
 ├─ Destaques e vocabulário ─► list; item→Reader at page; "Exportar em Markdown" [back→Ferramentas]
 ├─ Catálogos OPDS ─► Ajustes▸OPDS (back→Ajustes menu)
 ├─ Calibre ─► Ajustes▸Calibre
 ├─ Calculadora ─► toggles inline calculator below the grid
 ├─ Papéis de parede ─► Ajustes▸Tela (scroll to wallpapers)
 ├─ Sincronizar ─► Ajustes▸Conta
 └─ Versão de teste 1 (full-width) ─► list of 12 items; each opens a target screen (see SPEC) [back→Ferramentas]

Ajustes [dock 5] menu: Conta | Geral | Tela | Rede | Botões | Leitura | Sobre
 ├─ Conta
 ├─ Geral ─► Configuração inicial (3 steps; back→Geral) ; Avançado (back→Geral)
 ├─ Tela ─► Itens da Central (back→Tela) ; Pré-visualizar papel atual → Lock screen preview ; Bloquear tela agora → Lock
 ├─ Rede ─► Catálogos OPDS (back→Rede) ; Calibre (back→Rede) ; KOReader/CrossPoint Sync → Conta (back→Rede)
 ├─ Botões ─► Avançado (back→Botões)
 ├─ Leitura ─► "Ver estatísticas de leitura" → Estatísticas (back→Ferramentas)
 └─ Sobre ─► Créditos (back→Sobre) ; "Versão de teste 1 · ver prévia clicável" → Versão de teste 1

Overlays
 Control Center (pull-down): Brilho, Temperatura, Wi-Fi, Bluetooth, Modo escuro, Luz frontal, Bloquear tela → Lock screen
 Lock screen: tap anywhere unlocks (no PIN) | PIN pad (if Geral▸Senha de bloqueio ON; PIN 1234; Sair / Apagar)
```
Back rules: Tools sub-pages (files, transfer, stats, notes, test1) → Ferramentas; Ferramentas back chevron → Desktop; Settings sub-panel back → Ajustes menu except dynamic ones (`data-backdyn`): setup/avancado/cccfg/opds/calibre/creditos return to the panel that opened them (default fallback: Rede for OPDS/Calibre as default, Geral for setup). Switching dock tab resets Settings to its menu (openSub(null)).
