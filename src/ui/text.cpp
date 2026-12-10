#include "text.h"
#include <string.h>

static uint32_t nextCodepoint(const char *&p) {
  const uint8_t *s = (const uint8_t *)p;
  uint32_t c = s[0];
  int n = 1;
  if (c >= 0xF0 && s[1] && s[2] && s[3]) {
    c = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    n = 4;
  } else if (c >= 0xE0 && s[1] && s[2]) {
    c = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    n = 3;
  } else if (c >= 0xC0 && s[1]) {
    c = ((c & 0x1F) << 6) | (s[1] & 0x3F);
    n = 2;
  }
  p += n;
  return c;
}

static const Glyph *findGlyph(const Font &f, uint32_t code) {
  int lo = 0, hi = f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (f.glyphs[mid].code == code) return &f.glyphs[mid];
    if (f.glyphs[mid].code < code) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

static const Glyph *glyphOrFallback(const Font &f, uint32_t code) {
  const Glyph *g = findGlyph(f, code);
  if (!g && code == 0x2212) g = findGlyph(f, '-');
  if (!g) g = findGlyph(f, '?');
  if (!g) g = findGlyph(f, ' ');
  return g;
}

int textWidth(const Font &f, const char *s) {
  int w = 0;
  while (*s) {
    const Glyph *g = glyphOrFallback(f, nextCodepoint(s));
    if (g) w += g->adv;
  }
  return w;
}

int drawText(Canvas &c, const Font &f, int x, int y, const char *s, Color col, Align a) {
  if (a == CENTER) x -= textWidth(f, s) / 2;
  else if (a == RIGHT) x -= textWidth(f, s);
  while (*s) {
    const Glyph *g = glyphOrFallback(f, nextCodepoint(s));
    if (!g) continue;
    const uint8_t *b = f.bits + g->offset;
    uint32_t bit = 0;
    for (int yy = 0; yy < g->h; yy++)
      for (int xx = 0; xx < g->w; xx++, bit++)
        if (b[bit >> 3] & (0x80 >> (bit & 7))) c.setPixel(x + g->ox + xx, y + g->oy + yy, col);
    x += g->adv;
  }
  return x;
}

void fitText(const Font &f, const char *s, int maxW, char *out, size_t outSize) {
  if (outSize == 0) return;
  size_t len = strlen(s);
  if (textWidth(f, s) <= maxW || len == 0) {
    strncpy(out, s, outSize - 1);
    out[outSize - 1] = 0;
    return;
  }
  const char *ell = "\xE2\x80\xA6";  // …
  int ellW = textWidth(f, ell);
  // Zeichen für Zeichen anhängen, bis es nicht mehr passt
  const char *p = s;
  int w = 0;
  size_t keep = 0;
  while (*p) {
    const char *q = p;
    const Glyph *g = glyphOrFallback(f, nextCodepoint(q));
    int gw = g ? g->adv : 0;
    if (w + gw + ellW > maxW) break;
    w += gw;
    p = q;
    keep = p - s;
  }
  // Leerzeichen am Ende entfernen
  while (keep > 0 && s[keep - 1] == ' ') keep--;
  if (keep + 4 > outSize) keep = outSize - 4;
  memcpy(out, s, keep);
  memcpy(out + keep, ell, 3);
  out[keep + 3] = 0;
}

int capHeight(const Font &f) {
  const Glyph *g = findGlyph(f, 'H');
  if (!g) g = findGlyph(f, '0');
  return g ? -g->oy : f.ascent;
}
