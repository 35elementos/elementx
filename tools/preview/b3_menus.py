#!/usr/bin/env python3
"""Contact sheet of every B3 (menus sem rolagem) screen, pt: out/b3_menus.png. Needs build/preview/preview."""
import os, subprocess
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../.."))
OUT = os.path.join(HERE, "out")
P = os.path.join(ROOT, "build/preview/preview")
SD = os.path.join(ROOT, "build/preview/fakesd")
N = ["TOOLS","TRANSFER","SOON_STATS","HIGHLIGHTS","SOON_TEST","WALLPAPERS","WP_LOCK","SET_ROOT","CONTA","CONTA_SYNC","GERAL","GERAL_LOCK","SETUP",
     "AVANCADO","ADV_TIMES","ADV_STOCK","TELA","TELA_LIGHT","TELA_REFRESH","TELA_CLOCK","CENTRAL","REDE","REDE_LINK","REDE_SERV","BOTOES","BTN_SIDE",
     "BTN_SIDE_L","BTN_SIDE_R","BTN_HOME","BTN_TOUCH","BTN_LIGHT","BTN_EDGE","BTN_POWER","LEITURA","LEIT_LAYOUT","LEIT_TOOLS","SOBRE","SOBRE_INFO",
     "SOBRE_DEV","SOBRE_SYS","CREDITOS"]
ID = {n: i for i, n in enumerate(N)}
shots = []
def run(label, args):
    f = os.path.join(OUT, "b3_%02d.png" % len(shots))
    r = subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "--name", "Wellington", "-o", f], capture_output=True, text=True)
    if "OVERFLOW" in r.stderr: print(label, r.stderr.strip())
    shots.append((label, f))
def page(n, *extra): run(n.lower(), ["shell", "--page", ID[n], *extra])
for n in ["TOOLS","WALLPAPERS"]: page(n)
page("WALLPAPERS", "--wpmode", 1)
for n in N[6:]:
    if n in ("SETUP",):
        for st in range(3): page(n, "--step", st)
    else: page(n)
page("BTN_HOME", "--popup", 1)
run("library", ["library"])
run("capitulos", ["reader", "--sheet", 4, "--chap", 8])
run("buscar", ["reader", "--sheet", 5, "--rdquery", 1])
cols = 10
W, H, G = 240, 400, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L").resize((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b3_menus.png")); print("wrote b3_menus.png", len(shots), "screens")
