#!/usr/bin/env python3
"""Generate typographic placeholder cover BMPs for the preview's fake SD card."""
import sys, os
from PIL import Image, ImageDraw, ImageFont

out = sys.argv[1]
os.makedirs(os.path.join(out, "covers"), exist_ok=True)
covers = {
    "dom_casmurro": ("Dom\nCasmurro", "Machado de Assis", 235),
    "memorias_postumas": ("Memórias\nPóstumas de\nBrás Cubas", "Machado de Assis", 70),
    "o_cortico": ("O Cortiço", "Aluísio Azevedo", 160),
    "grande_sertao": ("Grande\nSertão:\nVeredas", "Guimarães Rosa", 110),
}
def font(sz, bold=False):
    for p in ("/usr/share/fonts/truetype/dejavu/DejaVuSerif%s.ttf" % ("-Bold" if bold else ""),
              "/usr/share/fonts/truetype/liberation/LiberationSerif-%s.ttf" % ("Bold" if bold else "Regular")):
        if os.path.exists(p):
            return ImageFont.truetype(p, sz)
    return ImageFont.load_default()
for name, (title, author, bg) in covers.items():
    w, h = 270, 400
    im = Image.new("L", (w, h), bg)
    d = ImageDraw.Draw(im)
    fg = 255 if bg < 128 else 20
    d.rectangle([12, 12, w - 13, h - 13], outline=fg, width=3)
    d.multiline_text((w // 2, 140), title, font=font(22, True), fill=fg, anchor="mm", align="center")
    d.text((w // 2, h - 50), author, font=font(16), fill=fg, anchor="mm")
    im.convert("RGB").save(os.path.join(out, "covers", name + ".bmp"))
