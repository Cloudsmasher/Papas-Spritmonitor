#include "canvas.h"
#include <math.h>

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

void Canvas::fillRect(int x, int y, int w, int h, Color c) {
  int x0 = imax(x, 0), y0 = imax(y, 0);
  int x1 = imin(x + w, W), y1 = imin(y + h, H);
  for (int yy = y0; yy < y1; yy++)
    for (int xx = x0; xx < x1; xx++) setPixel(xx, yy, c);
}

void Canvas::rect(int x, int y, int w, int h, Color c, int t) {
  fillRect(x, y, w, t, c);
  fillRect(x, y + h - t, w, t, c);
  fillRect(x, y, t, h, c);
  fillRect(x + w - t, y, t, h, c);
}

// Abgerundetes Rechteck über einen Abstandstest an den Ecken
static bool insideRound(int px, int py, int x, int y, int w, int h, int r) {
  if (px < x || py < y || px >= x + w || py >= y + h) return false;
  int cx = -1, cy = -1;
  if (px < x + r) cx = x + r;
  else if (px >= x + w - r) cx = x + w - r - 1;
  if (py < y + r) cy = y + r;
  else if (py >= y + h - r) cy = y + h - r - 1;
  if (cx < 0 || cy < 0) return true;
  float dx = px - cx, dy = py - cy;
  return dx * dx + dy * dy <= (r + 0.25f) * (r + 0.25f);
}

void Canvas::fillRoundRect(int x, int y, int w, int h, int r, Color c) {
  if (r <= 0) { fillRect(x, y, w, h, c); return; }
  // Mittelteil schnell, Ecken pixelweise
  fillRect(x, y + r, w, h - 2 * r, c);
  for (int yy = y; yy < y + r; yy++)
    for (int xx = x; xx < x + w; xx++)
      if (insideRound(xx, yy, x, y, w, h, r)) setPixel(xx, yy, c);
  for (int yy = y + h - r; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++)
      if (insideRound(xx, yy, x, y, w, h, r)) setPixel(xx, yy, c);
}

void Canvas::roundRect(int x, int y, int w, int h, int r, Color c, int t) {
  for (int yy = y; yy < y + h; yy++)
    for (int xx = x; xx < x + w; xx++) {
      if (!insideRound(xx, yy, x, y, w, h, r)) continue;
      int ir = r - t < 0 ? 0 : r - t;
      if (!insideRound(xx, yy, x + t, y + t, w - 2 * t, h - 2 * t, ir)) setPixel(xx, yy, c);
    }
}

void Canvas::fillCircle(int cx, int cy, int r, Color c) {
  float rr = (r + 0.3f) * (r + 0.3f);
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= rr) setPixel(cx + dx, cy + dy, c);
}

void Canvas::ring(int cx, int cy, int r, int t, Color c) {
  float ro = (r + 0.3f) * (r + 0.3f);
  float ri = (r - t + 0.3f) * (r - t + 0.3f);
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++) {
      float d = dx * dx + dy * dy;
      if (d <= ro && d > ri) setPixel(cx + dx, cy + dy, c);
    }
}

void Canvas::line(float x0, float y0, float x1, float y1, float t, Color c) {
  float hw = t / 2.0f;
  int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
  int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
  float vx = x1 - x0, vy = y1 - y0;
  float len2 = vx * vx + vy * vy;
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float px = x - x0, py = y - y0;
      float u = len2 > 0 ? (px * vx + py * vy) / len2 : 0;
      if (u < 0) u = 0;
      if (u > 1) u = 1;
      float dx = px - u * vx, dy = py - u * vy;
      if (dx * dx + dy * dy <= hw * hw) setPixel(x, y, c);
    }
}

void Canvas::fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color c) {
  int minx = imin(x0, imin(x1, x2)), maxx = imax(x0, imax(x1, x2));
  int miny = imin(y0, imin(y1, y2)), maxy = imax(y0, imax(y1, y2));
  for (int y = miny; y <= maxy; y++)
    for (int x = minx; x <= maxx; x++) {
      float px = x + 0.5f, py = y + 0.5f;
      float d1 = (px - x1) * (y0 - y1) - (x0 - x1) * (py - y1);
      float d2 = (px - x2) * (y1 - y2) - (x1 - x2) * (py - y2);
      float d3 = (px - x0) * (y2 - y0) - (x2 - x0) * (py - y0);
      bool neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
      bool pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
      if (!(neg && pos)) setPixel(x, y, c);
    }
}

void Canvas::arc(int cx, int cy, int r, int t, float a0, float a1, Color c) {
  float ro = (r + 0.3f) * (r + 0.3f);
  float ri = (r - t + 0.3f) * (r - t + 0.3f);
  for (int dy = -r; dy <= r; dy++)
    for (int dx = -r; dx <= r; dx++) {
      float d = dx * dx + dy * dy;
      if (d > ro || d <= ri) continue;
      float a = atan2f((float)dy, (float)dx) * 57.29578f;
      if (a < 0) a += 360;
      bool in = a0 <= a1 ? (a >= a0 && a <= a1) : (a >= a0 || a <= a1);
      if (in) setPixel(cx + dx, cy + dy, c);
    }
}
