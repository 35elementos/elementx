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
TOOLS, TRANSFER, SOON_STATS, SOON_HIGH, SOON_CALC, SOON_TEST, WALLPAPERS, SET_ROOT, CONTA, GERAL, SETUP, AVANCADO, TELA, CENTRAL, REDE, BOTOES, LEITURA, SOBRE, CREDITOS = range(19)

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
for nm, pg, sc, ex in (("wp_padrao", WALLPAPERS, 0, []), ("wp_padrao_p2", WALLPAPERS, 9999, []), ("wp_pers", WALLPAPERS, 0, ["--wpmode", 1]),
                       ("wp_pers_remover", WALLPAPERS, 0, ["--wpmode", 1, "--wpremove"]), ("wp_pers_p2", WALLPAPERS, 9999, ["--wpmode", 1])):
    render(nm, pg, sc, ex)
def sleepshot(name, mode, idx):
    out = os.path.join(OUT, name + ".png")
    subprocess.run([P, "sleep", "--sd", SD, "--wpmode", str(mode), "--wpindex", str(idx), "-o", out], check=True, stderr=subprocess.DEVNULL)
    return name
sl = [sleepshot("wp_sleep%d" % i, 0, i) for i in range(4)]
names = ["wp_padrao", "wp_padrao_p2", "wp_pers", "wp_pers_remover", "wp_pers_p2"] + sl
ims = [Image.open(os.path.join(OUT, n + ".png")).convert("L") for n in names]
sheet_w = len(ims[:5]) * 490
W = Image.new("L", (5 * 490, 2 * 810), 90)
for k, im in enumerate(ims): W.paste(im, ((k % 5) * 490, (k // 5) * 810))
W.save(os.path.join(OUT, "wallpapers.png")); print("wrote wallpapers.png")
tools = [("40-ferramentas-p1", render("tools_p1", TOOLS)), ("41-ferramentas-p2", render("tools_p2", TOOLS, 9999)),
         ("49-transferencia-nuvem", render("tools_transfer", TRANSFER)), ("52-transferencia-usb-desligado", render("tools_usb", TRANSFER, 0, ["--tab", 1]))]
sheet(tools, "compare_tools.png", 2)
S = [("64-ajustes-menu-principal", render("set_root", SET_ROOT)), ("65-ajustes-conta-p1", render("set_conta", CONTA)),
     ("66-ajustes-geral-p1", render("set_geral", GERAL)), ("68-ajustes-avancado-p1", render("set_avancado", AVANCADO)),
     ("67-ajustes-setup-p1", render("set_setup1", SETUP)), ("89-ajustes-setup-passo2-luz", render("set_setup2", SETUP, 0, ["--step", 1])),
     ("90-ajustes-setup-passo3-gestos", render("set_setup3", SETUP, 0, ["--step", 2])),
     ("69-ajustes-tela-p1", render("set_tela1", TELA)), ("70-ajustes-tela-p2", render("set_tela2", TELA, 440)),
     ("71-ajustes-tela-p3", render("set_tela3", TELA, 880)),
     ("73-ajustes-cccfg-p1", render("set_central", CENTRAL)),
     ("74-ajustes-rede-p1", render("set_rede1", REDE)), ("75-ajustes-rede-p2", render("set_rede2", REDE, 440)),
     ("79-ajustes-botoes-p1", render("set_botoes1", BOTOES)), ("80-ajustes-botoes-p2", render("set_botoes2", BOTOES, 440)),
     ("81-ajustes-botoes-p3", render("set_botoes3", BOTOES, 880)), ("82-ajustes-botoes-p4", render("set_botoes4", BOTOES, 1320)),
     ("83-ajustes-leitura-p1", render("set_leitura1", LEITURA)), ("84-ajustes-leitura-p2", render("set_leitura2", LEITURA, 440)),
     ("85-ajustes-sobre-p1", render("set_sobre1", SOBRE)), ("86-ajustes-sobre-p2", render("set_sobre2", SOBRE, 440)),
     ("87-ajustes-creditos-p1", render("set_creditos", CREDITOS))]
sheet(S, "compare_settings.png", 3)
