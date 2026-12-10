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

# Lock-screen wallpaper album (Ferramentas > Papeis de parede): BMP samples in /wallpaper.
os.makedirs(os.path.join(out, "wallpaper"), exist_ok=True)
def wp(name, kind):
    w, h = 480, 800
    im = Image.new("L", (w, h), 235)
    d = ImageDraw.Draw(im)
    if kind == "mont":
        d.ellipse([300, 150, 380, 230], fill=205)
        for i, g in enumerate((162, 119, 78)):
            y = 420 + i * 110
            d.polygon([(0, 800), (0, y), (120 + i * 40, y - 150), (260, y - 20), (400 - i * 30, y - 190), (480, y), (480, 800)], fill=g)
    elif kind == "ondas":
        for r in range(310, 30, -40):
            d.ellipse([240 - r, 400 - r, 240 + r, 400 + r], outline=150 if r % 80 else 170, width=3)
        d.ellipse([228, 388, 252, 412], fill=78)
    else:
        d.line([(110, 110), (370, 690)], fill=78, width=26)
        d.line([(370, 110), (110, 690)], fill=150, width=26)
        d.rounded_rectangle([40, 40, 440, 760], 36, outline=150, width=4)
    im.convert("RGB").save(os.path.join(out, "wallpaper", name + ".bmp"))
wp("Montanhas ao amanhecer", "mont"); wp("Ondas concentricas", "ondas"); wp("Geometria ElementX", "geo")

# Built-in wallpapers are cached on the device as BMPs (/.crosspoint/wpd_N.bmp); the host tool has no PNG decoder.
os.makedirs(os.path.join(out, ".crosspoint"), exist_ok=True)
import glob
rootdir = os.path.abspath(os.path.join(os.path.dirname(__file__), "../.."))
for i, f in enumerate(sorted(glob.glob(os.path.join(rootdir, "assets/wallpapers/*.png")))):
    Image.open(f).convert("L").save(os.path.join(out, ".crosspoint", "wpd_%d.bmp" % i))
with open(os.path.join(out, ".crosspoint", "wallpapers.txt"), "w") as fh:
    for n in ("Montanhas ao amanhecer", "Ondas concentricas", "Geometria ElementX"):
        fh.write("/wallpaper/%s.bmp\n" % n)
