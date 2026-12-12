#!/usr/bin/env python3
"""Contact sheet of the B6 screens (Destaques list, export confirmation, selection card, highlighted page,
vocabulary with accents, Ferramentas de leitura): out/b6.png. Needs build/preview/preview."""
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
    r = subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "--name", "Wellington", "-o", f], capture_output=True, text=True)
    if "OVERFLOW" in r.stderr: print(label, r.stderr.strip())
    shots.append((label, f))

run("exportar: confirmacao", ["highlights", "--hbook", "--hnotice"], "b6_notice")
run("exportar: confirmacao EN", ["highlights", "--hbook", "--hnotice", "--lang", "en"], "b6_notice_en")
run("selecao: palavra", ["selcard", "--sel", 1], "b6_sel1")
run("selecao: trecho (sem Marcador)", ["selcard", "--sel", 2], "b6_sel2")
run("selecao: trecho EN", ["selcard", "--sel", 2, "--lang", "en"], "b6_sel2en")
run("pagina destacada (sublinhado)", ["reader", "--hl"], "b6_hl")
cols = 6
W, H, G = 240, 400, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L").resize((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b6.png"))
print("wrote", os.path.join(OUT, "b6.png"))
