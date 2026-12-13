#!/usr/bin/env python3
"""Prepare images for the ElementX wallpaper store (Papéis de parede › Loja).

Usage:
    python3 tools/wallpapers/add_wallpapers.py <images folder> <site folder> [--replace] [--remove-sources]

<site folder> is a checkout of the gh-pages branch. For every image (JPG, PNG, WEBP, or HEIC when pillow-heif is
installed) in <images folder> this writes:
    wallpapers/full/<id>.bmp    480x800, 8-bit grayscale, what the sleep / lock screen shows
    wallpapers/thumb/<id>.bmp   136x226, 8-bit grayscale, the store's grid thumbnail
    wallpapers/preview/<id>.jpg 600x1000 grayscale JPEG for the website gallery
The only changes made to a photo are: centred crop to the screen's 3:5 shape, resize (Lanczos) and conversion to
grayscale. No contrast, sharpening or dithering here (owner's decision): the device turns the 256 grays into what the
panel shows at display time, with error diffusion, so tonal transitions stay soft.
and adds "<id>\t<title>" to wallpapers/catalog.txt. The title comes from the file name ("Noite_dourada.jpg" ->
"Noite dourada"); the id is the title in lower case without accents. Existing ids are kept unless --replace.
The device reads the catalogue from
    https://raw.githubusercontent.com/35elementos/elementx/gh-pages/wallpapers/catalog.txt
so committing and pushing the gh-pages branch publishes the images; no firmware update is needed.
--remove-sources deletes each source image once it is in the store (used by the gh-pages workflow that converts photos
uploaded to wallpapers/enviar); an image that cannot be read is reported and left in place.
"""
import pathlib
import re
import struct
import sys
import unicodedata

from PIL import Image, ImageOps

FULL = (480, 800)
THUMB = (136, 226)
PREVIEW = (600, 1000)
EXTS = {".jpg", ".jpeg", ".png", ".webp"}
try:  # iPhone photos
    import pillow_heif
    pillow_heif.register_heif_opener()
    EXTS |= {".heic", ".heif"}
except ImportError:
    pass


def slug(title: str) -> str:
    s = unicodedata.normalize("NFD", title).encode("ascii", "ignore").decode().lower()
    s = re.sub(r"[^a-z0-9]+", "-", s).strip("-")
    return s[:40] or "imagem"


def cover(img: Image.Image, size) -> Image.Image:
    """Scale to fill `size` and crop the overflow around the centre."""
    return ImageOps.fit(img, size, Image.LANCZOS, centering=(0.5, 0.5))


def write_bmp8(img: Image.Image, path: pathlib.Path) -> None:
    """8-bit top-down BMP with a 256-gray palette (pixel value == gray level)."""
    g = img.convert("L")
    w, h = g.size
    row = (w + 3) & ~3
    raw = g.tobytes()
    data = b"".join(raw[y * w:(y + 1) * w] + b"\0" * (row - w) for y in range(h))
    off = 14 + 40 + 256 * 4
    hdr = b"BM" + struct.pack("<IHHI", off + len(data), 0, 0, off)
    info = struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 8, 0, len(data), 2835, 2835, 256, 256)
    pal = b"".join(struct.pack("<BBBB", v, v, v, 0) for v in range(256))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(hdr + info + pal + data)


def read_catalog(path: pathlib.Path):
    items = []
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            if line and not line.startswith("#") and "\t" in line:
                i, t = line.split("\t", 1)
                items.append((i, t))
    return items


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    replace = "--replace" in sys.argv
    remove_sources = "--remove-sources" in sys.argv
    if len(args) != 2:
        print(__doc__)
        return 2
    src, site = pathlib.Path(args[0]), pathlib.Path(args[1])
    out = site / "wallpapers"
    catalog = read_catalog(out / "catalog.txt")
    known = {i for i, _ in catalog}
    added = failed = 0
    for f in sorted((p for p in src.iterdir() if p.suffix.lower() in EXTS), key=lambda p: slug(p.stem)):
        title = re.sub(r"[_]+", " ", f.stem).strip()
        wid = slug(title)
        if wid in known and not replace:
            print(f"skip  {f.name} (id {wid} already in the catalogue)")
            continue
        try:
            with Image.open(f) as im:
                im = ImageOps.exif_transpose(im).convert("RGB")
                full, thumb, preview = cover(im, FULL), cover(im, THUMB), cover(im, PREVIEW).convert("L")
        except Exception as e:  # damaged or unsupported file: keep going with the others
            print(f"error {f.name}: {e}")
            failed += 1
            continue
        write_bmp8(full, out / "full" / f"{wid}.bmp")
        write_bmp8(thumb, out / "thumb" / f"{wid}.bmp")
        prev = out / "preview" / f"{wid}.jpg"
        prev.parent.mkdir(parents=True, exist_ok=True)
        preview.save(prev, quality=92, optimize=True)
        if wid not in known:
            catalog.append((wid, title))
            known.add(wid)
        added += 1
        print(f"ok    {f.name} -> {wid}")
        if remove_sources:
            f.unlink()
    out.mkdir(parents=True, exist_ok=True)
    lines = ["# ElementX wallpaper store: <id><TAB><title> (generated by tools/wallpapers/add_wallpapers.py)"]
    lines += [f"{i}\t{t}" for i, t in catalog]
    (out / "catalog.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{added} image(s) written, {failed} failed, {len(catalog)} in the catalogue")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
