// Text mit 1-Bit-Bitmap-Schriften (UTF-8, Umlaute, €, ° …)
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "canvas.h"

struct Glyph {
  uint16_t code;
  uint32_t offset;  // Byte-Offset in bits[]
  uint8_t w, h;
  int8_t ox, oy;  // Versatz zur Grundlinie
  uint8_t adv;
};

struct Font {
  const uint8_t *bits;
  const Glyph *glyphs;
  uint16_t count;
  uint8_t ascent, descent, size;
};

enum Align : uint8_t { LEFT, CENTER, RIGHT };

// Breite eines UTF-8-Textes in Pixeln
int textWidth(const Font &f, const char *s);
// Zeichnet Text; y ist die Grundlinie. Gibt die x-Position hinter dem Text zurück.
int drawText(Canvas &c, const Font &f, int x, int y, const char *s, Color col, Align a = LEFT);
// Kürzt Text mit "…" auf maxW Pixel. out muss mindestens outSize Bytes haben.
void fitText(const Font &f, const char *s, int maxW, char *out, size_t outSize);
// Höhe der Großbuchstaben (für vertikales Zentrieren)
int capHeight(const Font &f);
