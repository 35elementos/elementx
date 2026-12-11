#!/bin/bash
# ElementX UI fonts: Montserrat (OFL) at exact pixel sizes, 1-bit, limited glyph sets.
# Usage: scripts/convert-elementx-fonts.sh  (needs freetype-py, fonttools in the python used)
set -e
cd "$(dirname "$0")"
PY=${PYTHON:-python3}
MS=../builtinFonts/source/Montserrat
OUT=../builtinFonts

TEXT=(--only-intervals
  --additional-intervals 0x0020,0x007E --additional-intervals 0x00A0,0x00FF
  --additional-intervals 0x2013,0x2014 --additional-intervals 0x2018,0x2019
  --additional-intervals 0x201C,0x201D --additional-intervals 0x2022,0x2022
  --additional-intervals 0x2026,0x2026)
DIGITS=(--only-intervals --additional-intervals 0x0030,0x003A)

gen() { # name px ttf kind
  local kind=$4; local -n arr=$kind
  $PY fontconvert.py "$1" "$2" --px "$2" "$3" "${arr[@]}" > "$OUT/$1.h"
  echo "Generated $OUT/$1.h"
}

gen exm_14_semi    14 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_17_semi    17 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_20_semi    20 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_28_semi    28 $MS/Montserrat-SemiBold.ttf TEXT
# Clock faces (digits + colon only)
gen exm_clock_80_light   80  $MS/Montserrat-Light.ttf DIGITS
gen exm_clock_112_light  112 $MS/Montserrat-Light.ttf DIGITS
gen exm_clock_112_xbold  112 $MS/Montserrat-ExtraBold.ttf DIGITS
gen exm_typo_148_light   148 $MS/Montserrat-Light.ttf DIGITS
