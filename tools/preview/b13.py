#!/usr/bin/env python3
"""Contact sheet B13/B14: cleaned Ajustes tree, boot, Bluetooth (PT), an ElementX screen in EN, Luz noturna ->
out/b13.png. Needs build/preview/preview."""
import os, re, subprocess
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "../.."))
OUT = os.path.join(HERE, "out")
P = os.path.join(ROOT, "build/preview/preview")
SD = os.path.join(ROOT, "build/preview/fakesd")
hdr = open(os.path.join(ROOT, "src/activities/elementx/ExPages.h")).read()
body = hdr[hdr.index("enum PageId"):hdr.index("};")]
ids = {m: i for i, m in enumerate(re.findall(r"\b(P_[A-Z0-9_]+)\b", body.split("{", 1)[1]))}
shots = []
def run(label, args):
    f = os.path.join(OUT, "b13_%02d.png" % len(shots))
    r = subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "--name", "Wellington", "-o", f], capture_output=True, text=True)
    if r.returncode or "OVERFLOW" in r.stderr: print(label, r.stderr.strip())
    shots.append((label, f))
def page(label, n, *extra): run(label, ["shell", "--page", ids[n], *extra])
page("Ajustes", "P_SET_ROOT"); page("Rede", "P_REDE"); page("Tela", "P_TELA"); page("Geral", "P_GERAL")
page("Sobre", "P_SOBRE"); page("Atualizar firmware", "P_FIRMWARE")
run("Boot", ["boot"]); run("Bluetooth PT", ["ble"])
page("Tela EN", "P_TELA", "--lang", "en"); page("Rede EN", "P_REDE", "--lang", "en")
page("Luz noturna", "P_TELA_NIGHT"); page("Luz noturna EN", "P_TELA_NIGHT", "--lang", "en")
run("Bluetooth EN", ["ble", "--lang", "en"])
cols = 7
W, H, G = 240, 400, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L").resize((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b13.png")); print("wrote b13.png", len(shots), "screens")
