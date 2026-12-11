#!/usr/bin/env python3
"""Contact sheet of B7 (landscape reader overlays + enlarged portrait text sheet): out/b7.png. Needs build/preview/preview."""
import os, subprocess
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../.."))
OUT = os.path.join(HERE, "out")
P = os.path.join(ROOT, "build/preview/preview")
SD = os.path.join(ROOT, "build/preview/fakesd")
shots = []
def run(label, args, name):
    f = os.path.join(OUT, name + ".png")
    subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "-o", f], capture_output=True, text=True)
    shots.append((label, f))
L = ["--orient", 1]
run("B8 retrato: principal", ["reader", "--sheet", 2, "--my"], "b8_p")
run("B8 retrato: Mais", ["reader", "--sheet", 2, "--more", "--my"], "b8_pm")
run("B8 paisagem: principal", ["reader", "--sheet", 2, "--my", *L], "b8_l")
run("B8 paisagem: Mais", ["reader", "--sheet", 2, "--more", "--my", *L], "b8_lm")
run("B8 sem preset ativo (270)", ["reader", "--sheet", 2, "--preset", -1, "--orient", 3], "b8_l3")
run("B8 Meu estilo ativo", ["reader", "--sheet", 2, "--preset", 4, "--my"], "b8_p4")
run("9 fontes paisagem", ["reader", "--sheet", 2, "--nfonts", 9, *L], "b7_l9")
run("EN paisagem", ["reader", "--sheet", 2, "--lang", "en", *L], "b7_len")
run("barra paisagem", ["reader-menu", *L], "b7_menu")
run("dicionario", ["dict", *L], "b7_dict")
run("selecao palavra", ["selcard", "--sel", 1, *L], "b7_sel1")
run("selecao trecho", ["selcard", "--sel", 2, *L], "b7_sel2")
run("brilho (pilula)", ["reader", "--indicator", *L], "b7_ind")
W, H, G = 400, 240, 6
cols = 4
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L")
    if im.height > im.width:  # portrait: scale to the cell height
        im = im.resize((int(H * im.width / im.height), H), Image.LANCZOS)
    else:
        im = im.resize((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b7.png"))
print("wrote", os.path.join(OUT, "b7.png"))
