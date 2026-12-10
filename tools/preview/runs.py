#!/usr/bin/env python3
"""Print ink row-runs (y0-y1 x0-x1) of the Desktop header for prototype vs firmware, per clock style."""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out"); SPEC = os.path.join(HERE, "../../docs/design/screens")
PROTO = ["01-desktop-classico", "04-desktop-relogio-retro", "05-desktop-relogio-cartoes",
         "06-desktop-relogio-palavras", "07-desktop-relogio-minimalista", "08-desktop-relogio-arco",
         "09-desktop-relogio-tipografico"]
def runs(path, thr, y0, y1, bgdiff=False):
    im = Image.open(path).convert("L"); px = im.load()
    # prototype has a gradient bg: treat pixels much darker than a local light bg as ink
    out = []; cur = None
    for y in range(y0, y1):
        xs = [x for x in range(8, 472) if px[x, y] < thr]
        if xs:
            if cur and y - cur[1] <= 2: cur = [cur[0], y, min(cur[2], xs[0]), max(cur[3], xs[-1])]
            else:
                if cur: out.append(cur)
                cur = [y, y, xs[0], xs[-1]]
    if cur: out.append(cur)
    return out
for i in [int(a) for a in sys.argv[1:]] or range(7):
    p = runs(os.path.join(SPEC, PROTO[i] + ".png"), 205, 60, 470)
    f = runs(os.path.join(OUT, f"desktop_clock{i}.png"), 128, 60, 470)
    print(f"style {i}")
    for k in range(max(len(p), len(f))):
        print("  proto", p[k] if k < len(p) else "-", "   fw", f[k] if k < len(f) else "-")
