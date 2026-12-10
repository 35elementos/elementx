#!/usr/bin/env python3
"""Side-by-side prototype (left) vs firmware preview (right) for the Desktop clock styles.
Writes tools/preview/out/compare_desktop.png (all styles) and compare_desktop_<n>.png."""
import os, sys
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
SPEC = os.path.join(HERE, "../../docs/design/screens")
PROTO = ["01-desktop-classico", "04-desktop-relogio-retro", "05-desktop-relogio-cartoes",
         "06-desktop-relogio-palavras", "07-desktop-relogio-minimalista", "08-desktop-relogio-arco",
         "09-desktop-relogio-tipografico"]
sel = [int(a) for a in sys.argv[1:]] or range(7)
tiles = []
for i in sel:
    a = Image.open(os.path.join(SPEC, PROTO[i] + ".png")).convert("L")
    b = Image.open(os.path.join(OUT, f"desktop_clock{i}.png")).convert("L")
    t = Image.new("L", (a.width + b.width + 10, 800), 128)
    t.paste(a, (0, 0)); t.paste(b, (a.width + 10, 0))
    t.save(os.path.join(OUT, f"compare_desktop_{i}.png"))
    tiles.append(t)
sheet = Image.new("L", (tiles[0].width * 2 + 20, 800 * ((len(tiles) + 1) // 2) + 10 * ((len(tiles) + 1) // 2)), 90)
for k, t in enumerate(tiles):
    sheet.paste(t, ((k % 2) * (t.width + 20), (k // 2) * 810))
sheet.save(os.path.join(OUT, "compare_desktop.png"))
print("wrote compare_desktop*.png")
