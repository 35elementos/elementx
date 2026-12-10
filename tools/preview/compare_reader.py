#!/usr/bin/env python3
"""Reader comparison sheet: prototype screenshot (left) vs firmware preview (right) per state -> out/compare_reader.png."""
import os, subprocess
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "../..")
OUT = os.path.join(HERE, "out"); SPEC = os.path.join(ROOT, "docs/design/screens")
PV = os.path.join(ROOT, "build/preview/preview"); SD = os.path.join(ROOT, "build/preview/fakesd")
STATES = [  # (prototype png, preview args, out name)
    ("106-leitura-pagina-capI-p1", [], "reader_page"),
    ("107-leitura-toolbar-aberta", ["--sheet", "1"], "reader_menu"),
    ("128-leitura-folha-texto-p1", ["--sheet", "2"], "reader_text"),  # Fonte sheet was redesigned (docs/design/DECISIONS.md): prototype differs
    ("128-leitura-folha-texto-p1", ["--sheet", "2", "--nfonts", "9", "--font", "7", "--focus", "3"], "reader_text_paged"),
    ("108-leitura-toolbar-luz-folha", ["--sheet", "3"], "reader_light"),
    ("121-leitura-capitulos-folha", ["--sheet", "4"], "reader_chapters"),
    ("119-leitura-buscar-com-ocorrencias-capXIII", ["--sheet", "5", "--rdquery", "1"], "reader_search"),
    ("127-leitura-marcador-fitinha-canto", ["--bookmark"], "reader_bookmark"),
]
tiles = []
for proto, args, name in STATES:
    out = os.path.join(OUT, name + ".png")
    subprocess.run([PV, "reader", "--time", "9:41", "--lang", "pt", "--sd", SD] + args + ["-o", out], check=True, stderr=subprocess.DEVNULL)
    a = Image.open(os.path.join(SPEC, proto + ".png")).convert("L").resize((480, 800)); b = Image.open(out).convert("L")
    t = Image.new("L", (970, 800), 128); t.paste(a, (0, 0)); t.paste(b, (490, 0)); tiles.append(t)
cols = 2; rows = (len(tiles) + 1) // 2
sheet = Image.new("L", (cols * 980, rows * 810), 90)
for i, t in enumerate(tiles): sheet.paste(t, ((i % cols) * 980, (i // cols) * 810))
sheet.save(os.path.join(OUT, "compare_reader.png")); print(sheet.size)

# Fonte sheet: previous firmware (git HEAD of the batch before the redesign, kept as out/fonte_sheet_old.png) vs now.
old = os.path.join(OUT, "fonte_sheet_old.png")
if os.path.exists(old):
    a = Image.open(old).convert("L"); b = Image.open(os.path.join(OUT, "reader_text.png")).convert("L")
    c = Image.open(os.path.join(OUT, "reader_text_paged.png")).convert("L")
    t = Image.new("L", (480 * 3 + 40, 800), 128)
    for i, im in enumerate((a, b, c)): t.paste(im, (i * 500, 0))
    t.save(os.path.join(OUT, "fonte_sheet_new.png")); print("fonte_sheet_new", t.size)
