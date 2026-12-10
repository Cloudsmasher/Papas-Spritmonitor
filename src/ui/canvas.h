// Zeichenfläche, unabhängig von der Hardware.
// Auf dem Gerät schreibt sie in den Seeed_GFX-Puffer, auf dem PC in ein Bild
// (tools/preview), damit sich das Layout ohne Display prüfen lässt.
#pragma once
#include <stdint.h>

enum Color : uint8_t { WHITE = 0, BLACK, RED, YELLOW, GREEN, BLUE };

class Canvas {
 public:
  static const int W = 800;
  static const int H = 480;
  virtual ~Canvas() {}
  virtual void setPixel(int x, int y, Color c) = 0;
  virtual void fillRect(int x, int y, int w, int h, Color c);

  void clear(Color c) { fillRect(0, 0, W, H, c); }
  void hline(int x, int y, int w, Color c, int t = 1) { fillRect(x, y, w, t, c); }
  void vline(int x, int y, int h, Color c, int t = 1) { fillRect(x, y, t, h, c); }
  void rect(int x, int y, int w, int h, Color c, int t = 1);
  void fillRoundRect(int x, int y, int w, int h, int r, Color c);
  void roundRect(int x, int y, int w, int h, int r, Color c, int t = 1);
  void fillCircle(int cx, int cy, int r, Color c);
  void ring(int cx, int cy, int r, int t, Color c);
  // Linie mit runden Enden und Dicke t
  void line(float x0, float y0, float x1, float y1, float t, Color c);
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, Color c);
  // Kreisbogen (Winkel in Grad, 0 = rechts, im Uhrzeigersinn, y nach unten)
  void arc(int cx, int cy, int r, int t, float a0, float a1, Color c);
};
