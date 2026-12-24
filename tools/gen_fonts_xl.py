#!/usr/bin/env python3
"""Erzeugt große Titelschriften (src/ui/fonts_xl.cpp / fonts_xl.h) für Sonderseiten.

Getrennt von tools/gen_fonts.py, damit die übrigen Schriften unverändert bleiben.
Aufruf:  python3 tools/gen_fonts_xl.py      (benötigt Pillow)
"""
import os

import gen_fonts as g

CHARS = [chr(c) for c in range(ord("A"), ord("Z") + 1)] + [chr(c) for c in range(ord("a"), ord("z") + 1)]
CHARS += list("0123456789 !.,-äöüÄÖÜß")
FONTS = [
    ("X72", "Inter-ExtraBold.ttf", 72, CHARS),
    ("X60", "Inter-ExtraBold.ttf", 60, CHARS),
]


def main():
    src = [
        "// Automatisch erzeugt von tools/gen_fonts_xl.py – nicht von Hand ändern.",
        "// Schrift: Inter, SIL Open Font License 1.1",
        '#include "fonts_xl.h"',
        "",
        "namespace fonts {",
    ]
    hdr = [
        "// Automatisch erzeugt von tools/gen_fonts_xl.py – nicht von Hand ändern.",
        "#pragma once",
        '#include "text.h"',
        "",
        "namespace fonts {",
    ]
    total = 0
    for name, path, size, chars in FONTS:
        ascent, descent, glyphs, bits = g.render_font(name, path, size, chars)
        total += len(bits) + len(glyphs) * 12
        src.append(f"static const uint8_t {name}_bits[] = {{")
        for i in range(0, len(bits), 24):
            src.append("  " + ",".join(f"0x{b:02X}" for b in bits[i : i + 24]) + ",")
        src.append("};")
        src.append(f"static const Glyph {name}_glyphs[] = {{")
        for code, off, w, h, ox, oy, adv in glyphs:
            src.append(f"  {{0x{code:04X},{off},{w},{h},{ox},{oy},{adv}}},")
        src.append("};")
        src.append(f"const Font {name} = {{{name}_bits, {name}_glyphs, {len(glyphs)}, {ascent}, {descent}, {size}}};")
        src.append("")
        hdr.append(f"extern const Font {name};")
    src.append("}  // namespace fonts")
    hdr.append("}  // namespace fonts")
    with open(os.path.join(g.OUT_DIR, "fonts_xl.cpp"), "w") as f:
        f.write("\n".join(src) + "\n")
    with open(os.path.join(g.OUT_DIR, "fonts_xl.h"), "w") as f:
        f.write("\n".join(hdr) + "\n")
    print(f"{len(FONTS)} Schriften, ca. {total // 1024} KB")


if __name__ == "__main__":
    main()
