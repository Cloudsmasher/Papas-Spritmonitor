#include "render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "calendar.h"
#include "fonts.h"
#include "fonts_xl.h"
#include "qrcodegen.h"
#include "radar.h"
#include "text.h"

using namespace fonts;

const char *fuelLabel(Fuel f) {
  switch (f) {
    case FUEL_E10: return "Super E10";
    case FUEL_DIESEL: return "Diesel";
    default: return "Super E5";
  }
}

namespace ui {

// ---------------------------------------------------------------- Helfer

struct Run {
  const Font *f;
  const char *s;
  Color c;
};

static int runsWidth(const Run *r, int n) {
  int w = 0;
  for (int i = 0; i < n; i++) w += textWidth(*r[i].f, r[i].s);
  return w;
}

static int drawRuns(Canvas &c, int x, int y, const Run *r, int n, Align a = LEFT) {
  if (a == CENTER) x -= runsWidth(r, n) / 2;
  else if (a == RIGHT) x -= runsWidth(r, n);
  for (int i = 0; i < n; i++) x = drawText(c, *r[i].f, x, y, r[i].s, r[i].c);
  return x;
}

// Umbruch an Leerzeichen. Gibt die Anzahl Zeilen zurück.
static int drawWrapped(Canvas &c, const Font &f, int x, int y, int maxW, int lineH, const char *s,
                       Color col, int maxLines = 4) {
  char line[160];
  int lines = 0;
  const char *p = s;
  while (*p && lines < maxLines) {
    // so viele Wörter wie möglich
    const char *best = nullptr;
    const char *q = p;
    while (true) {
      const char *sp = strchr(q, ' ');
      const char *end = sp ? sp : p + strlen(p);
      size_t len = end - p;
      if (len >= sizeof(line)) break;
      memcpy(line, p, len);
      line[len] = 0;
      if (textWidth(f, line) > maxW && best) break;
      best = end;
      if (!sp) break;
      q = sp + 1;
    }
    if (!best) best = p + strlen(p);
    size_t len = best - p;
    if (len >= sizeof(line)) len = sizeof(line) - 1;
    memcpy(line, p, len);
    line[len] = 0;
    drawText(c, f, x, y + lines * lineH, line, col);
    lines++;
    p = best;
    while (*p == ' ') p++;
  }
  return lines;
}

static void fmtPrice3(float p, char *out, int n) {
  snprintf(out, n, "%.3f", p);
  for (char *q = out; *q; q++)
    if (*q == '.') *q = ',';
}

static void fmtTemp(float t, char *out, int n) {
  int v = (int)lroundf(t);
  if (v == 0) v = 0;  // kein "-0"
  snprintf(out, n, "%d°", v);
}

// Preis im Tankstellenformat: "1,65" groß + "9" klein hochgestellt (rechtsbündig bei xr)
static void drawPrice(Canvas &c, int xr, int y, float price, const Font &big, const Font &small,
                      Color col) {
  char buf[16];
  fmtPrice3(price, buf, sizeof buf);
  size_t len = strlen(buf);
  char sup[2] = {buf[len - 1], 0};
  buf[len - 1] = 0;
  int ws = textWidth(small, sup);
  int wb = textWidth(big, buf);
  int x = xr - ws - wb - 1;
  drawText(c, big, x, y, buf, col);
  // Oberkante der kleinen Ziffer bündig mit der Oberkante der großen
  int ys = y - (capHeight(big) - capHeight(small));
  drawText(c, small, x + wb + 1, ys, sup, col);
}

static void trendArrow(Canvas &c, int cx, int cy, int s, int8_t trend) {
  int h = s / 2;
  if (trend < 0) c.fillTriangle(cx - h, cy - h * 3 / 4, cx + h, cy - h * 3 / 4, cx, cy + h * 3 / 4, GREEN);
  else if (trend > 0) c.fillTriangle(cx - h, cy + h * 3 / 4, cx + h, cy + h * 3 / 4, cx, cy - h * 3 / 4, RED);
  else c.fillRect(cx - h, cy - 2, s, 5, BLACK);
}

static void fillStar(Canvas &c, int cx, int cy, float R, float r, Color col) {
  float px[10], py[10];
  for (int i = 0; i < 10; i++) {
    float a = (float)(-M_PI / 2 + i * M_PI / 5);
    float rad = (i % 2 == 0) ? R : r;
    px[i] = cx + rad * cosf(a);
    py[i] = cy + rad * sinf(a);
  }
  for (int i = 0; i < 10; i++) {
    int j = (i + 1) % 10;
    c.fillTriangle(cx, cy, (int)lroundf(px[i]), (int)lroundf(py[i]), (int)lroundf(px[j]),
                   (int)lroundf(py[j]), col);
  }
}

static void drawStar(Canvas &c, int cx, int cy, int R) {
  fillStar(c, cx, cy, R + 2.5f, R * 0.45f + 2.0f, BLACK);
  fillStar(c, cx, cy, (float)R, R * 0.45f, YELLOW);
}

static void battery(Canvas &c, int x, int y, int pct, Color outline) {
  // Gehäuse 26×13 + Pol
  c.rect(x, y, 26, 13, outline, 2);
  c.fillRect(x + 26, y + 4, 3, 5, outline);
  if (pct < 0) return;
  Color fill = pct < 15 ? RED : (pct < 30 ? YELLOW : outline);
  int w = (22 * (pct > 100 ? 100 : pct) + 50) / 100;
  if (w < 2 && pct > 0) w = 2;
  c.fillRect(x + 2, y + 2, w, 9, fill);
}

void wifiQrText(const char *ssid, const char *pw, char *out, int outSize) {
  int o = 0;
  auto put = [&](char ch) {
    if (o < outSize - 1) out[o++] = ch;
  };
  auto putEsc = [&](const char *s) {
    for (; *s; s++) {
      if (strchr("\\;,:\"", *s)) put('\\');
      put(*s);
    }
  };
  const char *pre = (pw && *pw) ? "WIFI:T:WPA;S:" : "WIFI:T:nopass;S:";
  for (const char *p = pre; *p; p++) put(*p);
  putEsc(ssid);
  put(';');
  if (pw && *pw) {
    put('P');
    put(':');
    putEsc(pw);
    put(';');
  }
  put(';');
  out[o] = 0;
}

int drawQR(Canvas &c, int x, int y, int size, const char *text) {
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
  static uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
  if (!qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 12, qrcodegen_Mask_AUTO, true))
    return 0;
  int n = qrcodegen_getSize(qr);
  int quiet = 2;
  int scale = size / (n + 2 * quiet);
  if (scale < 1) scale = 1;
  int real = (n + 2 * quiet) * scale;
  int ox = x + (size - real) / 2 + quiet * scale;
  int oy = y + (size - real) / 2 + quiet * scale;
  c.fillRect(x + (size - real) / 2, y + (size - real) / 2, real, real, WHITE);
  for (int yy = 0; yy < n; yy++)
    for (int xx = 0; xx < n; xx++)
      if (qrcodegen_getModule(qr, xx, yy)) c.fillRect(ox + xx * scale, oy + yy * scale, scale, scale, BLACK);
  return real;
}

// ---------------------------------------------------------------- Wetter

const char *weatherText(int code, bool isDay) {
  switch (code) {
    case 0: return isDay ? "Sonnig" : "Klar";
    case 1: return isDay ? "Überwiegend sonnig" : "Überwiegend klar";
    case 2: return "Teilweise bewölkt";
    case 3: return "Bedeckt";
    case 45: return "Nebel";
    case 48: return "Nebel mit Reif";
    case 51: return "Leichter Nieselregen";
    case 53: return "Nieselregen";
    case 55: return "Starker Nieselregen";
    case 56:
    case 57: return "Gefrierender Niesel";
    case 61: return "Leichter Regen";
    case 63: return "Regen";
    case 65: return "Starker Regen";
    case 66:
    case 67: return "Gefrierender Regen";
    case 71: return "Leichter Schneefall";
    case 73: return "Schneefall";
    case 75: return "Starker Schneefall";
    case 77: return "Schneegriesel";
    case 80: return "Leichte Regenschauer";
    case 81: return "Regenschauer";
    case 82: return "Heftige Regenschauer";
    case 85: return "Leichte Schneeschauer";
    case 86: return "Starke Schneeschauer";
    case 95: return "Gewitter";
    case 96:
    case 99: return "Gewitter mit Hagel";
    default: return "–";
  }
}

static void cloudShape(Canvas &c, float cx, float cy, float s, float inset, Color col) {
  c.fillCircle((int)(cx - 0.20f * s), (int)(cy + 0.04f * s), (int)(0.16f * s - inset), col);
  c.fillCircle((int)(cx + 0.03f * s), (int)(cy - 0.07f * s), (int)(0.23f * s - inset), col);
  c.fillCircle((int)(cx + 0.24f * s), (int)(cy + 0.06f * s), (int)(0.14f * s - inset), col);
  int x0 = (int)(cx - 0.20f * s), x1 = (int)(cx + 0.24f * s);
  int y0 = (int)(cy + 0.04f * s), y1 = (int)(cy + 0.20f * s - inset);
  c.fillRect(x0, y0, x1 - x0, y1 - y0, col);
}

static void cloud(Canvas &c, float cx, float cy, float s, Color fill = WHITE) {
  float t = s < 40 ? 1.6f : 2.6f;
  cloudShape(c, cx, cy, s, 0, BLACK);
  cloudShape(c, cx, cy, s, t, fill);
}

static void sun(Canvas &c, float cx, float cy, float r) {
  float t = r < 8 ? 1.6f : 2.4f;
  for (int i = 0; i < 8; i++) {
    float a = (float)(i * M_PI / 4);
    c.line(cx + cosf(a) * (r * 1.35f), cy + sinf(a) * (r * 1.35f), cx + cosf(a) * (r * 1.85f),
           cy + sinf(a) * (r * 1.85f), t + 0.6f, BLACK);
  }
  c.fillCircle((int)cx, (int)cy, (int)(r + 0.5f), BLACK);
  c.fillCircle((int)cx, (int)cy, (int)(r - t + 0.5f), YELLOW);
}

static void moon(Canvas &c, float cx, float cy, float r) {
  // Sichel: schwarzer Kreis, gelber Kreis, weißer Ausschnitt
  for (int dy = -(int)r - 1; dy <= (int)r + 1; dy++)
    for (int dx = -(int)r - 1; dx <= (int)r + 1; dx++) {
      float d = sqrtf((float)(dx * dx + dy * dy));
      float ex = dx - r * 0.55f, ey = dy + r * 0.35f;
      float d2 = sqrtf(ex * ex + ey * ey);
      if (d <= r && d2 > r * 0.85f) {
        bool edge = d > r - 2.2f || d2 < r * 0.85f + 2.2f;
        c.setPixel((int)cx + dx, (int)cy + dy, edge ? BLACK : YELLOW);
      }
    }
}

static void raindrops(Canvas &c, float cx, float cy, float s, int n, Color col, bool dots) {
  float t = s < 40 ? 2.0f : 3.0f;
  for (int i = 0; i < n; i++) {
    float x = cx - 0.18f * s + i * (0.36f * s / (n > 1 ? n - 1 : 1));
    float y = cy + 0.30f * s;
    if (dots) c.fillCircle((int)x, (int)(y + (i % 2) * 0.08f * s), (int)(t), col);
    else c.line(x + 0.05f * s, y, x - 0.04f * s, y + 0.16f * s, t, col);
  }
}

static void flake(Canvas &c, float x, float y, float r, Color col) {
  for (int i = 0; i < 3; i++) {
    float a = (float)(i * M_PI / 3 + M_PI / 2);
    c.line(x - cosf(a) * r, y - sinf(a) * r, x + cosf(a) * r, y + sinf(a) * r, r < 4 ? 1.4f : 2.0f, col);
  }
}

static void bolt(Canvas &c, float cx, float cy, float s) {
  int x0 = (int)(cx + 0.02f * s), y0 = (int)(cy + 0.14f * s);
  int pts[6][2] = {{x0 + (int)(0.06f * s), y0},
                   {x0 - (int)(0.08f * s), y0 + (int)(0.20f * s)},
                   {x0 + (int)(0.01f * s), y0 + (int)(0.20f * s)},
                   {x0 - (int)(0.06f * s), y0 + (int)(0.36f * s)},
                   {x0 + (int)(0.12f * s), y0 + (int)(0.14f * s)},
                   {x0 + (int)(0.03f * s), y0 + (int)(0.14f * s)}};
  // Umriss
  for (int i = 0; i < 6; i++) {
    int j = (i + 1) % 6;
    c.line((float)pts[i][0], (float)pts[i][1], (float)pts[j][0], (float)pts[j][1], 3.0f, BLACK);
  }
  c.fillTriangle(pts[0][0], pts[0][1], pts[1][0], pts[1][1], pts[2][0], pts[2][1], YELLOW);
  c.fillTriangle(pts[0][0], pts[0][1], pts[2][0], pts[2][1], pts[5][0], pts[5][1], YELLOW);
  c.fillTriangle(pts[5][0], pts[5][1], pts[3][0], pts[3][1], pts[4][0], pts[4][1], YELLOW);
  c.fillTriangle(pts[2][0], pts[2][1], pts[3][0], pts[3][1], pts[5][0], pts[5][1], YELLOW);
}

void drawWeatherIcon(Canvas &c, int cx, int cy, int s, int code, bool isDay, Color precip) {
  float fx = (float)cx, fy = (float)cy, fs = (float)s;
  switch (code) {
    case 0:
      if (isDay) sun(c, fx, fy, fs * 0.22f);
      else moon(c, fx, fy, fs * 0.30f);
      return;
    case 1:
    case 2:
      if (isDay) sun(c, fx - fs * 0.14f, fy - fs * 0.14f, fs * 0.16f);
      else moon(c, fx - fs * 0.12f, fy - fs * 0.14f, fs * 0.20f);
      cloud(c, fx + fs * 0.06f, fy + fs * 0.10f, fs * (code == 1 ? 0.70f : 0.82f));
      return;
    case 3:
      cloud(c, fx + fs * 0.12f, fy - fs * 0.12f, fs * 0.66f);
      cloud(c, fx - fs * 0.04f, fy + fs * 0.06f, fs * 0.90f);
      return;
    case 45:
    case 48: {
      cloud(c, fx, fy - fs * 0.14f, fs * 0.80f);
      float t = s < 40 ? 2.0f : 3.0f;
      for (int i = 0; i < 3; i++) {
        float y = fy + fs * (0.18f + i * 0.11f);
        c.line(fx - fs * (0.34f - i * 0.06f), y, fx + fs * (0.30f + (i % 2) * 0.06f), y, t, BLACK);
      }
      return;
    }
    default: break;
  }
  // Niederschlag: Wolke oben, darunter Tropfen/Flocken/Blitz
  float ccy = fy - fs * 0.12f;
  cloud(c, fx, ccy, fs * 0.90f);
  bool snow = (code >= 71 && code <= 77) || code == 85 || code == 86;
  bool drizzle = code >= 51 && code <= 57;
  bool freezing = code == 56 || code == 57 || code == 66 || code == 67;
  bool thunder = code >= 95;
  if (thunder) {
    bolt(c, fx, ccy, fs);
    raindrops(c, fx - fs * 0.10f, ccy, fs * 0.7f, 2, precip, false);
  } else if (snow) {
    float r = fs * 0.07f;
    flake(c, fx - fs * 0.20f, ccy + fs * 0.38f, r, precip);
    flake(c, fx + fs * 0.00f, ccy + fs * 0.46f, r, precip);
    flake(c, fx + fs * 0.20f, ccy + fs * 0.38f, r, precip);
  } else if (freezing) {
    raindrops(c, fx - fs * 0.08f, ccy, fs, 2, precip, drizzle);
    flake(c, fx + fs * 0.20f, ccy + fs * 0.40f, fs * 0.07f, precip);
  } else {
    int n = (code == 65 || code == 82) ? 4 : 3;
    raindrops(c, fx, ccy, fs, n, precip, drizzle);
  }
}

// ---------------------------------------------------------------- Hauptanzeige

static const int LX = 12, LR = 522;   // linke Spalte
static const int RX = 550, RR = 786;  // rechte Spalte

// ---- gemeinsame kleine Symbole und Texte (beide Ansichten)

static void cakeIcon(Canvas &c, int cx, int cy, Color col, Color flame) {
  c.fillRoundRect(cx - 8, cy - 2, 16, 9, 2, col);
  c.hline(cx - 10, cy + 7, 20, col, 2);
  for (int i = -1; i <= 1; i++) {
    c.fillRect(cx + i * 5 - 1, cy - 7, 2, 5, col);
    c.fillCircle(cx + i * 5, cy - 9, 1, flame);
  }
}

static void clockIcon(Canvas &c, int cx, int cy, Color col) {
  c.ring(cx, cy, 7, 2, col);
  c.line(cx, cy, cx, cy - 4, 1.6f, col);
  c.line(cx, cy, cx + 3, cy + 1, 1.6f, col);
}

static void checkBadge(Canvas &c, int cx, int cy, int r, Color fg, Color bg) {
  c.fillCircle(cx, cy, r, fg);
  c.line(cx - r * 0.45f, cy, cx - r * 0.1f, cy + r * 0.35f, 2.2f, bg);
  c.line(cx - r * 0.1f, cy + r * 0.35f, cx + r * 0.5f, cy - r * 0.35f, 2.2f, bg);
}

static void warnIcon(Canvas &c, int cx, int cy, Color col, Color mark) {
  c.fillTriangle(cx - 9, cy + 7, cx + 9, cy + 7, cx, cy - 9, col);
  c.fillRect(cx - 1, cy - 3, 3, 6, mark);
  c.fillRect(cx - 1, cy + 4, 3, 2, mark);
}

// "Heute: Name" / "Name morgen" / "Name in 5 Tagen"
static void badgeText(const MainView &v, char *out, int n) {
  if (!strcmp(v.badgeWhen, "heute")) snprintf(out, n, "Heute: %s", v.badgeName);
  else snprintf(out, n, "%s %s", v.badgeName, v.badgeWhen);
}

static void badgeColors(BadgeKind k, Color &bg, Color &fg) {
  bg = k == BADGE_NINO ? RED : (k == BADGE_EVENT ? BLUE : (k == BADGE_SHIFT ? WHITE : YELLOW));
  fg = (k == BADGE_HOLIDAY || k == BADGE_SHIFT) ? BLACK : WHITE;
}

// Fahrtwetter-Zeile: "Hinweg Fr 22 Uhr" links, "2° · Glätte!" rechts
static void tripLine(Canvas &c, const MainView &v, int k, int x0, int x1, int base, const Font &lf,
                     const Font &vf) {
  char t[12];
  fmtTemp((float)v.tripTemp[k], t, sizeof t);
  Color cc = v.tripLevel[k] == 2 ? RED : (v.tripLevel[k] == 1 ? BLUE : BLACK);
  Run r[] = {{&vf, t, BLACK}, {&lf, "  ", BLACK}, {&vf, v.tripCond[k], cc}};
  int wr = runsWidth(r, 3);
  drawRuns(c, x1 - wr, base, r, 3);
  char fit[40];
  fitText(lf, v.tripLabel[k], x1 - wr - 8 - x0, fit, sizeof fit);
  drawText(c, lf, x0, base, fit, BLACK);
}

// ---------------------------------------------------------------- Bus und Bahn

// Bus von vorn, ca. 16×18 px, Mittelpunkt cx/cy
static void busIcon(Canvas &c, int cx, int cy, Color col, Color bg) {
  c.fillRoundRect(cx - 8, cy - 9, 16, 16, 3, col);
  c.fillRect(cx - 6, cy - 6, 12, 6, bg);          // Frontscheibe
  c.fillRect(cx - 5, cy + 2, 3, 2, bg);           // Scheinwerfer
  c.fillRect(cx + 2, cy + 2, 3, 2, bg);
  c.fillRect(cx - 7, cy + 7, 3, 3, col);          // Räder
  c.fillRect(cx + 4, cy + 7, 3, 3, col);
}

// Zug von vorn, ca. 16×18 px
static void trainIcon(Canvas &c, int cx, int cy, Color col, Color bg) {
  c.fillRoundRect(cx - 8, cy - 9, 16, 15, 5, col);
  c.fillRect(cx - 5, cy - 6, 10, 5, bg);          // Fenster
  c.fillCircle(cx - 4, cy + 2, 1, bg);
  c.fillCircle(cx + 4, cy + 2, 1, bg);
  c.line(cx - 4, cy + 6, cx - 7, cy + 10, 1.6f, col);  // Gleisfüße
  c.line(cx + 4, cy + 6, cx + 7, cy + 10, 1.6f, col);
}

static void fmtHM(int h, int m, char *out, int n) { snprintf(out, n, "%02d:%02d", h, m); }

// Eine Verbindung: [Symbol][Linie] Start → Ziel ............ 14:46 +2   15:06
// rf = Haltestellen, tf = Uhrzeit, sf = Verspätung/Linie
static void transitLine(Canvas &c, const TransitView &t, int x0, int x1, int base, const Font &rf, const Font &tf,
                        const Font &sf, int badgeH) {
  int cy = base - capHeight(tf) / 2;
  Color lc = t.kind == 1 ? GREEN : (t.kind == 2 ? RED : BLUE);
  if (t.kind) trainIcon(c, x0 + 9, cy, BLACK, WHITE);
  else busIcon(c, x0 + 9, cy, BLACK, WHITE);
  int bw = textWidth(B13, t.line) + 12;
  c.fillRoundRect(x0 + 24, cy - badgeH / 2, bw, badgeH, 5, lc);
  drawText(c, B13, x0 + 24 + bw / 2, cy + capHeight(B13) / 2, t.line, WHITE, CENTER);

  // Abfahrten von rechts nach links
  int xr = x1;
  if (t.nDep == 0) {
    const char *none = "keine Abfahrten";
    drawText(c, sf, xr, base, none, BLACK, RIGHT);
    xr -= textWidth(sf, none) + 16;
  }
  for (int k = t.nDep - 1; k >= 0; k--) {
    const TransitDep &d = t.dep[k];
    char tm[12], ex[16];
    fmtHM(d.h, d.m, tm, sizeof tm);
    ex[0] = 0;
    if (d.cancelled) snprintf(ex, sizeof ex, " fällt aus");
    else if (d.delay > 0) snprintf(ex, sizeof ex, " +%d", d.delay);
    Run r[3];
    int n = 0;
    if (d.line[0]) {
      static char lb[8];
      snprintf(lb, sizeof lb, "%s ", d.line);
      r[n++] = {&sf, lb, lc};
    }
    r[n++] = {&tf, tm, d.cancelled ? RED : BLACK};
    if (ex[0]) r[n++] = {&sf, ex, RED};
    int w = runsWidth(r, n);
    drawRuns(c, xr - w, base, r, n);
    xr -= w + 16;
  }
  // Start → Ziel (der Pfeil wird gezeichnet, die Schrift hat kein „→“)
  char fitFrom[40], fitTo[40];
  int rx = x0 + 24 + bw + 8, avail = xr + 6 - rx, aw = 20;
  fitText(rf, t.to, avail / 2, fitTo, sizeof fitTo);
  fitText(rf, t.from, avail - aw - textWidth(rf, fitTo), fitFrom, sizeof fitFrom);
  int ax = drawText(c, rf, rx, base, fitFrom, BLACK) + 5;
  int ay = base - capHeight(rf) / 2;
  c.line(ax, ay, ax + 9, ay, 1.6f, BLACK);
  c.fillTriangle(ax + 8, ay - 4, ax + 13, ay, ax + 8, ay + 4, BLACK);
  drawText(c, rf, ax + aw - 5, base, fitTo, BLACK);
}

// Große Darstellung (Option „Bus & Bahn groß“), zwei Zeilen je Verbindung:
//   [Symbol][Linie] Start → Ziel
//                   14:46 +2     15:06     S1 15:26
// nf = Haltestellen, tf = Uhrzeit, sf = Verspätung/Linie. base1/base2 = Grundlinien der beiden Zeilen.
// Breite des breitesten Linienkürzels („S2 “) über alle Verbindungen, damit die Uhrzeiten untereinander stehen
static int transitPrefixW(const MainView &v, const Font &sf) {
  int pre = 0;
  for (int i = 0; i < v.nTransit && i < 2; i++)
    for (int k = 0; k < v.tr[i].nDep; k++)
      if (v.tr[i].dep[k].line[0]) {
        char lb[10];
        snprintf(lb, sizeof lb, "%s ", v.tr[i].dep[k].line);
        int w = textWidth(sf, lb);
        if (w > pre) pre = w;
      }
  return pre;
}

static void transitBigLine(Canvas &c, const TransitView &t, int x0, int x1, int base1, int base2, const Font &nf,
                           const Font &tf, const Font &sf, int badgeH, int pre) {
  int cy = base1 - capHeight(nf) / 2;
  Color lc = t.kind == 1 ? GREEN : (t.kind == 2 ? RED : BLUE);
  if (t.kind) trainIcon(c, x0 + 9, cy, BLACK, WHITE);
  else busIcon(c, x0 + 9, cy, BLACK, WHITE);
  int bw = textWidth(B15, t.line) + 14;
  if (bw < badgeH + 6) bw = badgeH + 6;
  c.fillRoundRect(x0 + 24, cy - badgeH / 2, bw, badgeH, 6, lc);
  drawText(c, B15, x0 + 24 + bw / 2, cy + capHeight(B15) / 2, t.line, WHITE, CENTER);

  // Start → Ziel
  char fitFrom[40], fitTo[40];
  int rx = x0 + 24 + bw + 10, avail = x1 - rx, aw = 22;
  fitText(nf, t.to, avail / 2, fitTo, sizeof fitTo);
  fitText(nf, t.from, avail - aw - textWidth(nf, fitTo), fitFrom, sizeof fitFrom);
  int ax = drawText(c, nf, rx, base1, fitFrom, BLACK) + 6;
  int ay = base1 - capHeight(nf) / 2;
  c.line(ax, ay, ax + 10, ay, 2.0f, BLACK);
  c.fillTriangle(ax + 9, ay - 5, ax + 15, ay, ax + 9, ay + 5, BLACK);
  drawText(c, nf, ax + aw - 4, base1, fitTo, BLACK);

  // Abfahrten in drei festen Spalten, bündig mit dem Liniensymbol; Uhrzeiten untereinander,
  // davor ggf. die Linie dieser Abfahrt (z. B. „S2“)
  const int xs = x0 + 24, colW = (x1 - xs) / 3;
  if (t.nDep == 0) {
    drawText(c, nf, xs, base2, "keine Abfahrten", BLACK);
    return;
  }
  for (int k = 0; k < t.nDep && k < 3; k++) {
    int x = xs + k * colW;
    const TransitDep &d = t.dep[k];
    char tm[12], ex[16];
    fmtHM(d.h, d.m, tm, sizeof tm);
    ex[0] = 0;
    if (d.cancelled) snprintf(ex, sizeof ex, " fällt aus");
    else if (d.delay > 0) snprintf(ex, sizeof ex, " +%d", d.delay);
    if (d.line[0]) {
      char lb[10];
      snprintf(lb, sizeof lb, "%s ", d.line);
      drawText(c, sf, x + pre, base2, lb, lc, RIGHT);
    }
    Run r[2];
    int n = 0;
    r[n++] = {&tf, tm, d.cancelled ? RED : BLACK};
    if (ex[0]) r[n++] = {&sf, ex, RED};
    if (x + pre + runsWidth(r, n) > x1) break;  // passt nicht mehr
    drawRuns(c, x + pre, base2, r, n);
  }
}

// "Volltanken (50 l): 1,90 € günstiger als Ø"
static bool saveText(const MainView &v, char *out, int n) {
  if (v.tankLiters <= 0 || v.saveEur < 0.10f || v.nStations < 1 || v.nOpen < 2) return false;
  char e[16];
  snprintf(e, sizeof e, "%.2f", v.saveEur);
  for (char *q = e; *q; q++)
    if (*q == '.') *q = ',';
  snprintf(out, n, "Volltanken (%d l): %s € günstiger als Ø", v.tankLiters, e);
  return true;
}

// "3 ct unter 7-Tage-Ø" / "2 ct über 7-Tage-Ø" / "wie 7-Tage-Ø"
static Color weekText(const MainView &v, char *out, int n) {
  int ct = (int)lroundf(v.weekCt);
  if (ct < 0) snprintf(out, n, "%d ct unter 7-Tage-Ø", -ct);
  else if (ct > 0) snprintf(out, n, "%d ct über 7-Tage-Ø", ct);
  else snprintf(out, n, "wie 7-Tage-Ø");
  return ct < 0 ? GREEN : (ct > 0 ? RED : BLACK);
}

// Kurzform für wenig Platz: "Volltanken (50 l) spart 1,90 €"
static bool saveTextShort(const MainView &v, char *out, int n) {
  if (v.tankLiters <= 0 || v.saveEur < 0.10f || v.nStations < 1 || v.nOpen < 2) return false;
  char e[16];
  snprintf(e, sizeof e, "%.2f", v.saveEur);
  for (char *q = e; *q; q++)
    if (*q == '.') *q = ',';
  snprintf(out, n, "Volltanken (%d l) spart %s €", v.tankLiters, e);
  return true;
}

// Kurzform: "▼ 3 ct ggü. Woche"
static Color weekTextShort(const MainView &v, char *out, int n) {
  int ct = (int)lroundf(v.weekCt);
  if (ct < 0) snprintf(out, n, "▼ %d ct ggü. Woche", -ct);
  else if (ct > 0) snprintf(out, n, "▲ %d ct ggü. Woche", ct);
  else snprintf(out, n, "= Woche");
  return ct < 0 ? GREEN : (ct > 0 ? RED : BLACK);
}

static void favStar(Canvas &c, int x, int cy) { drawStar(c, x + 7, cy, 6); }

// ---- klassische Ansicht

static void header(Canvas &c, const MainView &v) {
  c.fillRect(0, 0, Canvas::W, 56, BLACK);
  char buf[96];
  snprintf(buf, sizeof buf, "%s, %d. %s", cal::WEEKDAY_LONG[v.wday], v.day, cal::MONTH_LONG[v.month - 1]);
  int x = drawText(c, B22, 14, 36, buf, WHITE);
  snprintf(buf, sizeof buf, "KW %d", cal::isoWeek(v.year, v.month, v.day));
  x = drawText(c, R15, x + 12, 36, buf, WHITE);

  // rechts: Akku
  int bx = Canvas::W - 14 - 29;
  battery(c, bx, 22, v.batteryPct, WHITE);
  int rightEdge = bx - 10;
  if (v.batteryPct >= 0) {
    snprintf(buf, sizeof buf, "%d %%", v.batteryPct);
    drawText(c, R14, bx - 6, 34, buf, v.batteryPct < 15 ? RED : WHITE, RIGHT);
    rightEdge = bx - 6 - textWidth(R14, buf) - 14;
  }

  // Stand
  if (v.hasData) {
    if (v.stale) snprintf(buf, sizeof buf, "Stand %02d:%02d · veraltet", v.dataHour, v.dataMin);
    else snprintf(buf, sizeof buf, "Stand %02d:%02d", v.dataHour, v.dataMin);
    int w = textWidth(B14, buf);
    if (v.stale) {
      c.fillRoundRect(rightEdge - w - 12, 15, w + 16, 26, 5, RED);
      drawText(c, B14, rightEdge - 4, 33, buf, WHITE, RIGHT);
      rightEdge -= w + 26;
    } else {
      drawText(c, R14, rightEdge, 33, buf, WHITE, RIGHT);
      rightEdge -= textWidth(R14, buf) + 14;
    }
  }

  // Hinweis (Feiertag, eigener Termin, Ninos Geburtstag) in der Mitte des freien Bereichs
  if (v.badgeKind != BADGE_NONE) {
    badgeText(v, buf, sizeof buf);
    Color bg, fg;
    badgeColors(v.badgeKind, bg, fg);
    int icon = (v.badgeKind == BADGE_NINO || v.badgeKind == BADGE_SHIFT) ? 24 : 0;
    int left = x + 16, avail = rightEdge - left;
    int bw = avail < 236 ? avail : 236;
    int tw = textWidth(B14, buf) + icon;
    if (tw + 20 > bw) bw = tw + 20 <= avail ? tw + 20 : avail;
    if (bw > 60) {
      int bxx = left + (avail - bw) / 2;
      c.fillRoundRect(bxx, 14, bw, 28, 7, bg);
      char fit[96];
      fitText(B14, buf, bw - 14 - icon, fit, sizeof fit);
      int fw = textWidth(B14, fit) + icon;
      int tx = bxx + (bw - fw) / 2;
      if (v.badgeKind == BADGE_NINO) cakeIcon(c, tx + 10, 28, WHITE, YELLOW);
      else if (icon) moon(c, tx + 10, 27, 8);
      drawText(c, B14, tx + icon, 33, fit, fg);
    }
  }
}

static void stationRow(Canvas &c, int y, const StationView &s, bool first, Color priceCol, const char *save) {
  char buf[96], fit[96];
  snprintf(buf, sizeof buf, "%d", s.rank);
  int starW = s.fav ? 18 : 0;
  if (first) {
    int h = 76;
    c.rect(LX, y, LR - LX, h, GREEN, 4);
    c.fillRect(LX, y, 44, h, GREEN);
    drawText(c, B28, LX + 22, y + h / 2 + capHeight(B28) / 2, buf, WHITE, CENTER);
    int nx = LX + 56;
    bool three = save && save[0];
    int yName = three ? y + 25 : y + 32, yStreet = three ? y + 45 : y + 56;
    fitText(B20, s.name, 252 - starW, fit, sizeof fit);
    int ex = drawText(c, B20, nx, yName, fit, BLACK);
    if (s.fav) favStar(c, ex + 4, yName - 7);
    snprintf(buf, sizeof buf, "%s · %.1f km", s.street, s.distKm);
    for (char *q = buf; *q; q++)
      if (*q == '.' && q > buf && q[-1] >= '0' && q[-1] <= '9' && q[1] >= '0' && q[1] <= '9') *q = ',';
    fitText(R14, buf, 252, fit, sizeof fit);
    drawText(c, R14, nx, yStreet, fit, BLACK);
    if (three) {
      fitText(B13, save, 270, fit, sizeof fit);
      drawText(c, B13, nx, y + 65, fit, GREEN);
    }
    drawPrice(c, LR - 46, y + 54, s.price, N44, N24, priceCol);
    if (s.hasTrend) trendArrow(c, LR - 24, y + h / 2, 18, s.trend);
    return;
  }
  int h = 60;
  drawText(c, B22, LX + 22, y + h / 2 + capHeight(B22) / 2, buf, BLACK, CENTER);
  int nx = LX + 56;
  fitText(B19, s.name, 270 - starW, fit, sizeof fit);
  int ex = drawText(c, B19, nx, y + 25, fit, BLACK);
  if (s.fav) favStar(c, ex + 4, y + 18);
  snprintf(buf, sizeof buf, "%s · %.1f km", s.street, s.distKm);
  for (char *q = buf; *q; q++)
    if (*q == '.' && q > buf && q[-1] >= '0' && q[-1] <= '9' && q[1] >= '0' && q[1] <= '9') *q = ',';
  fitText(R14, buf, 270, fit, sizeof fit);
  drawText(c, R14, nx, y + 46, fit, BLACK);
  drawPrice(c, LR - 46, y + 43, s.price, N32, B17, priceCol);
  if (s.hasTrend) trendArrow(c, LR - 24, y + h / 2, 16, s.trend);
}

static void czRow(Canvas &c, const MainView &v, int y) {
  c.hline(LX + 8, y, LR - LX - 8, BLACK);
  int cy = y + 21;  // Grundlinie
  c.fillRoundRect(LX + 8, y + 6, 32, 20, 4, BLUE);
  drawText(c, B13, LX + 24, y + 21, "CZ", WHITE, CENTER);
  char buf[64];
  snprintf(buf, sizeof buf, "Tank ONO · %s", v.czLabel);
  drawText(c, R15, LX + 50, cy, buf, BLACK);

  // Differenz zu Platz 1
  char diff[32] = "";
  Color dc = BLACK;
  if (v.hasData && v.nStations > 0) {
    int ct = (int)lroundf((v.czPrice - v.st[0].price) * 100.0f);
    if (ct < 0) {
      snprintf(diff, sizeof diff, "%d ct günstiger", -ct);
      dc = GREEN;
    } else if (ct > 0) {
      snprintf(diff, sizeof diff, "%d ct teurer", ct);
      dc = RED;
    } else {
      snprintf(diff, sizeof diff, "gleich");
    }
  }
  int xr = LR - 4;
  if (diff[0]) {
    drawText(c, B14, xr, cy, diff, dc, RIGHT);
    xr -= textWidth(B14, diff) + 14;
  }
  drawPrice(c, xr, cy + 2, v.czPrice, B22, B13, BLACK);
}

// Farben: günstigster grün, teuerster der angezeigten rot
static Color priceColor(const MainView &v, int i) {
  float maxP = 0, minP = v.st[0].price;
  for (int k = 0; k < v.nStations; k++) {
    if (v.st[k].price > maxP) maxP = v.st[k].price;
    if (v.st[k].price < minP) minP = v.st[k].price;
  }
  if (fabsf(v.st[i].price - minP) < 0.0005f) return GREEN;
  if (v.nStations > 1 && fabsf(v.st[i].price - maxP) < 0.0005f) return RED;
  return BLACK;
}

static void leftColumn(Canvas &c, const MainView &v) {
  char buf[128];
  // Unterüberschrift
  snprintf(buf, sizeof buf, " · %d km um %s", v.radiusKm, v.place);
  char fit[128];
  int wLabel = textWidth(B17, fuelLabel(v.fuel));
  char openTxt[40], pt[24];
  snprintf(openTxt, sizeof openTxt, "%d %s offen", v.nOpen, v.nOpen == 1 ? "Station" : "Stationen");
  if (v.priceInSub) snprintf(openTxt, sizeof openTxt, "%d offen", v.nOpen);
  snprintf(pt, sizeof pt, "%02d:%02d", v.priceH, v.priceM);
  // mit Bus und Bahn: "● 11 offen · Preise 14:37" (veraltete Preise rot)
  Run rr[3] = {{&R13, openTxt, GREEN}, {&R13, "  ·  Preise ", BLACK}, {&B13, pt, v.priceStale ? RED : BLACK}};
  int nr = v.priceInSub ? 3 : 1;
  int wOpen = v.hasData ? runsWidth(rr, nr) + 14 : 0;
  fitText(R15, buf, LR - LX - wLabel - wOpen - 12, fit, sizeof fit);
  int x = drawText(c, B17, LX, 84, fuelLabel(v.fuel), BLACK);
  drawText(c, R15, x, 84, fit, BLACK);
  if (v.hasData) {
    int w = runsWidth(rr, nr);
    drawRuns(c, LR - w, 83, rr, nr);
    c.fillCircle(LR - w - 9, 78, 4, GREEN);
  }

  if (!v.hasData || v.nStations == 0) {
    int cy = 240;
    if (!v.hasData) {
      drawText(c, B22, (LX + LR) / 2, cy, "Noch keine Preisdaten", BLACK, CENTER);
      drawText(c, R15, (LX + LR) / 2, cy + 30,
               v.statusNote[0] ? v.statusNote : "Die erste Abfrage folgt in Kürze.", BLACK, CENTER);
    } else {
      snprintf(buf, sizeof buf, "im Umkreis von %d km", v.radiusKm);
      drawText(c, B22, (LX + LR) / 2, cy, "Keine geöffnete Tankstelle", BLACK, CENTER);
      drawText(c, R17, (LX + LR) / 2, cy + 30, buf, BLACK, CENTER);
    }
  } else {
    char save[80];
    if (!saveText(v, save, sizeof save)) save[0] = 0;
    int rows = v.nTransit ? (v.transitBig ? 2 : 3) : 4;
    int y = 98, n = v.nStations < rows ? v.nStations : rows;
    for (int i = 0; i < n; i++) {
      stationRow(c, y, v.st[i], i == 0, priceColor(v, i), save);
      y += i == 0 ? 78 : 60;
      if (i > 0 && i < n - 1) c.hline(LX + 8, y - 1, LR - LX - 8, BLACK);
    }
  }

  // Bus und Bahn an Stelle von Platz 4 (y 298–354)
  if (v.nTransit && v.transitBig) {
    // groß: an Stelle von Platz 3 und 4 (y 238–352), je Verbindung 57 px
    c.hline(LX + 8, 237, LR - LX - 8, BLACK);
    int nt = v.nTransit < 2 ? v.nTransit : 2;
    int top = nt == 1 ? 266 : 238;
    for (int k = 0; k < nt; k++) {
      int t = top + k * 57;
      if (k) c.hline(LX + 40, t, LR - LX - 40, BLACK);
      transitBigLine(c, v.tr[k], LX + 8, LR - 4, t + 22, t + 50, B17, B28, B15, 22, transitPrefixW(v, B15));
    }
  } else if (v.nTransit) {
    c.hline(LX + 8, 297, LR - LX - 8, BLACK);
    for (int k = 0; k < v.nTransit && k < 2; k++)
      transitLine(c, v.tr[k], LX + 8, LR - 4, 320 + k * 26, R14, B17, B13, 20);
  }

  // Tschechien-Zeile (feste Position, die Liste rückt nicht nach)
  if (v.hasCz) czRow(c, v, 356);

  // Gelbe Infoleiste: Ø/Spanne/Woche, Tagestief, Tipp (am 25.4. Ninos Geburtstag)
  if (v.hasData && v.nOpen > 0) {
    int y0 = 390;
    c.fillRoundRect(LX, y0, LR - LX, 66, 6, YELLOW);
    char avg[16], span[16], wk[40];
    fmtPrice3(v.avg, avg, sizeof avg);
    strcat(avg, " €");
    snprintf(span, sizeof span, "%d ct", (int)lroundf(v.spanCt));
    Run r1[6] = {{&R14, "Ø Umkreis ", BLACK}, {&B14, avg, BLACK}, {&R14, "  ·  Spanne ", BLACK}, {&B14, span, BLACK}};
    int n1 = 4;
    if (v.hasWeek) {
      Color wc = weekText(v, wk, sizeof wk);
      r1[n1++] = {&R14, "  ·  ", BLACK};
      r1[n1++] = {&B14, wk, wc};
    }
    drawRuns(c, LX + 12, y0 + 20, r1, n1);
    if (v.hasDayLow) {
      char low[16], at[32], nm[64];
      fmtPrice3(v.dayLow, low, sizeof low);
      strcat(low, " €");
      snprintf(at, sizeof at, " um %02d:%02d  ·  ", v.dayLowHour, v.dayLowMin);
      int used = textWidth(R14, "Tagestief ") + textWidth(B14, low) + textWidth(R14, at);
      fitText(R14, v.dayLowName, LR - LX - 24 - used, nm, sizeof nm);
      Run r2[] = {{&R14, "Tagestief ", BLACK}, {&B14, low, BLACK}, {&R14, at, BLACK}, {&R14, nm, BLACK}};
      drawRuns(c, LX + 12, y0 + 40, r2, 4);
    }
    int ty = y0 + 46;  // Oberkante der dritten Zeile
    if (v.ninoToday) {
      c.fillRoundRect(LX + 6, ty, LR - LX - 12, 16, 5, RED);
      const char *t = "Heute hat Nino Geburtstag – Zeit zum Gratulieren!";
      int tw = textWidth(B13, t) + 22;
      int tx = (LX + LR) / 2 - tw / 2;
      cakeIcon(c, tx + 8, ty + 8, WHITE, YELLOW);
      drawText(c, B13, tx + 22, ty + 13, t, WHITE);
    } else if (v.tipKind != TIP_NONE) {
      if (v.tipKind == TIP_NOW) checkBadge(c, LX + 19, ty + 8, 7, GREEN, YELLOW);
      else clockIcon(c, LX + 19, ty + 8, v.tipKind == TIP_WAIT ? BLUE : BLACK);
      Run r3[] = {{&B14, "Tipp: ", BLACK}, {&R14, "", BLACK}};
      fitText(R14, v.tip, LR - LX - 40 - textWidth(B14, "Tipp: "), fit, sizeof fit);
      r3[1].s = fit;
      drawRuns(c, LX + 32, ty + 13, r3, 2);
    }
  }
}

static void rightColumn(Canvas &c, const MainView &v) {
  char buf[96];
  c.vline(536, 66, 390, BLACK);
  int y = 64;
  if (v.hasWeather) {
    drawWeatherIcon(c, RX + 34, y + 32, 66, v.codeNow, v.isDay);
    fmtTemp(v.tempNow, buf, sizeof buf);
    drawText(c, N44, RX + 82, y + 48, buf, BLACK);
    char fit[64];
    fitText(R15, weatherText(v.codeNow, v.isDay), RR - RX, fit, sizeof fit);
    drawText(c, R15, RX, y + 88, fit, BLACK);
    char mn[16], mx[16], rp[16];
    fmtTemp(v.tmin, mn, sizeof mn);
    fmtTemp(v.tmax, mx, sizeof mx);
    snprintf(rp, sizeof rp, "%d %%", v.rainProb);
    Run r[] = {{&R14, "Min ", BLUE}, {&B14, mn, BLUE}, {&R14, "  ·  Max ", RED}, {&B14, mx, RED},
               {&R14, "  ·  Regen ", BLUE}, {&B14, rp, BLUE}};
    drawRuns(c, RX, y + 112, r, 6);
    c.hline(RX, y + 126, RR - RX, BLACK);

    // 3-Tage-Vorschau
    int colW = (RR - RX) / 3;
    for (int i = 0; i < 3; i++) {
      int cx = RX + colW * i + colW / 2;
      drawText(c, B14, cx, y + 148, cal::WEEKDAY_SHORT[v.fc[i].wday], BLACK, CENTER);
      drawWeatherIcon(c, cx, y + 172, 42, v.fc[i].code, true);
      char a[12], b[12];
      fmtTemp(v.fc[i].tmin, a, sizeof a);
      fmtTemp(v.fc[i].tmax, b, sizeof b);
      Run r2[] = {{&R13, a, BLUE}, {&R13, " / ", BLACK}, {&R13, b, RED}};
      drawRuns(c, cx, y + 210, r2, 3, CENTER);
    }
    c.hline(RX, y + 222, RR - RX, BLACK);
  } else {
    drawText(c, B17, RX, y + 40, "Wetter", BLACK);
    drawText(c, R14, RX, y + 64, "noch keine Daten", BLACK);
    c.hline(RX, y + 222, RR - RX, BLACK);
  }

  // Sonne
  int yy = y + 250;
  if (v.hasSun) {
    sun(c, RX + 10, yy - 5, 5);
    snprintf(buf, sizeof buf, "Auf %02d:%02d  ·  Unter %02d:%02d", v.sunriseH, v.sunriseM, v.sunsetH, v.sunsetM);
    drawText(c, R14, RX + 26, yy, buf, BLACK);
  }
  // Raum
  yy += 26;
  if (v.hasRoom) {
    // kleines Haus-Symbol
    int hx = RX + 10, hy = yy - 6;
    c.fillTriangle(hx - 8, hy - 1, hx + 8, hy - 1, hx, hy - 9, BLACK);
    c.fillRect(hx - 6, hy - 1, 12, 8, BLACK);
    c.fillRect(hx - 2, hy + 2, 4, 5, WHITE);
    char t[16], h[24];
    snprintf(t, sizeof t, "%.1f°", v.roomT);
    for (char *q = t; *q; q++)
      if (*q == '.') *q = ',';
    snprintf(h, sizeof h, "  ·  %d %% Feuchte", (int)lroundf(v.roomH));
    Run r[] = {{&R14, "Raum ", BLACK}, {&B14, t, BLACK}, {&R14, h, BLACK}};
    drawRuns(c, RX + 26, yy, r, 3);
  }
  c.hline(RX, yy + 14, RR - RX, BLACK);
  yy += 38;
  if (v.nTrips || v.ice) {
    // kompakt in einer Zeile, darunter Fahrtwetter und Glättewarnung
    char nx[24] = "", np[40] = "";
    if (v.hasNext) snprintf(nx, sizeof nx, "Nächstes ~%02d:%02d", v.nextH, v.nextM);
    if (v.nightEnabled)
      snprintf(np, sizeof np, "%sNachtpause %d–%d", v.hasNext ? " · " : "", v.nightFromH, v.nightToH);
    snprintf(buf, sizeof buf, "%s%s", nx, np);
    char fit[96];
    fitText(R12, buf, RR - RX, fit, sizeof fit);
    drawText(c, R12, RX, yy - 4, fit, BLACK);
    if (v.nTrips) {
      int y0 = yy + 4, h = v.ice ? 36 : 66;
      c.roundRect(RX, y0, RR - RX, h, 7, BLUE, 2);
      int pitch = v.ice ? 16 : 22;
      int base = v.ice ? y0 + 15 : (v.nTrips == 2 ? y0 + 26 : y0 + 38);
      if (!v.ice) drawText(c, B12, RX + 8, y0 + 14, "Wetter für den Weg zur Schicht", BLUE);
      if (!v.ice && v.nTrips == 2) base += 4;
      for (int k = 0; k < v.nTrips; k++) tripLine(c, v, k, RX + 8, RR - 8, base + k * pitch, R13, B13);
    }
  } else {
  if (v.hasNext) {
    snprintf(buf, sizeof buf, "Nächstes Update ~%02d:%02d", v.nextH, v.nextM);
    drawText(c, R13, RX, yy, buf, BLACK);
    yy += 20;
  }
  if (v.nightEnabled) {
    snprintf(buf, sizeof buf, "Nachtpause %02d:%02d – %02d:%02d", v.nightFromH, v.nightFromM, v.nightToH,
             v.nightToM);
    drawText(c, R13, RX, yy, buf, BLACK);
  }
  }
  // Glättewarnung unten in der Spalte
  if (v.ice) {
    c.fillRoundRect(RX, 422, RR - RX, 30, 8, RED);
    int tw = textWidth(B15, v.iceText) + 26;
    int tx = (RX + RR) / 2 - tw / 2;
    warnIcon(c, tx + 9, 437, WHITE, RED);
    drawText(c, B15, tx + 26, 443, v.iceText, WHITE);
  }
}

// ---------------------------------------------------------------- Seite „Jetzt im TV“
// Gleiche Kopfleiste wie die Spritseite, darunter je Sender: läuft gerade / danach

static void tvIcon(Canvas &c, int x, int y, Color col) {
  // kleiner Fernseher: Rahmen, Bildschirm, Antennen
  c.fillRoundRect(x, y + 6, 26, 18, 3, col);
  c.fillRect(x + 3, y + 9, 20, 12, WHITE);
  c.line(x + 13, y + 6, x + 7, y, 2, col);
  c.line(x + 13, y + 6, x + 19, y, 2, col);
  c.fillRect(x + 8, y + 24, 10, 2, col);
}

static void tvBody(Canvas &c, const MainView &v, int top, int bottom) {
  const TvView &t = v.tv;
  const int X0 = 12, X1 = 788;
  const int NOWX = 150, NEXTX = 548, SPLIT = 538;
  // Titelzeile
  tvIcon(c, X0 + 2, top + 6, BLACK);
  int x = drawText(c, B20, X0 + 36, top + 27, "Jetzt im TV", BLACK);
  if (t.nPages > 1) {
    char pg[24];
    snprintf(pg, sizeof pg, "Seite %d/%d", t.page, t.nPages);
    drawText(c, R14, x + 12, top + 27, pg, BLACK);
  }
  if (!t.error && t.nRows) drawText(c, B14, NEXTX, top + 27, "Danach", BLUE);
  int y = top + 36;
  c.fillRect(X0, y - 2, X1 - X0, 2, BLACK);
  if (t.error || t.nRows == 0) {
    int cy = (y + bottom) / 2;
    drawText(c, B20, Canvas::W / 2, cy - 6, t.error ? "Das Fernsehprogramm ist gerade nicht abrufbar" : "Keine Sender ausgewählt",
             BLACK, CENTER);
    drawText(c, R15, Canvas::W / 2, cy + 22,
             t.error ? "Neuer Versuch beim nächsten Update oder mit der grünen Taste"
                     : "Sender lassen sich auf der Webseite des Displays auswählen",
             BLACK, CENTER);
    return;
  }
  int rowH = (bottom - y) / (t.nRows > 0 ? (t.nRows < 10 ? 10 : t.nRows) : 10);
  if (rowH > 40) rowH = 40;
  c.vline(SPLIT, y, rowH * t.nRows, BLACK);
  for (int i = 0; i < t.nRows; i++) {
    const TvRow &r = t.row[i];
    int ry = y + i * rowH;
    int mid = ry + rowH / 2;
    // Sender als schwarze Pille
    c.fillRoundRect(X0, mid - 12, 128, 24, 7, BLACK);
    char fit[96];
    fitText(B14, r.channel, 118, fit, sizeof fit);
    drawText(c, B14, X0 + 64, mid + 5, fit, WHITE, CENTER);
    int l1 = ry + rowH / 2 - 2, l2 = ry + rowH - 5;
    char tm[16];
    if (r.hasNow) {
      const TvShow &s = r.now;
      fmtHM(s.sh, s.sm, tm, sizeof tm);
      int tx = drawText(c, B13, NOWX, l1, tm, BLACK) + 8;
      fitText(B15, s.title, SPLIT - 10 - tx, fit, sizeof fit);
      drawText(c, B15, tx, l1, fit, BLACK);
      // Fortschritt und Restzeit
      int bw = 60;
      c.rect(NOWX, l2 - 7, bw, 7, BLACK);
      int fw = (bw - 2) * (s.pct > 100 ? 100 : s.pct) / 100;
      if (fw > 0) c.fillRect(NOWX + 1, l2 - 6, fw, 5, GREEN);
      char rest[64];
      char left[24];
      if (s.leftMin <= 60) snprintf(left, sizeof left, "noch %d min", s.leftMin);
      else snprintf(left, sizeof left, "bis %02d:%02d", s.eh, s.em);
      if (s.genre[0]) snprintf(rest, sizeof rest, "%s · %s", left, s.genre);
      else snprintf(rest, sizeof rest, "%s", left);
      fitText(R12, rest, SPLIT - 10 - (NOWX + bw + 8), fit, sizeof fit);
      drawText(c, R12, NOWX + bw + 8, l2, fit, BLACK);
    } else {
      drawText(c, R13, NOWX, l1, "keine Angaben", BLACK);
    }
    if (r.hasNext) {
      const TvShow &s = r.next;
      fmtHM(s.sh, s.sm, tm, sizeof tm);
      int tx = drawText(c, B13, NEXTX, l1, tm, BLUE) + 8;
      fitText(R15, s.title, X1 - tx, fit, sizeof fit);
      drawText(c, R15, tx, l1, fit, BLACK);
      if (s.genre[0]) {
        fitText(R12, s.genre, X1 - NEXTX, fit, sizeof fit);
        drawText(c, R12, NEXTX, l2, fit, BLUE);
      }
    }
    if (i < t.nRows - 1) c.hline(X0, ry + rowH, X1 - X0, BLACK);
  }
}

// ---------------------------------------------------------------- Seite „Regenradar“
// Große Karte „jetzt“, drei kleine Karten (+30/+60/+90 min), Regen am Standort für 2 Stunden

// Füllmuster je Stufe: Niesel = jeder 4. Punkt blau, leicht = Schachbrett blau, mäßig = blau,
// kräftig = gelb, Starkregen = rot (nur Panelfarben, hellere Stufen als Raster)
static bool radarDot(uint8_t l, int x, int y, Color &col) {
  switch (l) {
    case radar::TRACE: col = BLUE; return !(x & 1) && !(y & 1);
    case radar::LIGHT: col = BLUE; return !((x + y) & 1);
    case radar::MODERATE: col = BLUE; return true;
    case radar::HEAVY: col = YELLOW; return true;
    case radar::EXTREME: col = RED; return true;
    default: return false;
  }
}

// Text mit weißem Rand (lesbar über Regen und Linien)
static void haloText(Canvas &c, const Font &f, int x, int y, const char *s, Color col, Align a) {
  for (int dy = -1; dy <= 1; dy++)
    for (int dx = -1; dx <= 1; dx++)
      if (dx || dy) drawText(c, f, x + dx, y + dy, s, WHITE, a);
  drawText(c, f, x, y, s, col, a);
}

struct LabelBox { int x0, y0, x1, y1; };
static bool boxFree(const LabelBox *b, int n, const LabelBox &k) {
  for (int i = 0; i < n; i++)
    if (k.x0 < b[i].x1 && k.x1 > b[i].x0 && k.y0 < b[i].y1 && k.y1 > b[i].y0) return false;
  return true;
}

// Ortsnamen: Städte zuerst (nach Einwohnern), dann Ortsteile/Dörfer nach Nähe zum Standort.
// Ein Name wird nur gezeichnet, wenn er nichts anderes überdeckt.
static void radarLabels(Canvas &c, const radar::Base &b, int x, int y, int px, LabelBox *used, int nUsed) {
  const float s = (float)px / (2 * radar::RADIUS_KM);
  // statisch statt auf dem Stack (der Stack der Hauptschleife ist knapp, siehe radarMap)
  static int order[radar::MAX_LABELS];
  static double key[radar::MAX_LABELS];
  int n = 0;
  for (int i = 0; i < b.nLabels; i++) {
    order[n] = i;
    key[n++] = radar::importance(b.label[i]);
  }
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && key[j] > key[j - 1]; j--) {
      int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
      double u = key[j]; key[j] = key[j - 1]; key[j - 1] = u;
    }
  int shown = 0;
  for (int k = 0; k < n && shown < 40; k++) {
    const radar::Label &l = b.label[order[k]];
    const Font &f = l.kind == radar::CITY ? B15 : l.kind == radar::TOWN ? B13 : l.kind == radar::DISTRICT ? B12 : R12;
    int lx = x + (int)lroundf((l.ex + radar::RADIUS_KM) * s);
    int ly = y + (int)lroundf((radar::RADIUS_KM - l.ny) * s);
    int w = textWidth(f, l.name), h = capHeight(f);
    bool dot = l.kind == radar::TOWN;  // Großstadt und Ortsteile sind Flächen: Name ohne Punkt
    // Lagen: rechts, links, oben, unten vom Punkt (Ortsteile: mittig)
    struct P { int tx, ty; Align a; } cand[6];
    int nc = 0;
    if (dot) {
      cand[nc++] = {lx + 6, ly + h / 2, LEFT};
      cand[nc++] = {lx - 6, ly + h / 2, RIGHT};
      cand[nc++] = {lx, ly - 6, CENTER};
      cand[nc++] = {lx, ly + h + 6, CENTER};
    } else {
      // Flächen (Großstadt, Bezirk, Ortsteil): mittig, sonst knapp darüber oder darunter
      int off = l.kind == radar::CITY ? 12 : 7;
      cand[nc++] = {lx, ly + h / 2, CENTER};
      cand[nc++] = {lx, ly - off, CENTER};
      cand[nc++] = {lx, ly + h + off, CENTER};
      if (l.kind == radar::DISTRICT && w <= 60) {  // kurze Bezirksnamen auch seitlich versetzt (z. B. Prohlis)
        cand[nc++] = {lx + 4, ly + h / 2, RIGHT};
        cand[nc++] = {lx - 4, ly + h / 2, LEFT};
      }
    }
    for (int ci = 0; ci < nc; ci++) {
      int bx0 = cand[ci].a == LEFT ? cand[ci].tx : cand[ci].a == RIGHT ? cand[ci].tx - w : cand[ci].tx - w / 2;
      LabelBox bb = {bx0 - 2, cand[ci].ty - h - 2, bx0 + w + 2, cand[ci].ty + 3};
      LabelBox db = {lx - 3, ly - 3, lx + 3, ly + 3};
      if (bb.x0 < x + 2 || bb.x1 > x + px - 2 || bb.y0 < y + 2 || bb.y1 > y + px - 2) continue;
      if (!boxFree(used, nUsed, bb) || (dot && !boxFree(used, nUsed, db))) continue;
      used[nUsed++] = bb;
      if (dot) {
        used[nUsed++] = db;
        c.fillRect(lx - 3, ly - 3, 7, 7, WHITE);
        c.fillRect(lx - 2, ly - 2, 5, 5, BLACK);
      }
      haloText(c, f, cand[ci].tx, cand[ci].ty, l.name, BLACK, cand[ci].a);
      shown++;
      break;
    }
  }
}

// Karte bei (x, y) mit px×px Punkten, Norden oben, Standort in der Mitte.
// big: Grenzen, Ortsnamen, Maßstab, Nordpfeil, Uhrzeit
static void radarMap(Canvas &c, const radar::View &r, const radar::Map &mp, int x, int y, int px, bool big) {
  const int G = radar::GRID, B = radar::MAP_PX;
  const radar::Base *base = r.base;
  for (int py = 0; py < px; py++) {
    int row = py * G / px, by = py * B / px;
    for (int qx = 0; qx < px; qx++) {
      int X = x + qx, Y = y + py, bx = qx * B / px;
      Color cc;
      if (radarDot(mp.cell[row * G + qx * G / px], X, Y, cc)) c.setPixel(X, Y, cc);
      if (base) {
        if (base->river && radar::pixelSet(base->river, bx, by)) c.setPixel(X, Y, BLACK);
        else if (big && base->border && radar::pixelSet(base->border, bx, by) && ((X + Y) % 3)) c.setPixel(X, Y, BLACK);
      }
    }
  }
  int hx = x + px / 2, hy = y + px / 2;
  int dr = big ? 6 : 4;
  if (big) {
    // statisch statt auf dem Stack: ca. 4 KB. Auf dem Stack sprengte das zusammen mit runCycle
    // den Stack der Arduino-Hauptschleife (Absturz „beim Zeichnen“ in v1.2.1/v1.2.2)
    static LabelBox used[2 * radar::MAX_LABELS + 8];
    int nu = 0;
    // freigehaltene Stellen: Uhrzeit, Nordpfeil, Maßstab, Standort
    used[nu++] = {x, y, x + 140, y + 34};
    used[nu++] = {x + px - 32, y, x + px, y + 46};
    used[nu++] = {x, y + px - 28, x + 110, y + px};
    used[nu++] = {hx - 9, hy - 9, hx + 9, hy + 9};
    if (base) radarLabels(c, *base, x, y, px, used, nu);
    // Nordpfeil oben rechts
    int nx = x + px - 18, ny = y + 10;
    c.fillRect(nx - 10, ny - 4, 20, 34, WHITE);
    c.fillTriangle(nx, ny, nx - 6, ny + 12, nx + 6, ny + 12, BLACK);
    drawText(c, B13, nx, ny + 27, "N", BLACK, CENTER);
    // Maßstab unten links: 10 km
    int sl = (int)lroundf(10.0f * px / (2 * radar::RADIUS_KM));
    int sx = x + 10, sy = y + px - 12;
    c.fillRect(sx - 4, sy - 16, sl + 8, 24, WHITE);
    c.fillRect(sx, sy, sl, 3, BLACK);
    c.vline(sx, sy - 4, 7, BLACK, 2);
    c.vline(sx + sl - 2, sy - 4, 7, BLACK, 2);
    drawText(c, R11, sx + sl / 2, sy - 4, "10 km", BLACK, CENTER);
    // Uhrzeit der Messung oben links
    char t[24];
    snprintf(t, sizeof t, "Jetzt · %02d:%02d", mp.h, mp.m);
    int w = textWidth(B14, t);
    c.fillRoundRect(x + 6, y + 6, w + 16, 22, 6, BLACK);
    drawText(c, B14, x + 14, y + 22, t, WHITE);
  }
  // Standort: roter Punkt mit weißem und schwarzem Rand (Rot = Starkregen, daher mit Rand)
  c.fillCircle(hx, hy, dr + 3, WHITE);
  c.fillCircle(hx, hy, dr + 1, BLACK);
  c.fillCircle(hx, hy, dr - 1, RED);
  c.rect(x, y, px, px, BLACK, big ? 2 : 1);
}

static void radarSwatch(Canvas &c, int x, int y, int w, int h, uint8_t l) {
  for (int py = 0; py < h; py++)
    for (int qx = 0; qx < w; qx++) {
      Color cc;
      if (radarDot(l, x + qx, y + py, cc)) c.setPixel(x + qx, y + py, cc);
    }
}

static void radarBody(Canvas &c, const MainView &v, int top, int bottom) {
  const int X0 = 12, X1 = 788;
  drawWeatherIcon(c, X0 + 15, top + 18, 30, 63, true);
  int x = drawText(c, B20, X0 + 38, top + 27, "Regenradar", BLACK);
  const radar::View *r = v.radar;
  if (r && !r->error && r->place[0]) {
    char t[64];
    snprintf(t, sizeof t, "%d × %d km um %s", 2 * radar::RADIUS_KM, 2 * radar::RADIUS_KM, r->place);
    drawText(c, R14, x + 12, top + 27, t, BLACK);
  }
  int y = top + 36;
  if (r && !r->error && r->nSeries) {
    int eh, em, tot = r->sh * 60 + r->sm + (r->nSeries - 1) * 5;
    eh = (tot / 60) % 24;
    em = tot % 60;
    char t[64];
    snprintf(t, sizeof t, "Messung %02d:%02d · Vorhersage bis %02d:%02d", r->sh, r->sm, eh, em);
    drawText(c, R13, X1, top + 27, t, BLACK, RIGHT);
  }
  c.fillRect(X0, y - 2, X1 - X0, 2, BLACK);
  if (!r || r->error || r->nMaps == 0) {
    int cy = (y + bottom) / 2;
    drawText(c, B20, Canvas::W / 2, cy - 6, "Das Regenradar ist gerade nicht abrufbar", BLACK, CENTER);
    drawText(c, R15, Canvas::W / 2, cy + 22, "Neuer Versuch beim nächsten Update oder mit der grünen Taste", BLACK,
             CENTER);
    char why[96];
    snprintf(why, sizeof why, "Grund: %s", r ? (r->errorText[0] ? r->errorText : "unbekannt") : (v.radarWhy ? v.radarWhy : "unbekannt"));
    drawText(c, R12, Canvas::W / 2, cy + 50, why, BLACK, CENTER);
    return;
  }
  const int mapTop = y + 8;
  const int MS = radar::MAP_PX;
  radarMap(c, *r, r->map[0], X0, mapTop, MS, true);

  // Rechte Seite
  const int RX = X0 + MS + 20, RW = X1 - RX;
  const int SM = (RW - 2 * 16) / 3;
  for (int i = 1; i < 4; i++) {
    int sx = RX + (i - 1) * (SM + 16);
    if (i < r->nMaps) {
      radarMap(c, *r, r->map[i], sx, mapTop, SM, false);
      char t[16], u[16];
      snprintf(t, sizeof t, "%02d:%02d", r->map[i].h, r->map[i].m);
      snprintf(u, sizeof u, "in %d min", r->map[i].offMin);
      int tx = drawText(c, B14, sx, mapTop + SM + 17, t, BLACK);
      drawText(c, R12, tx + 6, mapTop + SM + 17, u, BLACK);
    } else {
      c.rect(sx, mapTop, SM, SM, BLACK);
      drawText(c, R12, sx + SM / 2, mapTop + SM / 2 + 4, "keine Vorhersage", BLACK, CENTER);
    }
  }
  int sy = mapTop + SM + 27;
  c.hline(RX, sy, RW, BLACK);

  // Regen am Standort in 5-Minuten-Schritten
  drawText(c, B14, RX, sy + 22, r->snow ? "Bei dir in den nächsten 2 Stunden (Schnee)" : "Bei dir in den nächsten 2 Stunden",
           BLACK);
  const int CH = 56, by = sy + 32 + CH;  // Grundlinie
  const int n = r->nSeries;
  const int step = RW / radar::MAX_SERIES, bw = step - 4;
  for (int i = 0; i < n; i++) {
    int bx = RX + i * step;
    int l = r->series[i];
    if (l) {
      int h = 8 + (l - 1) * (CH - 8) / 4;
      radarSwatch(c, bx, by - h, bw, h, (uint8_t)(l < radar::MODERATE ? radar::MODERATE : l));
      if (l == radar::HEAVY) c.rect(bx, by - h, bw, h, BLACK);
    }
  }
  c.hline(RX, by, step * radar::MAX_SERIES - 4, BLACK, 2);
  for (int i = 0; i < radar::MAX_SERIES; i += 6) {
    int bx = RX + i * step + bw / 2;
    c.vline(bx, by + 2, 4, BLACK);
    char t[12];
    if (i == 0) snprintf(t, sizeof t, "jetzt");
    else {
      int tot = r->sh * 60 + r->sm + i * 5;
      snprintf(t, sizeof t, "%02d:%02d", (tot / 60) % 24, tot % 60);
    }
    drawText(c, R11, bx, by + 17, t, BLACK, i == 0 ? LEFT : CENTER);
  }
  // Satz
  drawText(c, B20, RX, by + 50, r->summary, r->wet ? BLUE : GREEN);

  // Legende
  const int ly = bottom - 22;
  static const char *names[] = {"Niesel", "leicht", "mäßig", "kräftig", "Starkregen"};
  int lx = RX;
  for (int l = 1; l <= 5; l++) {
    radarSwatch(c, lx, ly, 16, 14, (uint8_t)l);
    c.rect(lx, ly, 16, 14, BLACK);
    lx = drawText(c, R12, lx + 21, ly + 12, names[l - 1], BLACK) + 14;
  }
}

static void footer(Canvas &c, const MainView &v) {
  c.hline(0, 461, Canvas::W, BLACK);
  // Akku, WLAN und Uhrzeit stehen in der Kopfleiste, hier nur Quellen und Hinweis
  const char *src = v.radarPage ? "Radar: Deutscher Wetterdienst (über Bright Sky) · Karte: DWD, © OpenStreetMap-Mitwirkende" : v.tvPage ? "TV-Programm: MagentaTV" : v.nTransit ? (v.hasCz ? "Preise: Tankerkönig (MTS-K), Tank ONO · Wetter: Open-Meteo.com · Fahrplan: VVO"
                                           : "Preise: Tankerkönig (MTS-K) · Wetter: Open-Meteo.com · Fahrplan: VVO")
                               : (v.hasCz ? "Preise: Tankerkönig (MTS-K), Tank ONO · Wetter: Open-Meteo.com"
                                          : "Preise: Tankerkönig (MTS-K) · Wetter: Open-Meteo.com");
  drawText(c, R11, 14, 475, src, BLACK);
  bool low = v.batteryPct >= 0 && v.batteryPct < 15;
  const char *note = v.statusNote;
  if (low && !note[0]) note = "Akku fast leer – bitte laden";
  if (note[0] && v.hasData) {
    char fit[64];
    fitText(B12, note, 400, fit, sizeof fit);
    drawText(c, B12, Canvas::W - 14, 475, fit, (v.noteError || low) ? RED : BLUE, RIGHT);
  }
}

void renderMain(Canvas &c, const MainView &v) {
  c.clear(WHITE);
  header(c, v);
  if (v.radarPage) {
    radarBody(c, v, 58, 458);
    footer(c, v);
    return;
  }
  if (v.tvPage) {
    tvBody(c, v, 58, 458);
    footer(c, v);
    return;
  }
  leftColumn(c, v);
  rightColumn(c, v);
  footer(c, v);
}

// ---------------------------------------------------------------- Ansicht „modern“
// Karten-Layout nach dem Entwurf des Nutzers (13.12.2026). Zeigt dieselben
// Informationen wie die klassische Ansicht, nur anders angeordnet.

namespace modern {

static const int L = 8, R = 498;      // linke Spalte
static const int WX = 508, WR = 792;  // rechte Spalte

// "1,2 km · Großenhainer Str. 101"
static void distText(const StationView &s, char *out, int n) {
  char km[16];
  snprintf(km, sizeof km, "%.1f", s.distKm);
  for (char *q = km; *q; q++)
    if (*q == '.') *q = ',';
  if (s.street[0]) snprintf(out, n, "%s km · %s", km, s.street);
  else snprintf(out, n, "%s km", km);
}

static void fmtTime(int h, int m, char *out, int n) {
  if (m == 0) snprintf(out, n, "%d", h);
  else snprintf(out, n, "%d:%02d", h, m);
}

// Preis "1,65⁹ €" rechtsbündig bei xr: letzte Ziffer klein und hochgestellt,
// dahinter "€" in der kleinen Schrift. Gibt die linke Kante zurück.
static int price(Canvas &c, int xr, int y, float p, const Font &big, const Font &small, Color col) {
  char buf[16];
  fmtPrice3(p, buf, sizeof buf);
  size_t len = strlen(buf);
  char sup[2] = {buf[len - 1], 0};
  buf[len - 1] = 0;
  drawText(c, small, xr, y, "€", col, RIGHT);
  int xs = xr - textWidth(small, "€") - small.size / 4 - textWidth(small, sup);
  drawText(c, small, xs, y - (capHeight(big) - capHeight(small)), sup, col);
  int xb = xs - 1;
  drawText(c, big, xb, y, buf, col, RIGHT);
  return xb - textWidth(big, buf);
}

// ---- kleine Symbole

static void calIcon(Canvas &c, int x, int y, Color col, Color bg) {
  c.fillRoundRect(x, y, 22, 20, 3, col);
  c.fillRect(x + 2, y + 7, 18, 11, bg);
  c.fillRect(x + 5, y - 3, 3, 5, col);
  c.fillRect(x + 14, y - 3, 3, 5, col);
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 3; i++) c.fillRect(x + 4 + i * 6, y + 9 + j * 5, 3, 3, col);
}

static void pumpIcon(Canvas &c, int x, int y, Color col, Color bg) {
  c.fillRoundRect(x, y, 19, 30, 3, col);
  c.fillRoundRect(x + 4, y + 4, 11, 9, 2, bg);
  c.fillRect(x - 3, y + 27, 25, 3, col);
  c.line(x + 19, y + 9, x + 24, y + 13, 2.5f, col);
  c.line(x + 24, y + 13, x + 24, y + 23, 2.5f, col);
  c.line(x + 24, y + 23, x + 21, y + 25, 2.5f, col);
}

static void pinIcon(Canvas &c, int cx, int cy, Color col) {
  c.fillCircle(cx, cy - 3, 5, col);
  c.fillTriangle(cx - 4, cy, cx + 4, cy, cx, cy + 7, col);
  c.fillCircle(cx, cy - 3, 2, WHITE);
}

static void treeIcon(Canvas &c, int cx, int cy, Color col) {
  c.fillTriangle(cx, cy - 10, cx - 5, cy - 3, cx + 5, cy - 3, col);
  c.fillTriangle(cx, cy - 6, cx - 7, cy + 2, cx + 7, cy + 2, col);
  c.fillTriangle(cx, cy - 2, cx - 9, cy + 7, cx + 9, cy + 7, col);
  c.fillRect(cx - 1, cy + 7, 3, 3, col);
}

static void trophyIcon(Canvas &c, int cx, int cy, Color col) {
  c.fillRoundRect(cx - 9, cy - 13, 18, 16, 8, col);
  c.fillRect(cx - 9, cy - 13, 18, 7, col);
  c.arc(cx - 9, cy - 7, 6, 2, 90, 270, col);
  c.arc(cx + 9, cy - 7, 6, 2, 270, 90, col);
  c.fillRect(cx - 2, cy + 2, 4, 6, col);
  c.fillRoundRect(cx - 8, cy + 7, 16, 5, 1, col);
}

static void thermoIcon(Canvas &c, int cx, int cy, Color col) {
  c.roundRect(cx - 3, cy - 11, 7, 15, 3, col, 2);
  c.fillRect(cx, cy - 4, 2, 6, col);
  c.fillCircle(cx, cy + 5, 5, col);
}

static void dropIcon(Canvas &c, int cx, int cy, Color col) {
  c.fillCircle(cx, cy + 3, 6, col);
  c.fillTriangle(cx - 6, cy + 2, cx + 6, cy + 2, cx, cy - 10, col);
}

static void houseIcon(Canvas &c, int cx, int cy, Color col) {
  c.fillTriangle(cx - 9, cy - 1, cx + 9, cy - 1, cx, cy - 10, col);
  c.fillRect(cx - 6, cy - 1, 12, 9, col);
  c.fillRect(cx - 2, cy + 3, 4, 5, WHITE);
}

// ---- Bereiche

static void header(Canvas &c, const MainView &v) {
  c.fillRoundRect(4, 4, 792, 46, 10, BLACK);
  char buf[96];
  calIcon(c, 18, 18, WHITE, BLACK);
  snprintf(buf, sizeof buf, "%s, %d. %s", cal::WEEKDAY_LONG[v.wday], v.day, cal::MONTH_LONG[v.month - 1]);
  int x = drawText(c, B20, 50, 34, buf, WHITE);
  c.vline(x + 11, 15, 24, WHITE);
  snprintf(buf, sizeof buf, "KW %d", cal::isoWeek(v.year, v.month, v.day));
  x = drawText(c, B17, x + 22, 34, buf, WHITE);

  // von rechts: Akku, Stand
  bool low = v.batteryPct >= 0 && v.batteryPct < 15;
  int xr = 782;
  if (v.batteryPct >= 0) {
    snprintf(buf, sizeof buf, "%d %%", v.batteryPct);
    drawText(c, B15, xr, 33, buf, low ? RED : WHITE, RIGHT);
    xr -= textWidth(B15, buf) + 8;
  }
  battery(c, xr - 29, 21, v.batteryPct, WHITE);
  xr -= 29 + 14;
  c.vline(xr, 15, 24, WHITE);
  xr -= 14;
  if (v.hasData) {
    char t[8];
    snprintf(t, sizeof t, "%02d:%02d", v.dataHour, v.dataMin);
    if (v.stale) {
      snprintf(buf, sizeof buf, "Stand %s", t);
      int w = textWidth(B13, buf);
      c.fillRoundRect(xr - w - 20, 9, w + 20, 36, 12, RED);
      drawText(c, B13, xr - 10 - w / 2, 25, buf, WHITE, CENTER);
      drawText(c, R12, xr - 10 - w / 2, 40, "veraltet", WHITE, CENTER);
      xr -= w + 20;
    } else {
      int wt = textWidth(B22, t);
      drawText(c, B22, xr, 35, t, WHITE, RIGHT);
      drawText(c, R13, xr - wt - 7, 34, "Stand", WHITE, RIGHT);
      xr -= wt + 7 + textWidth(R13, "Stand");
    }
    xr -= 13;
    c.vline(xr, 15, 24, WHITE);
    xr -= 13;
  }

  // Hinweis (Feiertag, eigener Termin, Ninos Geburtstag), bei Platzmangel zweizeilig
  if (v.badgeKind != BADGE_NONE) {
    Color bg, fg;
    badgeColors(v.badgeKind, bg, fg);
    badgeText(v, buf, sizeof buf);
    int left = x + 12, avail = xr - left;
    int tw = textWidth(B14, buf);
    bool two = tw + 40 > avail;
    if (two) {
      int a = textWidth(B13, v.badgeName), b = textWidth(R12, v.badgeWhen);
      tw = a > b ? a : b;
    }
    int bw = tw + 40 < avail ? tw + 40 : avail;
    if (bw > 80) {
      int px = left + (avail - bw) / 2;
      char fit[96];
      if (two) {
        c.fillRoundRect(px, 9, bw, 36, 12, bg);
        fitText(B13, v.badgeName, bw - 40, fit, sizeof fit);
        drawText(c, B13, px + 32, 25, fit, fg);
        drawText(c, R12, px + 32, 40, v.badgeWhen, fg);
      } else {
        c.fillRoundRect(px, 12, bw, 30, 15, bg);
        fitText(B14, buf, bw - 40, fit, sizeof fit);
        drawText(c, B14, px + 32, 32, fit, fg);
      }
      if (v.badgeKind == BADGE_NINO) cakeIcon(c, px + 17, 27, WHITE, YELLOW);
      else if (v.badgeKind == BADGE_EVENT) fillStar(c, px + 17, 27, 8.5f, 3.6f, WHITE);
      else if (v.badgeKind == BADGE_SHIFT) moon(c, px + 17, 27, 8);
      else if (strstr(v.badgeName, "Weihnacht")) treeIcon(c, px + 17, 26, BLACK);
      else fillStar(c, px + 17, 27, 8.5f, 3.6f, BLACK);
    }
  }
}

static void fuelBar(Canvas &c, const MainView &v) {
  // offen: kein Kasten, grüne Zapfsäule und eine grüne Linie darunter
  const int y = 56, h = 44;
  const Color fg = BLACK;
  c.hline(L, y + h - 3, R - L, GREEN, 3);
  pumpIcon(c, L + 6, y + 5, GREEN, WHITE);
  int x = drawText(c, B28, L + 40, y + 32, fuelLabel(v.fuel), fg);

  int pillL = R - 8;
  if (v.hasData) {
    char t[40];
    snprintf(t, sizeof t, "%d %s offen", v.nOpen, v.nOpen == 1 ? "Station" : "Stationen");
    if (v.priceInSub) snprintf(t, sizeof t, "Preise %02d:%02d · %d offen", v.priceH, v.priceM, v.nOpen);
    Color pc = v.priceInSub && v.priceStale ? RED : GREEN;
    int tw = textWidth(B14, t);
    int pw = tw + 44;
    pillL = R - 7 - pw;
    c.fillRoundRect(pillL, y + 7, pw, 30, 15, pc);
    checkBadge(c, pillL + 16, y + 22, 10, WHITE, pc);
    drawText(c, B14, pillL + 32, y + 27, t, WHITE);
  }
  // Umkreis und Ort, zweizeilig
  int tx = x + 14, maxW = pillL - 10 - tx;
  if (maxW > 40) {
    char buf[80], fit[80];
    snprintf(buf, sizeof buf, "Umkreis %d km um", v.radiusKm);
    fitText(R13, buf, maxW, fit, sizeof fit);
    drawText(c, R13, tx, y + 19, fit, fg);
    fitText(B13, v.place, maxW, fit, sizeof fit);
    drawText(c, B13, tx, y + 36, fit, fg);
  }
}

static const MainView *gView;  // für die Kurzform der Ersparnis

static void stationRow(Canvas &c, int y, const StationView &s, bool first, Color pc, const char *save) {
  char buf[96], fit[96], num[4];
  snprintf(num, sizeof num, "%d", s.rank);
  int h = first ? 72 : 48;
  int cy = y + h / 2;
  int priceL;
  if (first) {
    c.roundRect(L, y, R - L, h, 10, GREEN, 3);
    c.fillCircle(L + 30, cy, 18, GREEN);
    drawText(c, B22, L + 30, cy + capHeight(B22) / 2, num, WHITE, CENTER);
    priceL = price(c, R - 42, cy + capHeight(N44) / 2, s.price, N44, N24, pc);
    if (s.hasTrend) trendArrow(c, R - 21, cy, 18, s.trend);
  } else {
    c.ring(L + 30, cy, 14, 2, BLACK);
    drawText(c, s.rank > 9 ? B15 : B17, L + 30, cy + capHeight(B17) / 2, num, BLACK, CENTER);
    priceL = price(c, R - 42, cy + capHeight(N32) / 2, s.price, N32, B17, pc);
    if (s.hasTrend) trendArrow(c, R - 21, cy, 16, s.trend);
  }
  bool three = first && save && save[0];
  int nx = L + 60, maxW = priceL - 14 - nx;
  const Font &nf = first ? B20 : B19;
  int yName = first ? (three ? y + 24 : y + 31) : y + 20;
  fitText(nf, s.name, maxW - (s.fav ? 18 : 0), fit, sizeof fit);
  int ex = drawText(c, nf, nx, yName, fit, BLACK);
  if (s.fav) favStar(c, ex + 4, yName - 7);
  int sy = first ? (three ? y + 44 : y + 56) : y + 40;
  pinIcon(c, nx + 5, sy - 5, BLACK);
  distText(s, buf, sizeof buf);
  const Font &sf = first ? R14 : R13;
  fitText(sf, buf, maxW - 16, fit, sizeof fit);
  drawText(c, sf, nx + 16, sy, fit, BLACK);
  if (three) {
    char shortTxt[80];
    const char *t = save;
    if (textWidth(B13, save) > maxW && saveTextShort(*gView, shortTxt, sizeof shortTxt)) t = shortTxt;
    fitText(B13, t, maxW, fit, sizeof fit);
    drawText(c, B13, nx, y + 63, fit, GREEN);
  }
}

static void czRow(Canvas &c, const MainView &v) {
  const int y = 334, h = 36, base = y + 25;
  c.roundRect(L, y, R - L, h, 10, BLUE, 2);
  c.fillRoundRect(L + 8, y + 6, 40, 24, 6, BLUE);
  drawText(c, B15, L + 28, y + 24, "CZ", WHITE, CENTER);
  Run lab[] = {{&B17, "Tank ONO", BLACK}, {&R17, " · ", BLACK}, {&R17, v.czLabel, BLACK}};
  drawRuns(c, L + 58, base, lab, 3);

  int xr = R - 8;
  if (v.hasData && v.nStations > 0) {
    int ct = (int)lroundf((v.czPrice - v.st[0].price) * 100.0f);
    char diff[32];
    Color dc = BLACK;
    if (ct < 0) {
      snprintf(diff, sizeof diff, "%d ct günstiger", -ct);
      dc = GREEN;
    } else if (ct > 0) {
      snprintf(diff, sizeof diff, "%d ct teurer", ct);
      dc = RED;
    } else {
      snprintf(diff, sizeof diff, "gleich");
    }
    int w = textWidth(B14, diff) + 20;
    c.fillRoundRect(xr - w, y + 6, w, 24, 12, dc);
    drawText(c, B14, xr - w / 2, y + 23, diff, WHITE, CENTER);
    xr -= w + 12;
  }
  price(c, xr, base + 1, v.czPrice, B28, B15, BLACK);
}

static void tipStrip(Canvas &c, const MainView &v) {
  const int y = 374, h = 26, cy = y + h / 2, base = y + 18;
  char fit[120];
  if (v.ninoToday) {
    c.fillRoundRect(L, y, R - L, h, 10, RED);
    const char *t = "Heute hat Nino Geburtstag – Zeit zum Gratulieren!";
    int tw = textWidth(B15, t) + 28;
    int tx = (L + R) / 2 - tw / 2;
    cakeIcon(c, tx + 10, cy, WHITE, YELLOW);
    drawText(c, B15, tx + 28, base, t, WHITE);
    return;
  }
  if (v.tipKind == TIP_NONE) return;
  Color fg = BLACK;
  if (v.tipKind == TIP_NOW) {
    c.fillRoundRect(L, y, R - L, h, 10, GREEN);
    checkBadge(c, L + 17, cy, 8, WHITE, GREEN);
    fg = WHITE;
  } else if (v.tipKind == TIP_WAIT) {
    c.roundRect(L, y, R - L, h, 10, BLUE, 2);
    clockIcon(c, L + 17, cy, BLUE);
  } else {
    c.roundRect(L, y, R - L, h, 10, BLACK, 1);
    clockIcon(c, L + 17, cy, BLACK);
  }
  int x = drawText(c, B14, L + 32, base, "Tipp: ", fg);
  fitText(R14, v.tip, R - 10 - x, fit, sizeof fit);
  drawText(c, R14, x, base, fit, fg);
}

static void infoCard(Canvas &c, const MainView &v) {
  const int y = 404, h = 48, mid = (L + R) / 2;
  c.fillRoundRect(L, y, R - L, h, 10, YELLOW);
  // links: Durchschnitt, Spanne, Wochenvergleich
  c.fillCircle(L + 25, y + 24, 16, BLACK);
  drawText(c, B20, L + 25, y + 24 + capHeight(B20) / 2, "Ø", WHITE, CENTER);
  char span[16], val[24], wk[40];
  snprintf(span, sizeof span, "%d ct", (int)lroundf(v.spanCt));
  Run r1[] = {{&R12, "Ø im Umkreis · Spanne ", BLACK}, {&B12, span, BLACK}};
  drawRuns(c, L + 50, y + 17, r1, 2);
  fmtPrice3(v.avg, val, sizeof val);
  strcat(val, " €");
  int vx = drawText(c, B22, L + 50, y + 40, val, BLACK);
  if (v.hasWeek) {
    // zweizeilig neben dem Preis: "▼ 3 ct" / "ggü. Woche"
    Color wc = weekTextShort(v, wk, sizeof wk);
    char *sp = strstr(wk, " ggü.");
    if (sp) *sp = 0;
    drawText(c, B12, vx + 8, y + 30, wk, wc);
    if (sp) drawText(c, R11, vx + 8, y + 42, "ggü. Woche", BLACK);
  }
  if (!v.hasDayLow) return;
  c.vline(mid, y + 8, h - 16, BLACK);
  // rechts: Tagestief mit Uhrzeit und Station
  trophyIcon(c, mid + 24, y + 25, BLACK);
  char at[16], nm[64];
  snprintf(at, sizeof at, "%02d:%02d", v.dayLowHour, v.dayLowMin);
  int used = textWidth(R12, "Tagestief um ") + textWidth(B12, at) + textWidth(R12, " · ");
  fitText(R12, v.dayLowName, R - 8 - (mid + 46) - used, nm, sizeof nm);
  Run r2[] = {{&R12, "Tagestief um ", BLACK}, {&B12, at, BLACK}, {&R12, " · ", BLACK}, {&R12, nm, BLACK}};
  drawRuns(c, mid + 46, y + 17, r2, 4);
  fmtPrice3(v.dayLow, val, sizeof val);
  strcat(val, " €");
  drawText(c, B22, mid + 46, y + 40, val, BLACK);
}

static void leftColumn(Canvas &c, const MainView &v) {
  fuelBar(c, v);
  if (!v.hasData || v.nStations == 0) {
    int cx = (L + R) / 2, cy = 210;
    c.roundRect(L, 106, R - L, 222, 10, BLACK, 1);
    if (!v.hasData) {
      drawText(c, B22, cx, cy, "Noch keine Preisdaten", BLACK, CENTER);
      drawText(c, R15, cx, cy + 30, v.statusNote[0] ? v.statusNote : "Die erste Abfrage folgt in Kürze.", BLACK,
               CENTER);
    } else {
      char buf[48];
      snprintf(buf, sizeof buf, "im Umkreis von %d km", v.radiusKm);
      drawText(c, B22, cx, cy, "Keine geöffnete Tankstelle", BLACK, CENTER);
      drawText(c, R17, cx, cy + 30, buf, BLACK, CENTER);
    }
  } else {
    char save[80];
    if (!saveText(v, save, sizeof save)) save[0] = 0;
    gView = &v;
    int rows = v.nTransit ? (v.transitBig ? 2 : 3) : 4;
    int y = 106, n = v.nStations < rows ? v.nStations : rows;
    for (int i = 0; i < n; i++) {
      stationRow(c, y, v.st[i], i == 0, priceColor(v, i), save);
      y += i == 0 ? 76 : 50;
      if (i > 0 && i < n - 1) c.hline(L + 14, y - 2, R - L - 28, BLACK);
    }
  }
  // Bus und Bahn an Stelle von Platz 4 (y 282–330)
  if (v.nTransit && v.transitBig) {
    // groß: an Stelle von Platz 3 und 4 (y 234–330), je Verbindung 46 px
    c.roundRect(L, 234, R - L, 96, 10, BLACK, 1);
    int nt = v.nTransit < 2 ? v.nTransit : 2;
    int top = nt == 1 ? 257 : 236;
    for (int k = 0; k < nt; k++) {
      int t = top + k * 46;
      if (k) c.hline(L + 40, t + 1, R - L - 54, BLACK);
      transitBigLine(c, v.tr[k], L + 8, R - 10, t + 18, t + 41, B15, B22, B14, 20, transitPrefixW(v, B14));
    }
  } else if (v.nTransit) {
    c.roundRect(L, 282, R - L, 48, 10, BLACK, 1);
    for (int k = 0; k < v.nTransit && k < 2; k++)
      transitLine(c, v.tr[k], L + 8, R - 10, 301 + k * 21, R13, B15, B12, 17);
  }
  if (v.hasCz) czRow(c, v);
  if (v.hasData) tipStrip(c, v);
  if (v.hasData && v.nOpen > 0) infoCard(c, v);
}

static void weatherCard(Canvas &c, const MainView &v) {
  const int y = 56, h = 200;
  c.fillRoundRect(WX, y, WR - WX, h, 12, BLUE);
  int cx = (WX + WR) / 2;
  if (!v.hasWeather) {
    drawText(c, B20, cx, y + 80, "Wetter", WHITE, CENTER);
    drawText(c, R14, cx, y + 104, "noch keine Daten", WHITE, CENTER);
    return;
  }
  bool ice = v.ice != 0;
  drawWeatherIcon(c, WX + 64, ice ? y + 50 : y + 56, ice ? 84 : 92, v.codeNow, v.isDay, WHITE);
  char buf[16];
  fmtTemp(v.tempNow, buf, sizeof buf);
  drawText(c, N72, WR - 14, ice ? y + 80 : y + 86, buf, WHITE, RIGHT);
  char fit[64];
  if (ice) {
    // Beschreibung, darunter rote Pille mit Warnsymbol
    fitText(B17, weatherText(v.codeNow, v.isDay), WR - WX - 20, fit, sizeof fit);
    drawText(c, B17, cx, y + 103, fit, WHITE, CENTER);
    int pw = textWidth(B14, v.iceText) + 34;
    int px = cx - pw / 2;
    c.fillRoundRect(px, y + 109, pw, 22, 11, RED);
    warnIcon(c, px + 15, y + 120, WHITE, RED);
    drawText(c, B14, px + 28, y + 125, v.iceText, WHITE);
  } else {
    fitText(B20, weatherText(v.codeNow, v.isDay), WR - WX - 20, fit, sizeof fit);
    drawText(c, B20, cx, y + 120, fit, WHITE, CENTER);
  }

  // weiße Leiste: Min · Max · Regen
  int sx = WX + 6, sw = WR - WX - 12, sy = y + 134, sh = 60;
  c.fillRoundRect(sx, sy, sw, sh, 9, WHITE);
  int colW = sw / 3;
  char mn[12], mx[12], rp[12];
  fmtTemp(v.tmin, mn, sizeof mn);
  fmtTemp(v.tmax, mx, sizeof mx);
  snprintf(rp, sizeof rp, "%d %%", v.rainProb);
  const char *lab[3] = {"Min.", "Max.", "Regen"};
  const char *val[3] = {mn, mx, rp};
  Color col[3] = {BLUE, RED, BLUE};
  for (int i = 0; i < 3; i++) {
    int x0 = sx + i * colW;
    if (i) c.vline(x0, sy + 10, sh - 20, BLACK);
    if (i < 2) thermoIcon(c, x0 + 18, sy + 30, col[i]);
    else dropIcon(c, x0 + 18, sy + 30, col[i]);
    drawText(c, R12, x0 + 33, sy + 24, lab[i], BLACK);
    drawText(c, B17, x0 + 33, sy + 46, val[i], col[i]);
  }
}

static void forecast(Canvas &c, const MainView &v, int y, int h) {
  if (!v.hasWeather) return;
  const int gap = 7;
  bool low = h < 80;  // flache Kacheln, wenn die Fahrtkachel Platz braucht
  int w = (WR - WX - 2 * gap) / 3;
  for (int i = 0; i < 3; i++) {
    int x0 = WX + i * (w + gap), cx = x0 + w / 2;
    c.roundRect(x0, y, w, h, 10, BLACK, 1);
    drawText(c, B15, cx, y + (low ? 16 : 21), cal::WEEKDAY_SHORT[v.fc[i].wday], BLACK, CENTER);
    drawWeatherIcon(c, cx, y + (low ? 31 : 47), low ? 24 : 38, v.fc[i].code, true);
    char a[12], b[12];
    fmtTemp(v.fc[i].tmin, a, sizeof a);
    fmtTemp(v.fc[i].tmax, b, sizeof b);
    Run r[] = {{&B14, a, BLUE}, {&R14, " / ", BLACK}, {&B14, b, RED}};
    drawRuns(c, cx, y + h - 9, r, 3, CENTER);
  }
}

static void tripTile(Canvas &c, const MainView &v, int y, int h) {
  c.roundRect(WX, y, WR - WX, h, 10, BLUE, 2);
  int base = v.nTrips == 2 ? y + 19 : y + h / 2 + 5;
  for (int k = 0; k < v.nTrips; k++) tripLine(c, v, k, WX + 12, WR - 12, base + k * 18, R14, B14);
}

static void infoTile(Canvas &c, const MainView &v, int y, int h) {
  c.roundRect(WX, y, WR - WX, h, 10, BLACK, 1);
  bool low = h < 80;
  int p = low ? 22 : 28, b0 = low ? 20 : 25;  // Zeilenabstand, erste Grundlinie
  int ix = WX + 18, tx = WX + 34;
  if (v.hasSun) {
    sun(c, ix, y + b0 - 5, low ? 4 : 5);
    char a[8], b[8];
    snprintf(a, sizeof a, "%02d:%02d", v.sunriseH, v.sunriseM);
    snprintf(b, sizeof b, "%02d:%02d", v.sunsetH, v.sunsetM);
    Run r[] = {{&R13, "Aufgang ", BLACK}, {&B13, a, BLACK}, {&R13, " · Untergang ", BLACK}, {&B13, b, BLACK}};
    drawRuns(c, tx, y + b0, r, 4);
  }
  if (v.hasRoom) {
    houseIcon(c, ix, y + b0 + p - 2, BLACK);
    char t[16], hm[24];
    snprintf(t, sizeof t, "%.1f°", v.roomT);
    for (char *q = t; *q; q++)
      if (*q == '.') *q = ',';
    snprintf(hm, sizeof hm, " · %d %% Feuchte", (int)lroundf(v.roomH));
    Run r[] = {{&R13, "Raum ", BLACK}, {&B13, t, BLACK}, {&R13, hm, BLACK}};
    drawRuns(c, tx, y + b0 + p, r, 3);
  }
  if (v.hasNext || v.nightEnabled) {
    clockIcon(c, ix, y + b0 + 2 * p - 5, BLACK);
    char nx[16] = "", np[40] = "", f[8], t[8];
    if (v.hasNext) snprintf(nx, sizeof nx, "~%02d:%02d", v.nextH, v.nextM);
    if (v.nightEnabled) {
      fmtTime(v.nightFromH, v.nightFromM, f, sizeof f);
      fmtTime(v.nightToH, v.nightToM, t, sizeof t);
      snprintf(np, sizeof np, "%sNachtpause %s–%s", v.hasNext ? " · " : "", f, t);
    }
    Run r[] = {{&R13, v.hasNext ? "Nächstes " : "", BLACK}, {&B13, nx, BLACK}, {&R13, np, BLACK}};
    if (runsWidth(r, 3) > WR - 8 - tx && v.nightEnabled)  // zu breit: "Nacht" statt "Nachtpause"
      snprintf(np, sizeof np, "%sNacht %s–%s", v.hasNext ? " · " : "", f, t);
    drawRuns(c, tx, y + b0 + 2 * p, r, 3);
  }
}

static void footer(Canvas &c, const MainView &v) {
  // Akku, WLAN und Uhrzeit stehen in der Kopfleiste, hier nur Quellen und Hinweis
  const int base = 472;
  const char *src = v.radarPage ? "Radar: Deutscher Wetterdienst (über Bright Sky) · Karte: DWD, © OpenStreetMap-Mitwirkende" : v.tvPage ? "TV-Programm: MagentaTV" : v.nTransit ? (v.hasCz ? "Daten: Tankerkönig (MTS-K) · Tank ONO · Open-Meteo.com · VVO"
                                           : "Daten: Tankerkönig (MTS-K) · Open-Meteo.com · VVO")
                               : (v.hasCz ? "Daten: Tankerkönig (MTS-K) · Tank ONO · Open-Meteo.com"
                                          : "Daten: Tankerkönig (MTS-K) · Open-Meteo.com");
  drawText(c, R11, 12, base, src, BLACK);
  bool low = v.batteryPct >= 0 && v.batteryPct < 15;
  const char *note = v.statusNote;
  if (low && !note[0]) note = "Akku fast leer – bitte laden";
  if (note[0] && v.hasData) {
    char fit[64];
    fitText(B13, note, 420, fit, sizeof fit);
    drawText(c, B13, WR, base + 1, fit, (v.noteError || low) ? RED : BLUE, RIGHT);
  }
}

}  // namespace modern

void renderMainModern(Canvas &c, const MainView &v) {
  c.clear(WHITE);
  modern::header(c, v);
  if (v.radarPage) {
    radarBody(c, v, 52, 458);
    modern::footer(c, v);
    return;
  }
  if (v.tvPage) {
    tvBody(c, v, 52, 458);
    modern::footer(c, v);
    return;
  }
  modern::leftColumn(c, v);
  modern::weatherCard(c, v);
  if (v.nTrips) {
    // mit Fahrtwetter: Vorschau flacher, darunter die Fahrtkachel, Infokachel kompakt
    modern::forecast(c, v, 262, 64);
    modern::tripTile(c, v, 332, v.nTrips == 2 ? 44 : 30);
    int iy = v.nTrips == 2 ? 382 : 368;
    modern::infoTile(c, v, iy, 452 - iy);
  } else {
    modern::forecast(c, v, 262, 90);
    modern::infoTile(c, v, 358, 94);
  }
  modern::footer(c, v);
}

// ---------------------------------------------------------------- weitere Bildschirme

static void titleBar(Canvas &c, const char *title, const char *right) {
  c.fillRect(0, 0, Canvas::W, 56, BLACK);
  drawText(c, B22, 20, 36, title, WHITE);
  if (right) drawText(c, R14, Canvas::W - 20, 34, right, WHITE, RIGHT);
}

static void stepCircle(Canvas &c, int cx, int cy, int n, Color col) {
  c.fillCircle(cx, cy, 16, col);
  char b[4];
  snprintf(b, sizeof b, "%d", n);
  drawText(c, B20, cx, cy + capHeight(B20) / 2, b, WHITE, CENTER);
}

void renderSetup(Canvas &c, const SetupView &v) {
  c.clear(WHITE);
  char ver[32];
  snprintf(ver, sizeof ver, "Version %s", v.version);
  titleBar(c, v.title, ver);
  int y = 92;
  if (v.reason[0]) {
    drawWrapped(c, R17, 30, y, 470, 22, v.reason, BLACK, 2);
    y += 40;
  }
  char buf[160];
  stepCircle(c, 46, y + 10, 1, GREEN);
  drawText(c, B17, 76, y + 8, "Mit dem Handy ins Einrichtungs-WLAN", BLACK);
  snprintf(buf, sizeof buf, "QR-Code scannen oder WLAN „%s“ wählen", v.ssid);
  drawWrapped(c, R15, 76, y + 30, 440, 20, buf, BLACK, 2);
  if (v.password[0]) {
    Run r[] = {{&R15, "Passwort: ", BLACK}, {&B17, v.password, BLACK}};
    drawRuns(c, 76, y + 54, r, 2);
  }
  y += 92;
  stepCircle(c, 46, y + 10, 2, GREEN);
  drawText(c, B17, 76, y + 8, "Einrichtungsseite öffnet sich von selbst", BLACK);
  Run r2[] = {{&R15, "Falls nicht: ", BLACK}, {&B15, "http://192.168.4.1", BLUE}};
  drawRuns(c, 76, y + 30, r2, 2);
  y += 72;
  stepCircle(c, 46, y + 10, 3, GREEN);
  drawText(c, B17, 76, y + 8, v.gift ? "Eigenes WLAN auswählen – fertig!" : "Einstellungen ausfüllen und speichern",
           BLACK);
  drawWrapped(c, R15, 76, y + 30, 440, 20,
              v.gift ? "Alles andere ist schon eingestellt." : "Danach lädt das Display die ersten Preise.", BLACK, 2);

  char qr[200];
  wifiQrText(v.ssid, v.password, qr, sizeof qr);
  c.rect(548, 100, 220, 220, BLACK, 2);
  drawQR(c, 552, 104, 212, qr);
  drawText(c, R15, 658, 344, "WLAN-QR-Code", BLACK, CENTER);

  c.hline(0, 446, Canvas::W, BLACK);
  drawText(c, R12, 20, 467, "Papas Spritmonitor", BLACK);
  drawText(c, R12, Canvas::W - 20, 467, "Das Einrichtungs-WLAN schaltet sich nach 10 Minuten ab.", BLACK, RIGHT);
}

static void candyStripe(Canvas &c, int y, int h) {
  for (int yy = y; yy < y + h; yy++)
    for (int x = 0; x < Canvas::W; x++) c.setPixel(x, yy, (((x + yy) / 14) % 2) ? GREEN : RED);
}

void renderGift(Canvas &c, const GiftView &v) {
  c.clear(WHITE);
  candyStripe(c, 0, 14);
  candyStripe(c, Canvas::H - 14, 14);
  drawStar(c, 54, 62, 26);
  drawStar(c, Canvas::W - 54, 62, 26);

  drawText(c, B46, Canvas::W / 2, 82, v.line1, RED, CENTER);
  // Zeile 2 mit hervorgehobenem "Spritmonitor"
  const char *hl = strstr(v.line2, "Spritmonitor");
  if (hl) {
    char a[96], b[96];
    size_t la = hl - v.line2;
    memcpy(a, v.line2, la);
    a[la] = 0;
    snprintf(b, sizeof b, "%s", hl + strlen("Spritmonitor"));
    Run r[] = {{&R22, a, BLACK}, {&B22, "Spritmonitor", GREEN}, {&R22, b, BLACK}};
    drawRuns(c, Canvas::W / 2, 120, r, 3, CENTER);
  } else {
    drawText(c, R22, Canvas::W / 2, 120, v.line2, BLACK, CENTER);
  }

  drawText(c, B22, 40, 166, "So geht's los:", BLACK);
  int y = 184;
  const int TW = 436;
  char buf[200];
  stepCircle(c, 58, y + 12, 1, GREEN);
  int n = drawWrapped(c, B17, 88, y + 10, TW, 21, v.switchHint, BLACK, 2);
  int n2 = drawWrapped(c, R15, 88, y + 10 + n * 21 + 1, TW, 19, "Das Display öffnet sein Einrichtungs-WLAN.", BLACK, 2);
  y += 14 + n * 21 + n2 * 19 + 18;
  stepCircle(c, 58, y + 12, 2, GREEN);
  drawText(c, B17, 88, y + 10, "QR-Code mit der Handykamera scannen", BLACK);
  snprintf(buf, sizeof buf, "oder WLAN „%s“ von Hand wählen, Passwort: %s", v.ssid, v.password);
  n = drawWrapped(c, R15, 88, y + 31, TW, 19, buf, BLACK, 2);
  y += 14 + 21 + n * 19 + 18;
  stepCircle(c, 58, y + 12, 3, GREEN);
  drawText(c, B17, 88, y + 10, "Eigenes WLAN auswählen – fertig!", BLACK);
  drawWrapped(c, R15, 88, y + 31, TW, 19,
              "Die Einrichtungsseite öffnet sich von selbst. Falls nicht: http://192.168.4.1", BLACK, 2);

  char qr[200];
  wifiQrText(v.ssid, v.password, qr, sizeof qr);
  c.rect(548, 154, 214, 214, BLACK, 2);
  drawQR(c, 551, 157, 208, qr);
  drawText(c, R15, 655, 390, "WLAN-QR-Code", BLACK, CENTER);

  drawText(c, B17, Canvas::W / 2, 450, "Alles andere ist schon eingestellt. Viel Spaß beim günstigen Tanken wünscht dir Nino!", BLUE,
           CENTER);
}

void renderMaintenance(Canvas &c, const MaintenanceView &v) {
  c.clear(WHITE);
  char ver[32];
  snprintf(ver, sizeof ver, "Version %s", v.version);
  titleBar(c, "Wartungsmodus", ver);
  drawText(c, R17, 30, 100, "Einstellungen und Updates auf der Webseite des Displays:", BLACK);
  char url[64];
  snprintf(url, sizeof url, "http://%s", v.mdns);
  drawText(c, B28, 30, 150, url, BLUE);
  char ipUrl[40];
  snprintf(ipUrl, sizeof ipUrl, "http://%s", v.ip);
  Run r[] = {{&R17, "oder ", BLACK}, {&B20, ipUrl, BLUE}};
  drawRuns(c, 30, 186, r, 2);
  drawWrapped(c, R15, 30, 240, 470, 20,
              "Das Handy muss dafür im selben WLAN sein. Einfach den QR-Code rechts mit der Handykamera scannen.",
              BLACK, 3);
  char buf[96];
  snprintf(buf, sizeof buf, "Das Display bleibt ca. %d Minuten wach und zeigt danach wieder die Preise.", v.minutes);
  drawWrapped(c, R15, 30, 320, 470, 20, buf, BLACK, 3);

  c.rect(548, 90, 220, 220, BLACK, 2);
  drawQR(c, 552, 94, 212, ipUrl);
  drawText(c, R15, 658, 334, "Webseite öffnen", BLACK, CENTER);

  c.hline(0, 446, Canvas::W, BLACK);
  drawText(c, R12, 20, 467, "Papas Spritmonitor", BLACK);
}

void renderGiftConfirm(Canvas &c) {
  c.clear(WHITE);
  candyStripe(c, 0, 14);
  candyStripe(c, Canvas::H - 14, 14);
  drawText(c, B28, Canvas::W / 2, 150, "Geschenkmodus aktivieren?", BLACK, CENTER);
  c.fillRoundRect(150, 200, 500, 80, 14, GREEN);
  drawText(c, B28, Canvas::W / 2, 251, "Grüne Taste drücken", WHITE, CENTER);
  drawText(c, R17, Canvas::W / 2, 330, "zum Bestätigen innerhalb von 30 Sekunden.", BLACK, CENTER);
  drawText(c, R17, Canvas::W / 2, 360, "Ohne Tastendruck wird abgebrochen, nichts wird gelöscht.", BLACK, CENTER);
}

// ---------------------------------------------------------------- Sonderseite Weihnachten

// Schneeflocke: sechs Arme mit kleinen Ästen
static void snowflake(Canvas &c, int cx, int cy, int r, Color col) {
  for (int k = 0; k < 6; k++) {
    float a = k * (float)M_PI / 3;
    float ex = cx + r * cosf(a), ey = cy + r * sinf(a);
    c.line(cx, cy, ex, ey, 1.6f, col);
    if (r >= 8) {
      float bx = cx + r * 0.6f * cosf(a), by = cy + r * 0.6f * sinf(a), b = r * 0.32f;
      c.line(bx, by, bx + b * cosf(a + 0.8f), by + b * sinf(a + 0.8f), 1.6f, col);
      c.line(bx, by, bx + b * cosf(a - 0.8f), by + b * sinf(a - 0.8f), 1.6f, col);
    }
  }
}

static void bauble(Canvas &c, int cx, int cy, int r, Color col) {
  c.fillCircle(cx, cy, r + 2, BLACK);
  c.fillCircle(cx, cy, r, col);
  c.fillRect(cx - r / 3, cy - r - 5, 2 * (r / 3) + 1, 5, BLACK);  // Kappe
  c.fillCircle(cx - r / 3, cy - r / 3, r / 4 > 1 ? r / 4 : 1, WHITE);  // Glanz
}

static void giftBox(Canvas &c, int x, int y, int w, int h, Color box, Color ribbon) {
  c.fillRect(x - 2, y - 2, w + 4, h + 4, BLACK);
  c.fillRect(x, y, w, h, box);
  c.fillRect(x + w / 2 - 5, y, 10, h, ribbon);
  c.fillRect(x, y + h / 3 - 4, w, 8, ribbon);
  // Schleife
  c.fillTriangle(x + w / 2, y - 1, x + w / 2 - 18, y - 14, x + w / 2 - 18, y + 6, ribbon);
  c.fillTriangle(x + w / 2, y - 1, x + w / 2 + 18, y - 14, x + w / 2 + 18, y + 6, ribbon);
  c.fillCircle(x + w / 2, y - 1, 5, ribbon);
}

// Tannenbaum aus drei Etagen mit schwarzem Rand
static void xmasTree(Canvas &c, int cx, int top, int H, Color col) {
  int h = H / 3;
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < 3; i++) {
      int y0 = top + i * h * 3 / 4, y1 = y0 + h + h / 3;
      int w = (int)(H * (0.26f + 0.12f * i));
      if (pass == 0) c.fillTriangle(cx, y0 - 2, cx - w - 2, y1 + 2, cx + w + 2, y1 + 2, BLACK);
      else c.fillTriangle(cx, y0, cx - w, y1, cx + w, y1, col);
    }
}

void renderXmas(Canvas &c, int year) {
  c.clear(WHITE);
  // Schnee im Hintergrund
  static const int16_t fl[][3] = {{340, 40, 10}, {470, 70, 7},  {610, 34, 12}, {740, 60, 9},
                                  {760, 200, 7}, {40, 60, 9},   {300, 300, 7}, {760, 330, 10},
                                  {420, 420, 8}, {650, 440, 7}, {30, 250, 7},  {330, 440, 9}};
  for (auto &f : fl) snowflake(c, f[0], f[1], f[2], BLUE);
  // Baum mit Girlanden, Kugeln und Stern
  const int cx = 165;
  xmasTree(c, cx, 70, 300, GREEN);
  c.fillRect(cx - 18, 352, 36, 48, BLACK);
  c.line(cx - 50, 150, cx + 60, 175, 3, YELLOW);
  c.line(cx - 85, 240, cx + 90, 262, 3, YELLOW);
  c.line(cx - 115, 330, cx + 120, 350, 3, YELLOW);
  bauble(c, cx - 20, 190, 9, RED);
  bauble(c, cx + 40, 215, 9, BLUE);
  bauble(c, cx - 60, 285, 10, YELLOW);
  bauble(c, cx + 25, 300, 10, RED);
  bauble(c, cx + 85, 320, 9, BLUE);
  bauble(c, cx - 95, 355, 9, RED);
  bauble(c, cx + 5, 130, 8, YELLOW);
  drawStar(c, cx, 62, 26);
  // Geschenke
  giftBox(c, 52, 398, 72, 54, RED, YELLOW);
  giftBox(c, 208, 410, 62, 42, BLUE, RED);
  giftBox(c, 140, 422, 50, 30, YELLOW, GREEN);
  c.fillRect(0, 454, Canvas::W, 26, BLUE);
  // Gruß
  const int tx = 560;
  drawText(c, X72, tx, 160, "Frohe", RED, CENTER);
  drawText(c, X60, tx, 232, "Weihnachten!", RED, CENTER);
  c.fillRect(tx - 120, 262, 240, 4, GREEN);
  drawText(c, B22, tx, 312, "Lieber Papa,", BLACK, CENTER);
  drawText(c, R22, tx, 344, "ich wünsche dir ein schönes Fest", BLACK, CENTER);
  drawText(c, R22, tx, 374, "und erholsame Feiertage!", BLACK, CENTER);
  drawText(c, B22, tx, 418, "Dein Nino", BLUE, CENTER);
  char y[24];
  snprintf(y, sizeof y, "Heiligabend %d", year);
  drawText(c, B17, Canvas::W / 2, 473, y, WHITE, CENTER);
}

// ---------------------------------------------------------------- Sonderseite Neujahr

// Feuerwerk: Strahlen um einen Mittelpunkt, Punkte an den Enden
static void burst(Canvas &c, int cx, int cy, int r, int n, Color col, Color tip) {
  for (int k = 0; k < n; k++) {
    float a = k * 2 * (float)M_PI / n;
    c.line(cx + r * 0.3f * cosf(a), cy + r * 0.3f * sinf(a), cx + r * 0.85f * cosf(a), cy + r * 0.85f * sinf(a), 2.2f,
           col);
    c.fillCircle((int)lroundf(cx + r * cosf(a)), (int)lroundf(cy + r * sinf(a)), 2, tip);
  }
  c.fillCircle(cx, cy, 3, tip);
}

// Rakete mit Flamme und Funkenschweif; (x, y) = Spitze, tilt in Grad (0 = senkrecht nach oben)
static void rocket(Canvas &c, int x, int y, float tilt, Color body, int trail) {
  float a = tilt * (float)M_PI / 180, ca = cosf(a), sa = sinf(a);
  const float k = 1.3f;                                  // Größe
  auto P = [&](float px, float py, int &ox, int &oy) {  // lokal: py wächst nach unten (zum Schweif)
    px *= k;
    py *= k;
    ox = (int)lroundf(x + px * ca - py * sa);
    oy = (int)lroundf(y + px * sa + py * ca);
  };
  int ax, ay, bx, by, cx2, cy2;
  // Funkenschweif: Punkte, die nach hinten kleiner werden und leicht pendeln
  for (int i = 0; i < trail / 9; i++) {
    float d = 58 + i * 9, w = ((i * 7) % 5 - 2) * 1.6f;
    P(w, d, ax, ay);
    int r = 3 - i * 3 / (trail / 9 + 1);
    c.fillCircle(ax, ay, r > 0 ? r + 1 : 1, (i % 3 == 1) ? RED : YELLOW);
  }
  // Flamme
  P(-6, 40, ax, ay);
  P(6, 40, bx, by);
  P(0, 60, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, YELLOW);
  P(-3, 40, ax, ay);
  P(3, 40, bx, by);
  P(0, 51, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, RED);
  // Leitwerk
  P(-7, 28, ax, ay);
  P(-15, 42, bx, by);
  P(-7, 40, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, BLACK);
  P(7, 28, ax, ay);
  P(15, 42, bx, by);
  P(7, 40, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, BLACK);
  // Körper mit Rand und Ring
  P(0, 13, ax, ay);
  P(0, 39, bx, by);
  c.line(ax, ay, bx, by, 20, BLACK);
  c.line(ax, ay, bx, by, 14, body);
  P(-6, 24, ax, ay);
  P(6, 24, bx, by);
  c.line(ax, ay, bx, by, 3, WHITE);
  // Spitze
  P(-8, 14, ax, ay);
  P(8, 14, bx, by);
  P(0, -2, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, BLACK);
  P(-5, 13, ax, ay);
  P(5, 13, bx, by);
  P(0, 2, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, body == RED ? YELLOW : RED);
}

// Sektglas: Kelch, Stiel, Fuß; (x, y) = unteres Ende des Kelchs, tilt in Grad
static void champagneGlass(Canvas &c, int x, int y, float tilt, Color drink) {
  float a = tilt * (float)M_PI / 180, ca = cosf(a), sa = sinf(a);
  auto P = [&](float px, float py, int &ox, int &oy) {
    ox = (int)lroundf(x + px * ca - py * sa);
    oy = (int)lroundf(y + px * sa + py * ca);
  };
  int ax, ay, bx, by, cx2, cy2;
  P(-27, -82, ax, ay);
  P(27, -82, bx, by);
  P(0, 2, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, BLACK);
  P(-23, -78, ax, ay);
  P(23, -78, bx, by);
  P(0, -5, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, WHITE);
  P(-17, -58, ax, ay);
  P(17, -58, bx, by);
  P(0, -6, cx2, cy2);
  c.fillTriangle(ax, ay, bx, by, cx2, cy2, drink);
  P(0, 0, ax, ay);
  P(0, 48, bx, by);
  c.line(ax, ay, bx, by, 4, BLACK);
  P(-22, 50, ax, ay);
  P(22, 50, bx, by);
  c.line(ax, ay, bx, by, 5, BLACK);
}

void renderNewYear(Canvas &c, int year) {
  c.clear(WHITE);
  c.fillRect(0, 0, Canvas::W, 12, BLUE);
  c.fillRect(0, Canvas::H - 12, Canvas::W, 12, BLUE);
  // Raketen steigen auf, oben explodiert das Feuerwerk
  burst(c, 92, 58, 34, 12, RED, YELLOW);
  burst(c, 318, 52, 30, 10, BLUE, YELLOW);
  burst(c, 742, 66, 36, 12, GREEN, YELLOW);
  rocket(c, 48, 140, 10, RED, 100);
  rocket(c, 345, 128, -12, BLUE, 90);
  rocket(c, 756, 180, -6, GREEN, 110);
  // zwei Gläser stoßen an, dazwischen Funken
  champagneGlass(c, 146, 330, 16, YELLOW);
  champagneGlass(c, 244, 330, -16, YELLOW);
  burst(c, 195, 202, 30, 10, RED, YELLOW);
  drawStar(c, 80, 430, 12);
  drawStar(c, 320, 434, 12);
  drawStar(c, 760, 420, 10);
  // Gruß
  const int tx = 575;
  char y[8];
  snprintf(y, sizeof y, "%d", year);
  drawText(c, X72, tx, 130, "Frohes", RED, CENTER);
  drawText(c, X60, tx, 198, "neues Jahr!", RED, CENTER);
  drawText(c, X72, tx, 288, y, BLUE, CENTER);
  c.fillRect(tx - 110, 310, 220, 4, YELLOW);
  drawText(c, R20, tx, 350, "Lieber Papa, alles Gute, Gesundheit", BLACK, CENTER);
  drawText(c, R20, tx, 378, "und viel Glück im neuen Jahr!", BLACK, CENTER);
  drawText(c, B22, tx, 420, "Dein Nino", GREEN, CENTER);
}

void renderMessage(Canvas &c, const char *title, const char *line1, const char *line2) {
  c.clear(WHITE);
  c.fillRect(0, 0, Canvas::W, 14, GREEN);
  c.fillRect(0, Canvas::H - 14, Canvas::W, 14, GREEN);
  drawText(c, B46, Canvas::W / 2, 200, title, BLACK, CENTER);
  if (line1 && *line1) drawText(c, R22, Canvas::W / 2, 260, line1, BLACK, CENTER);
  if (line2 && *line2) drawText(c, R17, Canvas::W / 2, 300, line2, BLACK, CENTER);
}

}  // namespace ui
