#!/usr/bin/env python3
"""Caixa de ferramentas + Ajustes: renders the firmware pages with the preview tool, then writes
out/compare_tools.png and out/compare_settings.png (prototype left, firmware right).
Run after the preview binary is built (see render_all.sh)."""
import os, subprocess
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../.."))
OUT, SPEC = os.path.join(HERE, "out"), os.path.join(ROOT, "docs/design/screens")
P = os.path.join(ROOT, "build/preview/preview")
SD = os.path.join(ROOT, "build/preview/fakesd")
# page ids (expages::PageId)
(TOOLS, TRANSFER, SOON_STATS, SOON_HIGH, SOON_TEST, WALLPAPERS, WP_LOCK, SET_ROOT, CONTA, CONTA_SYNC, GERAL, GERAL_LOCK, SETUP, AVANCADO,
 ADV_TIMES, ADV_STOCK, TELA, TELA_LIGHT, TELA_REFRESH, TELA_CLOCK, CENTRAL, REDE, REDE_LINK, REDE_SERV, BOTOES, BTN_SIDE, BTN_SIDE_L,
 BTN_SIDE_R, BTN_HOME, BTN_TOUCH, BTN_LIGHT, BTN_EDGE, BTN_POWER, LEITURA, LEIT_LAYOUT, LEIT_TOOLS, SOBRE, SOBRE_INFO, SOBRE_DEV,
 SOBRE_SYS, CREDITOS) = range(41)  # expages::PageId; menus never scroll, so there are no scrolled variants

def render(name, page, scroll=0, extra=()):
    out = os.path.join(OUT, name + ".png")
    subprocess.run([P, "shell", "--page", str(page), "--pscroll", str(scroll), "--time", "9:41", "--name", "Wellington",
                    "--sd", SD, *map(str, extra), "-o", out], check=True, stderr=subprocess.DEVNULL)
    return name

def sheet(pairs, fname, cols):
    tiles = []
    for a, b in pairs:
        A = Image.open(os.path.join(SPEC, a + ".png")).convert("L")
        B = Image.open(os.path.join(OUT, b + ".png")).convert("L")
        t = Image.new("L", (A.width + B.width + 10, 800), 128); t.paste(A, (0, 0)); t.paste(B, (A.width + 10, 0)); tiles.append(t)
    rows = (len(tiles) + cols - 1) // cols; w = tiles[0].width
    s = Image.new("L", (cols * w + (cols - 1) * 20, rows * 810), 90)
    for k, t in enumerate(tiles): s.paste(t, ((k % cols) * (w + 20), (k // cols) * 810))
    s.save(os.path.join(OUT, fname)); print("wrote", fname)

os.makedirs(OUT, exist_ok=True)
# The prototype comparisons of scrolling pages no longer apply (B3: menus sem rolagem); see b3_menus.py for the
# contact sheet of every changed screen.
if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    tools = [("40-ferramentas-p1", render("tools_p1", TOOLS)), ("49-transferencia-nuvem", render("tools_transfer", TRANSFER))]
    sheet(tools, "compare_tools.png", 2)
    S = [("64-ajustes-menu-principal", render("set_root", SET_ROOT)), ("65-ajustes-conta-p1", render("set_conta", CONTA)),
         ("66-ajustes-geral-p1", render("set_geral", GERAL)), ("68-ajustes-avancado-p1", render("set_avancado", AVANCADO)),
         ("67-ajustes-setup-p1", render("set_setup1", SETUP)), ("69-ajustes-tela-p1", render("set_tela1", TELA)),
         ("74-ajustes-rede-p1", render("set_rede1", REDE)), ("79-ajustes-botoes-p1", render("set_botoes1", BOTOES)),
         ("83-ajustes-leitura-p1", render("set_leitura1", LEITURA)), ("85-ajustes-sobre-p1", render("set_sobre1", SOBRE))]
    sheet(S, "compare_settings.png", 3)
