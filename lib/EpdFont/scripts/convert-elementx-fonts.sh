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
# Lowercase words only (spelled-out clock): letters with Portuguese accents, space, - ' .
WORDS=(--only-intervals
  --additional-intervals 0x0020,0x0020 --additional-intervals 0x0027,0x0027
  --additional-intervals 0x002D,0x002D --additional-intervals 0x0061,0x007A
  --additional-intervals 0x00E0,0x00FF)
DIGITS=(--only-intervals --additional-intervals 0x0030,0x003A)
COLON=(--only-intervals --additional-intervals 0x003A,0x003A)

gen() { # name px ttf kind
  local kind=$4; local -n arr=$kind
  $PY fontconvert.py "$1" "$2" --px "$2" "$3" "${arr[@]}" > "$OUT/$1.h"
  echo "Generated $OUT/$1.h"
}

gen exm_10_xbold   10 $MS/Montserrat-ExtraBold.ttf TEXT
gen exm_11_bold    11 $MS/Montserrat-Bold.ttf TEXT
gen exm_12_medium  12 $MS/Montserrat-Medium.ttf TEXT
gen exm_13_semi    13 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_13_medium  13 $MS/Montserrat-Medium.ttf TEXT
gen exm_14_medium  14 $MS/Montserrat-Medium.ttf TEXT
gen exm_14_semi    14 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_20_semi    20 $MS/Montserrat-SemiBold.ttf TEXT
gen exm_24_semi    24 $MS/Montserrat-SemiBold.ttf TEXT
# Clock faces (digits + colon only)
gen exm_clock_90_light   90  $MS/Montserrat-Light.ttf DIGITS
gen exm_card_60_semi     60  $MS/Montserrat-SemiBold.ttf DIGITS
gen exm_cardc_40_semi    40  $MS/Montserrat-SemiBold.ttf COLON
gen exm_arc_45_light     45  $MS/Montserrat-Light.ttf DIGITS
gen exm_min_148_xbold    148 $MS/Montserrat-ExtraBold.ttf DIGITS
gen exm_typo_82_bold     82  $MS/Montserrat-Bold.ttf DIGITS
gen exm_typo_82_light    82  $MS/Montserrat-Light.ttf DIGITS
gen exm_words_43_light   43  $MS/Montserrat-Light.ttf WORDS
gen exm_words_43_bold    43  $MS/Montserrat-Bold.ttf WORDS
gen exm_retro_67_mono    67  ../builtinFonts/source/ShareTechMono/ShareTechMono-Regular.ttf DIGITS
