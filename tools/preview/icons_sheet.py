#!/usr/bin/env python3
"""Contact sheet of every ElementX icon (sizes 16-24) at 2x nearest -> out/icons_check.png."""
import os, re
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(HERE, "../../src/components/elementx/ExIcons.cpp")).read()
icons = {}
for m in re.finditer(r"static const uint8_t k(\w+?)(16|18|20|22|24)\[\] = \{([^}]*)\};", src):
    icons.setdefault(m.group(1), {})[int(m.group(2))] = bytes(int(b, 16) for b in m.group(3).split(","))
sizes = [16, 18, 20, 22, 24]; cell = 30; Z = 2
cols = 8; rows = (len(icons) + cols - 1) // cols
sheet = Image.new("L", (cols * len(sizes) * cell, rows * cell), 255)
for i, (n, d) in enumerate(icons.items()):
    cx, cy = (i % cols) * len(sizes) * cell, (i // cols) * cell
    for k, s in enumerate(sizes):
        stride = (s + 7) // 8; im = Image.new("L", (s, s), 255); px = im.load()
        for y in range(s):
            for x in range(s):
                if d[s] [y * stride + x // 8] >> (7 - x % 8) & 1: px[x, y] = 0
        sheet.paste(im, (cx + k * cell + (cell - s) // 2, cy + (cell - s) // 2))
sheet = sheet.resize((sheet.width * Z, sheet.height * Z), Image.NEAREST)
sheet.save(os.path.join(HERE, "out/icons_check.png")); print(sheet.size)
