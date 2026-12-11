#!/usr/bin/env python3
"""Contact sheet B10/B11/B12: dock, clocks, firmware menu, quick bar, text sheet -> out/b12.png (also b10.png copy)."""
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
for st in range(7):
    run(f"relogio estilo {st}", ["desktop", "--clock-style", st], f"b12_clock{st}")
run("firmware: menu", ["shell", "--page", 41], "b12_fw")
run("sobre", ["shell", "--page", 36], "b12_sobre")
run("biblioteca (dock)", ["library"], "b12_lib")
run("barra rapida", ["quickbar"], "b12_qb")
run("folha de texto", ["reader", "--sheet", 2, "--my"], "b12_sheet")
cols = 5
W, H, G = 300, 480, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L"); im.thumbnail((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b12.png")); S.save(os.path.join(OUT, "b10.png"))
print("wrote b12.png")
