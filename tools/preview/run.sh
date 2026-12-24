#!/bin/sh
# Baut die Layout-Vorschau am PC und schreibt PNG-Bilder nach tools/preview/out
set -e
cd "$(dirname "$0")"
OUT=out
mkdir -p "$OUT"
cc -O2 -c ../../src/ui/qrcodegen.c -o "$OUT/qrcodegen.o"
c++ -std=c++17 -O2 -Wall -Wno-unused-function -I../../src/ui "$OUT/qrcodegen.o" \
  ../../src/ui/canvas.cpp ../../src/ui/text.cpp ../../src/ui/fonts.cpp ../../src/ui/fonts_xl.cpp ../../src/ui/calendar.cpp \
  ../../src/ui/schedule.cpp ../../src/ui/ono.cpp ../../src/ui/insights.cpp ../../src/ui/transit.cpp ../../src/ui/tv.cpp ../../src/ui/radar.cpp ../../src/ui/radar_map.cpp ../../src/ui/render.cpp preview.cpp -lz -o "$OUT/preview"
"$OUT/preview" "$OUT"
for f in "$OUT"/*.ppm; do
  sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null && rm "$f"
done
echo "Bilder in $(pwd)/$OUT"
