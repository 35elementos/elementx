# GLOBAL.md — Design tokens (ElementX prototype)

Source: `ElementX — Protótipo da Interface.html` (single HTML, vanilla JS). Everything below was read from CSS + computed styles.

## Device panel / mapping
- Prototype device: 480x800 CSS px outer bezel (#232A31 -> g~40, radius 40, padding 13). **Screen = 454 x 774 CSS px** (portrait), radius 28.
- Landscape (90/270): outer 780x500 -> **screen 754 x 474**. 180/270 additionally rotate the whole `.screen` by 180deg (content upside-down).
- All sizes in SPEC.md are CSS px at 454x774. Firmware panel (Xteink X4: 480x800 portrait, 1-bit/4-gray e-ink) must be mapped PROPORTIONALLY: scale factor = panelW/454 (≈1.057) horizontally, panelH/774 (≈1.034) vertically. Use one uniform scale (≈1.05) and let the vertical remainder be extra bottom spacing.
- Screenshots in `screens/` are 908x1548 (deviceScaleFactor 2) of the screen only (landscape 1508x948).
- The whole UI is forced to grayscale (`.screen{filter:grayscale(1)}`): NO colour carries meaning. Gray levels below are luminance 0-255 (0 black, 255 white).

## Fonts
| Role | Family | Weight | Size |
|---|---|---|---|
| UI (everything not reader text) | **Montserrat** (fallback system sans) | 300/400/500/600/700/800 | see table |
| Reader body, dictionary word, notes text, footnote card, highlights excerpts, test-item "Aa" icon, font-picker "Aa" | selectable: Newsreader (default) / EB Garamond / Bitter / Playfair Display / Montserrat | 400 body, 500 headwords | 17.5 px default (12.25–38.5) |
| Retro clock digits | **Share Tech Mono** (monospace) | 400 | 64 (landscape 50), seconds 21 |
Font labels in picker: Newsreader, Garamond (EB Garamond), Bitter, Playfair (Playfair Display), Montserrat. Meta text: Newsreader "Serifa · editorial moderna"; EB Garamond "Serifa · clássica de livro antigo"; Bitter "Serifa slab · robusta"; Playfair Display "Serifa · contraste alto, elegante"; Montserrat "Sem serifa · moderna".

### UI type scale (px / weight / letter-spacing / colour gray)
- Status bar clock & battery: 12/600, g77
- Page titles (Biblioteca, Ajustes): 23/600, ls -0.46px, g37
- Sub-page titles (h2 in sub-head): 19/600, ls -0.285, g37
- Desk clock classic: 84/300, ls -1.26, tabular-nums, g37; date 13/500 ls .26 g107; greeting 12.5/500 g161
- Card title: 13.5–14.5/600–700; card subtitle 11–11.5/500 g107
- Section label (`.sec`): 10.5/700 UPPERCASE ls .84px g161, margin 20px 4px 8px
- Row title (`.srow b`) 13.5/600; row description 11.5/500 g107 line-height 1.4
- Button text 13/600 (small 11.5/600, preset 11/700, segmented 10.5/700)
- Micro caps (stats key, badges): 8.5–10/800 UPPERCASE ls .05–.07em g161
- Toast: 12/600 white on g32@.92 pill

## Gray palette (light theme)
ink g37 (#1B2733) | ink2 g107 (#5D6D7E) | ink3 g161 (#93A3B1) | status text g77 | inactive dock icon g126 | toolbar button text g82 | reader text g44
Screen bg: gradient 168deg g228 -> g243 (46%) -> g236 (+ soft radial highlights); reader page bg g253 (#FDFDFB, becomes ~g237 at default light 70%/45% — see Light model).
Accent (active/primary): gradient 145deg #3C3C3C -> #1C1C1C (g60->g28), text white. "accent" g61, "accent-dark" g33, "vivid" g43, "vivid-dark" g26.
Neumorphic surface (buttons/rows/tiles): gradient 145deg #FAFCFE -> #E8F0F7 (g252->g239) + shadow `4px 4px 9px rgba(163,182,204,.4), -4px -4px 9px rgba(255,255,255,.95)` + 1px border rgba(27,39,51,.15).
Inset track (neu-track): g221 (#DDDDDD) with inset shadow `3px 3px 6px rgba(140,165,190,.5), inset -3px -3px 6px rgba(255,255,255,.95)`, 1px border rgba(27,39,51,.14).
Glass card (`.glass`): white@.58 + blur 16px, 1px border rgba(27,39,51,.17), radius 22, shadow `0 10px 28px rgba(31,52,74,.13)`.
Hair/divider: rgba(27,39,51,.15). Highlight on page: g198 (#C6C6C6); word-select (dict-sel) g194 with 1px g106 ring. Footnote marker "[1]": bold, .68em, superscript, g43.
**E-ink adaptation note**: gradients/shadows/blur/translucency are prototype-only. On e-ink render: flat white/g240 surfaces, 1px g~200 borders (2px for selected/active), active = solid black (g26) with white text, inactive = white with black text, tracks g221, progress fill g43.

## Dark theme (`.screen.dark`; toggled by Modo escuro)
ink g237 | ink2 g182 | ink3 g144 | reader page g30 (#171F28) | reader text g230 | screen bg gradient g38->g46 | sheet/glass surface g40 (#222932) with 1px rgba(255,255,255,.20) border | buttons g45 (#262E37) | inset fields g31 (#1A2027) | "on" state g78 (#454F59) with white text (segmented/chips/switch) — but dock active, primary buttons etc. become light: gradient #F2F2F2->#C6C6C6 with text #181818 (chapters current row, rot tiles on, clock-opt on, cc-tile.on icon, sort). Highlight g94 (#5E5E5E); dict-sel g76 ring g168. Status bar text #C7D3DE.

## Corner radii
Screen 28 | glass card/sheet 22 | toolbar 20 | dict card 22 | CC panel 26 | list cards (cat/task/note/ch rows) 16 | test-item 18 | tool tile 22 | cover 14 | buttons/pills/segmented/inputs 999 | icon buttons & dock buttons 50% | switch 999 | chip 16 | rot-tile 14 | zone-opt 16 | wp-cell 16 | QR box 12 | calc display 14.

## Status bar (all screens except lock; stays visible in reader)
Height 36, padding 6px 18px 0, flex space-between, 12/600 g77. Left: clock `HH:MM` (24h). Right group gap 8: Wi-Fi icon (15x15 stroke 2) + battery group (gap 4): battery glyph 23x12 (rounded outline opacity .45, filled body, nub) + `99%`. Pull-down on it (>22px drag down) opens Control Center. Cursor "grab". Hidden under the lock screen and under the CC panel.

## Dock (floating pill) — `nav#dock`
Position: absolute, centered, bottom 16. Size 292x68: padding 9x11, gap 7, radius 999, glass white@.62 blur, border rgba(27,39,51,.17). 5 buttons 48x48 circle, neumorphic, icon colour g126; border 1px rgba(27,39,51,.13). Active button: dark gradient (#3C3C3C->#1C1C1C), icon white, and a 4px white dot at bottom 5px (inactive has transparent dot). Order, icon (custom 23px, stroke 1.8, round caps), aria label, destination:
1. home "Início" -> Desktop
2. mark(bookmark outline) "Biblioteca" -> Biblioteca
3. bookOpen "Leitura" -> Reader
4. nut (hexagon with circle) "Ferramentas" -> Caixa de ferramentas
5. sliders3 "Ajustes" -> Ajustes
Dock hidden (slides down 90px + fades .22s) on Reader; visible everywhere else (also over sub-pages). Sub-pages of Tools (Arquivos, Transferência, Estatísticas, Destaques, Versão de teste 1) keep Ferramentas highlighted. Settings sub-panels keep Ajustes highlighted. Views get padding-bottom 118 so content scrolls above the dock.

## Icon set
Custom line icons, viewBox 24, stroke currentColor 1.8, round cap/join, fill none (lucide-like). Sizes: dock 23, list leading icons 20–22 (in 38–40px circle), chevrons 17, header back 19, search 19/20, filter/sort 18, toolbar 20–21, check 15–17. Names (prototype key -> nearest Lucide): home=`house`; grid=`layout-grid`(4 rounded squares); apps=`grip`(9 squares, unused); mark=`bookmark`; markFill=`bookmark` filled; profile=`user`; bookOpen=`book-open`; book=`book`; sun=`sun`; sliders=`sliders-horizontal`; sliders3=`sliders-vertical`-like 3 horizontal lines with knobs (`settings-2`/`sliders-horizontal` 3 rows); search=`search`; wifi=`wifi`; globe=`globe`; info=`info`; display=`monitor`; buttons=`smartphone`-with-side-keys; chevR=`chevron-right`; chevL=`chevron-left`; link=`link`; refresh=`refresh-cw`; rotate=`rotate-cw` + small square; clock=`clock`; sortAZ="A Z" glyph (`arrow-down-a-z` look, letters only); list=`list`; check=`check`; dict=`book-text`; folder=`folder`; transfer=`arrow-up-down` (two arrows); chart=`chart-column` (axes + 3 bars); wrench (unused); nut=hexagon with inner circle (`settings`-like/`hexagon`); shelf=`library` (unused); bluetooth=custom `bluetooth`; moon=`moon`; lock=`lock`. Paths are in the HTML `P={...}` table — copy path data from there when building bitmaps.

## Spacing scale
2, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 18, 20 (page horizontal padding = 20; landscape 26), 22, 24. Gaps: card grid 13, tool grid 11, list rows 7–8, rows in settings `.srow` padding 11 vertical, divider 1px hair.
View container: padding 14px 20px 118px; scrolls vertically (thin scrollbar).

## Components
- **Glass card** see above. **List card** (`.card-list`): padding 5px 14px, rows separated by hair.
- **Settings row** (`.srow`): flex gap 12, padding 11 0; left text (title 13.5/600 + desc 11.5/500 g107); right control: switch / select / button. Selects: pill, 12.5/500, padding 7x10, max-width 138, neumorphic.
- **Switch**: 52x30 pill, knob 24 circle (inset 3); OFF track g221 inset + white knob; ON track gradient #262626->#454545 (g38->g69), knob right (left 25). Dark theme ON = g78.
- **Segmented**: container pill g221 inset padding 3, gap 2; buttons min-h 30, radius 999, 10.5/700 g107; selected = dark gradient + white text.
- **Slider (range)**: track 10px pill g221 inset, thumb 24 circle white gradient w/ shadow; fill (moz) dark gradient. Brightness sliders show a value balloon above the thumb (white pill 11/700, 3x9 pad, little arrow), left = 12px + (100%-24px)*value.
- **Progress bar** (`.prog`): 7px high (5px in library cards / chapter rows, 6px footer, 3–4 desktop mini) pill g221 inset, fill gradient g43->g85.
- **Primary button** (`.btn.primary`): dark gradient pill, white 13/600, padding 10x18, min-h 36. **Secondary `.btn`**: neumorphic light pill. `.btn.block` full width.
- **Toast**: absolute, top 52, centered, pill g32@.92, white 12/600, padding 9x16, max-width 92% ellipsis; fade+4px slide .18s; visible 2100 ms. (A second "indicator" pill `.lightind` sits bottom 104 centered in reader, 1400 ms, used for light/font feedback.)
- **Back button** `.back-btn`: 38 circle neumorphic with chevron-left 19. Sub-head: row gap 10 margin-top 6, back button + h2 19/600.
- **Search input**: pill, inset g221, padding 10x14, 13.5px.
- **Close "✕"** buttons: 34 circle (sheet), 32 (cards), glyph "✕" 13px g107 at top 10/right 10.
- **Animations** (firmware may approximate/skip): sheets slide up .22s; toolbar translateY 16 + fade .2s; CC panel slides from top .28s; dock slide .22s; toast fade .18s; orientation change width transition .45s; **E-ink flash** on page/chapter change: full-screen black 45 ms -> white (content swapped) 45 ms -> black 35 ms -> off (emulates e-ink refresh). `prefers-reduced-motion` disables all.
- Timings: word long-press 380 ms (also `contextmenu`); desk-clock long-press 480 ms (move >12px cancels); cover long-press 550 ms (move >10px cancels, vibrate 15ms); page-edge hold 480 ms then repeat every 140 ms (±0.5 pt); toast 2100 ms; sync simulation 900 ms; transfer sim +25% every 420 ms; factory-reset confirm window 2600 ms; PIN wrong clears after 380 ms; auto time tick 30 s; retro clock ticks 1 s only while visible.
