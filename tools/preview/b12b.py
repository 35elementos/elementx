#!/usr/bin/env python3
"""Contact sheet B12 (second pass): clocks, pressed states, library + dock, quick bar (portrait + landscape),
text sheet, search sheet -> out/b12b.png. Needs build/preview/preview."""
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
    r = subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "-o", f], capture_output=True, text=True)
    if "OVERFLOW" in r.stderr: print(label, r.stderr.strip())
    shots.append((label, f))
for st in range(7):
    run(f"relogio {st}", ["desktop", "--clock-style", st], f"b12b_clock{st}")
run("botao pressionado", ["shell", "--page", 36, "--press", 4], "b12b_pbtn")   # Sobre: preview/factory buttons
run("linha pressionada", ["shell", "--page", 41, "--press", 1], "b12b_prow")
run("dock pressionado", ["shell", "--page", 41, "--press", 103], "b12b_pdock")
run("biblioteca + dock", ["library"], "b12b_lib")
run("biblioteca busca", ["library", "--search-open"], "b12b_lib2")
run("barra rapida", ["quickbar"], "b12b_qb")
run("barra rapida paisagem", ["quickbar", "--orient", 1], "b12b_qbl")
run("folha de texto", ["reader", "--sheet", 2, "--my"], "b12b_sheet")
run("folha mais", ["reader", "--sheet", 2, "--more"], "b12b_more")
run("buscar", ["reader", "--sheet", 5], "b12b_search")
cols = 6
W, H, G = 300, 500, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L"); im.thumbnail((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b12b.png"))
print("wrote b12b.png")
