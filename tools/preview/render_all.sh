#!/usr/bin/env bash
# Build the host preview tool and render every supported screen into tools/preview/out/.
# Usage: tools/preview/render_all.sh [extra preview args, e.g. --lang en]
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
BUILD="$ROOT/build/preview"
OUT="$HERE/out"
SD="$BUILD/fakesd"

# freeink-sdk is a git submodule (headers + UI toolkit); fetch it if the checkout lacks it.
[ -f "$ROOT/freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp" ] || git -C "$ROOT" submodule update --init --recursive

cmake -S "$HERE" -B "$BUILD" >/dev/null
cmake --build "$BUILD" -j"$(nproc)" 2>&1 | grep -E "error|Error" || true

rm -rf "$SD" && mkdir -p "$SD" "$OUT"
python3 "$HERE/gen_fake_sd.py" "$SD"

P="$BUILD/preview"
for style in 0 1 2 3 4 5 6; do
  "$P" desktop --clock-style "$style" --time 9:41 --name Wellington --sd "$SD" "$@" -o "$OUT/desktop_clock$style.png"
done
cp "$OUT/desktop_clock0.png" "$OUT/desktop.png"
for screen in $("$P" 2>&1 | sed -n "s/^screens://p" || true); do
  [ "$screen" = desktop ] && continue
  "$P" "$screen" --sd "$SD" "$@" -o "$OUT/$screen.png" || echo "WARN: $screen failed" >&2
done
L="$P library --time 9:41 --name Wellington --sd $SD"
$L "$@" -o "$OUT/library.png"
$L --filter 2 "$@" -o "$OUT/library_colecoes.png"
$L --filter 1 "$@" -o "$OUT/library_lendo.png"
$L --sort 1 "$@" -o "$OUT/library_titulo.png"
$L --sort 2 "$@" -o "$OUT/library_autor.png"
$L --search-open "$@" -o "$OUT/library_busca.png"
$L --search-open --query machado "$@" -o "$OUT/library_busca_machado.png"
$L --filter 1 --query zzz "$@" -o "$OUT/library_lendo_vazio.png"
$L --anchor 2 "$@" -o "$OUT/library_p3.png"
python3 "$HERE/compare_reader.py" >/dev/null
python3 "$HERE/compare_shell.py" >/dev/null
echo "Rendered into $OUT"
