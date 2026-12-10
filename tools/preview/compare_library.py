#!/usr/bin/env python3
"""Prototype (left) vs firmware preview (right) for the Biblioteca states -> out/compare_library.png.
Run after render_library_states (see render_all.sh)."""
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT, SPEC = os.path.join(HERE, "out"), os.path.join(HERE, "../../docs/design/screens")
PAIRS = [("29-biblioteca-todos-recentes", "library"), ("35-biblioteca-filtro-colecoes", "library_colecoes"),
         ("34-biblioteca-filtro-lendo", "library_lendo"), ("36-biblioteca-ordem-titulo", "library_titulo"),
         ("37-biblioteca-ordem-autor", "library_autor"), ("31-biblioteca-busca-aberta", "library_busca"),
         ("32-biblioteca-busca-machado", "library_busca_machado"), ("244-biblioteca-filtro-lendo-vazio", "library_lendo_vazio"),
         ("243-biblioteca-6-livros-p3", "library_p3")]
tiles = []
for a, b in PAIRS:
    A = Image.open(os.path.join(SPEC, a + ".png")).convert("L")
    B = Image.open(os.path.join(OUT, b + ".png")).convert("L")
    t = Image.new("L", (A.width + B.width + 10, 800), 128); t.paste(A, (0, 0)); t.paste(B, (A.width + 10, 0)); tiles.append(t)
cols = 3; rows = (len(tiles) + cols - 1) // cols; w = tiles[0].width
sheet = Image.new("L", (cols * w + (cols - 1) * 20, rows * 810), 90)
for k, t in enumerate(tiles): sheet.paste(t, ((k % cols) * (w + 20), (k // cols) * 810))
sheet.save(os.path.join(OUT, "compare_library.png")); print("wrote compare_library.png")
