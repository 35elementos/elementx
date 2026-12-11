#!/usr/bin/env python3
"""Contact sheet of B9: text sheet, quick bar, dictionary card, passage card, bookmark ribbon -> out/b9.png. Needs build/preview/preview."""
import os, re, subprocess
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
    shots.append((label, f))
    return r.stderr
def dict_card(label, name, *extra, orient=0):
    o = ["--orient", orient] if orient else []
    err = run(label, ["dict", *extra, *o], name + "_card")
    m = re.search(r"CARDBOX (\d+) (\d+) (\d+) (\d+)", err)
    x, y, w, h = map(int, m.groups())
    page = os.path.join(OUT, name + "_page.png")
    subprocess.run([P, "reader", *map(str, o), "--sd", SD, "--time", "9:41", "-o", page], capture_output=True)
    base = Image.open(page).convert("L")
    card = Image.open(os.path.join(OUT, name + "_card.png")).convert("L")
    box = (x - 2, y - 2, x + w + 6, y + h + 8)
    base.paste(card.crop(box), box[:2])
    f = os.path.join(OUT, name + ".png"); base.save(f); shots[-1] = (label, f)
L = ["--orient", 1]
run("texto: retrato", ["reader", "--sheet", 2, "--my"], "b9_sheet_p")
run("texto: Mais (sem girar)", ["reader", "--sheet", 2, "--more", "--my"], "b9_sheet_pm")
run("texto: Grande 192%", ["reader", "--sheet", 2, "--preset", 2], "b9_sheet_p2")
run("texto: paisagem", ["reader", "--sheet", 2, "--my", *L], "b9_sheet_l")
run("texto: paisagem Mais", ["reader", "--sheet", 2, "--more", *L], "b9_sheet_lm")
if os.path.exists(os.path.join(ROOT, "build/preview/preview")):
    run("barra rapida: retrato", ["quickbar"], "b9_qb_p")
    run("barra rapida: paisagem", ["quickbar", *L], "b9_qb_l")
dict_card("dicionario curto", "b9_dict_short")
dict_card("dicionario medio", "b9_dict_med", "--dword", 560)
dict_card("dicionario longo (paginas)", "b9_dict_long", "--dlong", "--dword", 330)
dict_card("sem definicao", "b9_dict_nf", "--dnf")
dict_card("dicionario paisagem", "b9_dict_land", "--dlong", orient=1)
run("trecho: icones", ["selcard", "--sel", 2], "b9_sel2")
run("marcador (fitinha)", ["reader", "--bookmark"], "b9_ribbon")
cols = 5
W, H, G = 300, 480, 6
shots = [s for s in shots if os.path.exists(s[1])]
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L"); im.thumbnail((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b9.png"))
print("wrote", os.path.join(OUT, "b9.png"))
