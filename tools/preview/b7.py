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
run("texto retrato", ["reader", "--sheet", 2], "b7_p")
run("texto paisagem 90", ["reader", "--sheet", 2, *L], "b7_l1")
run("texto paisagem 270", ["reader", "--sheet", 2, "--orient", 3, "--font", 2, "--focus", 6], "b7_l3")
run("texto 9 fontes", ["reader", "--sheet", 2, "--nfonts", 9, *L], "b7_l9")
run("texto EN", ["reader", "--sheet", 2, "--lang", "en", *L], "b7_len")
run("barra paisagem", ["reader-menu", *L], "b7_menu")
run("dicionario", ["dict", *L], "b7_dict")
run("selecao palavra", ["selcard", "--sel", 1, *L], "b7_sel1")
run("selecao trecho", ["selcard", "--sel", 2, *L], "b7_sel2")
run("brilho (pilula)", ["reader", "--indicator", *L], "b7_ind")
W, H, G = 400, 240, 6
cols = 3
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
