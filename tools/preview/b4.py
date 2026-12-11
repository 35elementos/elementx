#!/usr/bin/env python3
"""Contact sheet of the B4 screens (library 2x2, dictionary card, vocabulary, hub): out/b4.png. Needs build/preview/preview."""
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
    r = subprocess.run([P, *map(str, args), "--sd", SD, "--time", "9:41", "--name", "Wellington", "-o", f], capture_output=True, text=True)
    if "OVERFLOW" in r.stderr: print(label, r.stderr.strip())
    shots.append((label, f))
    return r.stderr

def dict_card(label, name, *extra):
    err = run(label + " (cartao)", ["dict", *extra], name + "_card")
    m = re.search(r"CARDBOX (\d+) (\d+) (\d+) (\d+)", err)
    x, y, w, h = map(int, m.groups())
    page = os.path.join(OUT, name + "_page.png")
    subprocess.run([P, "reader", "--sd", SD, "--time", "9:41", "--name", "Wellington", "-o", page], capture_output=True)
    base = Image.open(page).convert("L")
    card = Image.open(os.path.join(OUT, name + "_card.png")).convert("L")
    box = (x - 2, y - 2, x + w + 6, y + h + 8)
    base.paste(card.crop(box), box[:2])
    f = os.path.join(OUT, name + ".png")
    base.save(f)
    shots[-1] = (label, f)

run("biblioteca 2x2 p1", ["library"], "b4_lib1")
run("biblioteca 2x2 p2", ["library", "--anchor", 1], "b4_lib2")
run("biblioteca busca", ["library", "--search-open"], "b4_lib_busca")
run("colecoes", ["library", "--filter", 2], "b4_lib_col")
dict_card("dicionario curto", "b4_dict_short")
dict_card("dicionario longo p1", "b4_dict_long", "--dlong")
dict_card("dicionario longo p2", "b4_dict_long2", "--dlong", "--dpage", 1)
run("vocabulario p1", ["vocab"], "b4_vocab1")
run("vocabulario p2", ["vocab", "--vpage", 1], "b4_vocab2")
run("vocabulario foco", ["vocab", "--vsel", 1], "b4_vocab_sel")
run("vocabulario vazio", ["vocab", "--vcount", 0], "b4_vocab_empty")
run("hub destaques", ["shell", "--page", 3], "b4_hub")
run("ferramentas leitura", ["shell", "--page", 35], "b4_leit")
cols = 7
W, H, G = 240, 400, 6
rows = (len(shots) + cols - 1) // cols
S = Image.new("L", (cols * (W + G), rows * (H + 16 + G)), 150)
d = ImageDraw.Draw(S)
for k, (label, f) in enumerate(shots):
    im = Image.open(f).convert("L").resize((W, H), Image.LANCZOS)
    x, y = (k % cols) * (W + G), (k // cols) * (H + 16 + G)
    S.paste(im, (x, y + 16)); d.text((x + 3, y + 2), label, fill=0)
S.save(os.path.join(OUT, "b4.png"))
print("wrote", os.path.join(OUT, "b4.png"))
