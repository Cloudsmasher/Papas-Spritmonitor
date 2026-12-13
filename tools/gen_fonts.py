#!/usr/bin/env python3
"""Erzeugt 1-Bit-Bitmap-Schriften (src/ui/fonts.cpp / fonts.h) aus TTF-Dateien.

Das Spectra-6-Panel kennt keine Graustufen, deshalb werden die Glyphen
ohne Kantenglättung abgelegt (Schwellwert auf die geglättete Darstellung).

Aufruf:  python3 tools/gen_fonts.py      (benötigt Pillow)
Schrift: Inter (SIL Open Font License, siehe tools/fonts/Inter-LICENSE.txt)
"""
import os
from PIL import ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT_DIR = os.path.join(ROOT, "src", "ui")

FULL = [chr(c) for c in range(0x20, 0x7F)] + [chr(c) for c in range(0xA0, 0x100)] + list(
    "€–—„“”‚‘’…•▲▼"
)
NUM = list(" 0123456789,.:-+−°%€")

THRESHOLD = 118  # 0..255, kleiner = kräftiger

# (C-Name, Datei, Größe in px, Zeichensatz)
FONTS = [
    ("R11", "Inter-Regular.ttf", 11, FULL),
    ("R12", "Inter-Regular.ttf", 12, FULL),
    ("R13", "Inter-Regular.ttf", 13, FULL),
    ("R14", "Inter-Regular.ttf", 14, FULL),
    ("R15", "Inter-Regular.ttf", 15, FULL),
    ("R17", "Inter-Regular.ttf", 17, FULL),
    ("R20", "Inter-Regular.ttf", 20, FULL),
    ("R22", "Inter-Regular.ttf", 22, FULL),
    ("B12", "Inter-Bold.ttf", 12, FULL),
    ("B13", "Inter-Bold.ttf", 13, FULL),
    ("B14", "Inter-Bold.ttf", 14, FULL),
    ("B15", "Inter-Bold.ttf", 15, FULL),
    ("B17", "Inter-Bold.ttf", 17, FULL),
    ("B19", "Inter-Bold.ttf", 19, FULL),
    ("B20", "Inter-Bold.ttf", 20, FULL),
    ("B22", "Inter-Bold.ttf", 22, FULL),
    ("B28", "Inter-Bold.ttf", 28, FULL),
    ("B46", "Inter-ExtraBold.ttf", 46, FULL),
    ("N24", "Inter-Bold.ttf", 24, NUM),
    ("N32", "Inter-Bold.ttf", 32, NUM),
    ("N34", "Inter-Bold.ttf", 34, NUM),
    ("N44", "Inter-Bold.ttf", 44, NUM),
    ("N72", "Inter-Bold.ttf", 72, NUM),
]


def render_font(name, path, size, chars):
    font = ImageFont.truetype(os.path.join(HERE, "fonts", path), size)
    ascent, descent = font.getmetrics()
    glyphs = []
    bits = bytearray()
    bitpos = 0
    for ch in sorted(set(chars), key=ord):
        adv = int(round(font.getlength(ch)))
        mask, (ox, oy) = font.getmask2(ch, mode="L", anchor="ls")
        w, h = mask.size
        offset = len(bits) * 8 if bitpos == 0 else None
        # Bits glyphweise byte-ausgerichtet ablegen
        start = len(bits)
        acc = 0
        n = 0
        any_px = False
        for y in range(h):
            for x in range(w):
                on = mask.getpixel((x, y)) >= THRESHOLD
                any_px |= on
                acc = (acc << 1) | (1 if on else 0)
                n += 1
                if n == 8:
                    bits.append(acc)
                    acc = 0
                    n = 0
        if n:
            bits.append(acc << (8 - n))
        if not any_px:
            del bits[start:]
            w = h = 0
            ox = oy = 0
        glyphs.append((ord(ch), start, w, h, ox, oy, adv))
    return ascent, descent, glyphs, bits


def main():
    hdr = [
        "// Automatisch erzeugt von tools/gen_fonts.py – nicht von Hand ändern.",
        "// Schrift: Inter, SIL Open Font License 1.1",
        "#pragma once",
        '#include "text.h"',
        "",
        "namespace fonts {",
    ]
    src = [
        "// Automatisch erzeugt von tools/gen_fonts.py – nicht von Hand ändern.",
        "// Schrift: Inter, SIL Open Font License 1.1",
        '#include "fonts.h"',
        "",
        "namespace fonts {",
    ]
    total = 0
    for name, path, size, chars in FONTS:
        ascent, descent, glyphs, bits = render_font(name, path, size, chars)
        total += len(bits) + len(glyphs) * 12
        src.append(f"static const uint8_t {name}_bits[] = {{")
        for i in range(0, len(bits), 24):
            src.append("  " + ",".join(f"0x{b:02X}" for b in bits[i : i + 24]) + ",")
        src.append("};")
        src.append(f"static const Glyph {name}_glyphs[] = {{")
        for code, off, w, h, ox, oy, adv in glyphs:
            src.append(f"  {{0x{code:04X},{off},{w},{h},{ox},{oy},{adv}}},")
        src.append("};")
        src.append(
            f"const Font {name} = {{{name}_bits, {name}_glyphs, {len(glyphs)}, {ascent}, {descent}, {size}}};"
        )
        src.append("")
        hdr.append(f"extern const Font {name};")
    src.append("}  // namespace fonts")
    hdr.append("}  // namespace fonts")
    with open(os.path.join(OUT_DIR, "fonts.cpp"), "w") as f:
        f.write("\n".join(src) + "\n")
    with open(os.path.join(OUT_DIR, "fonts.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    print(f"{len(FONTS)} Schriften, ca. {total // 1024} KB")


if __name__ == "__main__":
    main()
