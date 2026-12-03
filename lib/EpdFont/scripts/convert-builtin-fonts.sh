#!/bin/bash

set -e

cd "$(dirname "$0")"

READER_FONT_STYLES=("Regular" "Italic" "Bold" "BoldItalic")
NOTOSANS_FONT_SIZES=(12 14 16 18)

for size in ${NOTOSANS_FONT_SIZES[@]}; do
  for style in ${READER_FONT_STYLES[@]}; do
    font_name="notosans_${size}_$(echo $style | tr '[:upper:]' '[:lower:]')"
    font_path="../builtinFonts/source/NotoSans/NotoSans-${style}.ttf"
    output_path="../builtinFonts/${font_name}.h"
    python fontconvert.py $font_name $size $font_path --2bit --compress --pnum --zopfli > $output_path
    echo "Generated $output_path"
  done
done

ARABIC_INTERVALS=(
  --additional-intervals 0x060C,0x060C  # Arabic comma
  --additional-intervals 0x061B,0x061B  # Arabic semicolon
  --additional-intervals 0x061F,0x061F  # Arabic question mark
  --additional-intervals 0x0621,0x0621  # hamza (non-joining, never shaped)
  --additional-intervals 0x0640,0x0640  # tatweel
  --additional-intervals 0x0654,0x0654  # Persian/Urdu ezafe hamza, Arabic hamza carriers
  --additional-intervals 0x0660,0x0669  # Arabic-Indic digits
  --additional-intervals 0x06BA,0x06BA  # noon ghunna base (initial/medial keep base cp)
  --additional-intervals 0x06D4,0x06D4  # Urdu full stop
  --additional-intervals 0x06D5,0x06D5  # ae (isolated; Kurdish/Uyghur/Ottoman) — has no presentation form
  --additional-intervals 0x06F0,0x06F9  # extended Arabic-Indic digits (Farsi/Urdu)
  --additional-intervals 0xFB56,0xFB59  # peh (Farsi)
  --additional-intervals 0xFB66,0xFB69  # tteh (Urdu)
  --additional-intervals 0xFB7A,0xFB7D  # tcheh (Farsi)
  --additional-intervals 0xFB88,0xFB95  # ddal, jeh, rreh (Urdu), keheh, gaf (Farsi/Urdu)
  --additional-intervals 0xFB9E,0xFB9F  # noon ghunna isolated/final (Urdu)
  --additional-intervals 0xFBA6,0xFBB1  # heh goal, heh doachashmee, yeh barree(+hamza) (Urdu)
  --additional-intervals 0xFBFC,0xFBFF  # farsi yeh (Farsi/Urdu)
  --additional-intervals 0xFE80,0xFEFC  # Presentation Forms-B: core Arabic + Lam-Alef
)

# Interface faces: Inter, the face the device designs use. Sizes are pixels
# per em (--px). Each face falls back to Noto Sans for the few Latin symbols
# Inter lacks, and to Noto Sans Hebrew / Arabic for right-to-left UI text.
# Inter has no Medium or SemiBold Noto partner, so Medium falls back to Noto
# Regular and SemiBold to Noto Bold.
#   16 Regular / SemiBold   SMALL_FONT_ID   status, captions, labels
#   20 Medium / SemiBold    UI_10_FONT_ID   secondary text, dialog rows, buttons
#   24 Medium / SemiBold    UI_12_FONT_ID   list rows, headers, titles, and the
#                                           22-26 px design sizes (values, keyboard)
#   32 Medium               INTER_32_FONT_ID  the 28-34 px design sizes: Home menu,
#                                           network name, keys, problem titles
#   36 Medium               INTER_36_FONT_ID  the Home apps menu
# Design sizes are folded onto these six faces to keep flash down. The three
# small sizes stay 1-bit (sharp, uncompressed, fast); 32 and 36 are 2-bit and
# compressed, as the reader faces are, which keeps it small.
inter_face() {
  local size=$1 weight=$2 fallback=$3
  shift 3
  local font_name="inter_${size}_$(echo $weight | tr '[:upper:]' '[:lower:]')"
  python fontconvert.py $font_name $size --px \
    ../builtinFonts/source/Inter/Inter-${weight}.ttf \
    ../builtinFonts/source/NotoSans/NotoSans-${fallback}.ttf \
    ../builtinFonts/source/NotoSansHebrew/NotoSansHebrew-${fallback}.ttf \
    ../builtinFonts/source/NotoSansArabic/NotoSansArabic-${fallback}.ttf \
    --additional-intervals 0x05D0,0x05EA "${ARABIC_INTERVALS[@]}" "$@" > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

inter_face 16 Regular Regular
inter_face 16 SemiBold Bold
inter_face 20 Medium Regular
inter_face 20 SemiBold Bold
inter_face 24 Medium Regular
inter_face 24 SemiBold Bold
inter_face 32 Medium Regular --2bit --compress --zopfli
inter_face 36 Medium Regular --2bit --compress --zopfli

echo ""
echo "Running compression verification..."
python verify_compression.py ../builtinFonts/

# streak_digits.h, calc_digits_*.h, dict_headword.h and dict_ipa.h are not
# regenerated here: they hold a subset of glyphs. Rebuild them with a copy of
# fontconvert.py whose `intervals` list is [(0x30, 0x39)] (digits);
# [(0x2B, 0x2B), (0x2D, 0x2E), (0x30, 0x39), (0x45, 0x45), (0x65, 0x65),
# (0x6F, 0x6F), (0x72, 0x72)] (calculator: digits, + - . e and "Error");
# [(0x20, 0x7E)] (ASCII); or [(0x20, 0x7E), (0x250, 0x2FF), (0x300, 0x36F)]
# (ASCII + IPA). dict_ipa stays Noto Sans: Inter has no IPA symbols.
#   python fontconvert.py streak_digits 128 --px ../builtinFonts/source/Inter/Inter-SemiBold.ttf --2bit --compress
#   python fontconvert.py calc_digits_44 91.67 --px ../builtinFonts/source/Inter/Inter-Medium.ttf --2bit --compress
#   python fontconvert.py calc_digits_30 62.5 --px ../builtinFonts/source/Inter/Inter-Medium.ttf --2bit --compress
#   python fontconvert.py dict_headword 58.33 --px ../builtinFonts/source/Inter/Inter-SemiBold.ttf --2bit --compress
#   python fontconvert.py dict_ipa 12 ../builtinFonts/source/NotoSans/NotoSans-Regular.ttf --2bit --compress
