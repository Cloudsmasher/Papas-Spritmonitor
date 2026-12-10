#include "render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "calendar.h"
#include "fonts.h"
#include "qrcodegen.h"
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

void drawWeatherIcon(Canvas &c, int cx, int cy, int s, int code, bool isDay) {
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
    raindrops(c, fx - fs * 0.10f, ccy, fs * 0.7f, 2, BLUE, false);
  } else if (snow) {
    float r = fs * 0.07f;
    flake(c, fx - fs * 0.20f, ccy + fs * 0.38f, r, BLUE);
    flake(c, fx + fs * 0.00f, ccy + fs * 0.46f, r, BLUE);
    flake(c, fx + fs * 0.20f, ccy + fs * 0.38f, r, BLUE);
  } else if (freezing) {
    raindrops(c, fx - fs * 0.08f, ccy, fs, 2, BLUE, drizzle);
    flake(c, fx + fs * 0.20f, ccy + fs * 0.40f, fs * 0.07f, BLUE);
  } else {
    int n = (code == 65 || code == 82) ? 4 : 3;
    raindrops(c, fx, ccy, fs, n, BLUE, drizzle);
  }
}

// ---------------------------------------------------------------- Hauptanzeige

static const int LX = 12, LR = 522;   // linke Spalte
static const int RX = 550, RR = 786;  // rechte Spalte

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
    rightEdge = drawText(c, R14, bx - 6, 34, buf, v.batteryPct < 15 ? RED : WHITE, RIGHT);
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

  // Feiertags-Badge in der Mitte des freien Bereichs
  const char *name;
  int in;
  if (cal::nextHolidaySachsen(v.year, v.month, v.day, 7, name, in)) {
    if (in == 0) snprintf(buf, sizeof buf, "Heute: %s", name);
    else if (in == 1) snprintf(buf, sizeof buf, "%s morgen", name);
    else snprintf(buf, sizeof buf, "%s in %d Tagen", name, in);
    int left = x + 16, avail = rightEdge - left;
    int bw = avail < 236 ? avail : 236;
    int tw = textWidth(B14, buf);
    if (tw + 20 > bw) bw = tw + 20 <= avail ? tw + 20 : avail;
    if (bw > 60) {
      int bxx = left + (avail - bw) / 2;
      c.fillRoundRect(bxx, 14, bw, 28, 7, YELLOW);
      char fit[96];
      fitText(B14, buf, bw - 14, fit, sizeof fit);
      drawText(c, B14, bxx + bw / 2, 33, fit, BLACK, CENTER);
    }
  }
}

static void stationRow(Canvas &c, int y, int rank, const StationView &s, bool first, Color priceCol) {
  char buf[96], fit[96];
  if (first) {
    int h = 76;
    c.rect(LX, y, LR - LX, h, GREEN, 4);
    c.fillRect(LX, y, 44, h, GREEN);
    snprintf(buf, sizeof buf, "%d", rank);
    drawText(c, B28, LX + 22, y + h / 2 + capHeight(B28) / 2, buf, WHITE, CENTER);
    int nx = LX + 56;
    fitText(B20, s.name, 252, fit, sizeof fit);
    drawText(c, B20, nx, y + 32, fit, BLACK);
    snprintf(buf, sizeof buf, "%s · %.1f km", s.street, s.distKm);
    for (char *q = buf; *q; q++)
      if (*q == '.' && q > buf && q[-1] >= '0' && q[-1] <= '9' && q[1] >= '0' && q[1] <= '9') *q = ',';
    fitText(R14, buf, 252, fit, sizeof fit);
    drawText(c, R14, nx, y + 56, fit, BLACK);
    drawPrice(c, LR - 46, y + 56, s.price, N44, N24, priceCol);
    if (s.hasTrend) trendArrow(c, LR - 24, y + h / 2, 18, s.trend);
    return;
  }
  int h = 60;
  snprintf(buf, sizeof buf, "%d", rank);
  drawText(c, B22, LX + 22, y + h / 2 + capHeight(B22) / 2, buf, BLACK, CENTER);
  int nx = LX + 56;
  fitText(B19, s.name, 270, fit, sizeof fit);
  drawText(c, B19, nx, y + 25, fit, BLACK);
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

static void leftColumn(Canvas &c, const MainView &v) {
  char buf[128];
  // Unterüberschrift
  snprintf(buf, sizeof buf, " · %d km um %s", v.radiusKm, v.place);
  char fit[128];
  int wLabel = textWidth(B17, fuelLabel(v.fuel));
  char openTxt[40];
  snprintf(openTxt, sizeof openTxt, "%d %s offen", v.nOpen, v.nOpen == 1 ? "Station" : "Stationen");
  int wOpen = v.hasData ? textWidth(R13, openTxt) + 14 : 0;
  fitText(R15, buf, LR - LX - wLabel - wOpen - 12, fit, sizeof fit);
  int x = drawText(c, B17, LX, 84, fuelLabel(v.fuel), BLACK);
  drawText(c, R15, x, 84, fit, BLACK);
  if (v.hasData) {
    drawText(c, R13, LR, 83, openTxt, GREEN, RIGHT);
    c.fillCircle(LR - textWidth(R13, openTxt) - 9, 78, 4, GREEN);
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
    // Farben: günstigster grün, teuerster der angezeigten rot
    float maxP = 0;
    for (int i = 0; i < v.nStations; i++)
      if (v.st[i].price > maxP) maxP = v.st[i].price;
    float minP = v.st[0].price;
    int y = 98;
    for (int i = 0; i < v.nStations; i++) {
      const StationView &s = v.st[i];
      Color pc = BLACK;
      if (fabsf(s.price - minP) < 0.0005f) pc = GREEN;
      else if (v.nStations > 1 && fabsf(s.price - maxP) < 0.0005f) pc = RED;
      stationRow(c, y, i + 1, s, i == 0, pc);
      y += i == 0 ? 78 : 60;
      if (i > 0 && i < v.nStations - 1) c.hline(LX + 8, y - 1, LR - LX - 8, BLACK);
    }
  }

  // Tschechien-Zeile (feste Position, die Liste rückt nicht nach)
  if (v.hasCz) czRow(c, v, 356);

  // Gelbe Infoleiste
  if (v.hasData && v.nOpen > 0) {
    int y0 = 390;
    c.fillRoundRect(LX, y0, LR - LX, 52, 6, YELLOW);
    char avg[16], span[16];
    fmtPrice3(v.avg, avg, sizeof avg);
    strcat(avg, " €");
    snprintf(span, sizeof span, "%d ct", (int)lroundf(v.spanCt));
    Run r1[] = {{&R14, "Ø Umkreis ", BLACK}, {&B14, avg, BLACK}, {&R14, "  ·  Spanne ", BLACK}, {&B14, span, BLACK}};
    drawRuns(c, LX + 12, y0 + 21, r1, 4);
    if (v.hasDayLow) {
      char low[16], at[32], nm[64];
      fmtPrice3(v.dayLow, low, sizeof low);
      strcat(low, " €");
      snprintf(at, sizeof at, " um %02d:%02d  ·  ", v.dayLowHour, v.dayLowMin);
      int used = textWidth(R14, "Tagestief ") + textWidth(B14, low) + textWidth(R14, at);
      fitText(R14, v.dayLowName, LR - LX - 24 - used, nm, sizeof nm);
      Run r2[] = {{&R14, "Tagestief ", BLACK}, {&B14, low, BLACK}, {&R14, at, BLACK}, {&R14, nm, BLACK}};
      drawRuns(c, LX + 12, y0 + 42, r2, 4);
    }
  }
}

static void rightColumn(Canvas &c, const MainView &v) {
  char buf[96];
  c.vline(536, 66, 370, BLACK);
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

static void footer(Canvas &c, const MainView &v) {
  c.hline(0, 446, Canvas::W, BLACK);
  const char *note = v.statusNote;
  bool lowBat = v.batteryPct >= 0 && v.batteryPct < 15;
  if (lowBat && !note[0]) note = "Akku fast leer – bitte laden";
  bool showNote = note[0] && v.hasData;
  // Quellenangabe kürzer, wenn Platz für einen Hinweis gebraucht wird
  int xl = drawText(c, R12, 14, 467,
                    showNote ? "Tankerkönig (MTS-K)  ·  Open-Meteo.com"
                             : "Preise: Tankerkönig (MTS-K)  ·  Wetter: Open-Meteo.com",
                    BLACK);

  // rechts: Aktualisiert · IP · Akku · WLAN
  bool low = v.batteryPct >= 0 && v.batteryPct < 15;
  char upd[24], ip[32], bat[16];
  snprintf(upd, sizeof upd, "Aktualisiert %02d:%02d", v.refreshH, v.refreshM);
  snprintf(ip, sizeof ip, "  ·  IP %s", v.ip);
  snprintf(bat, sizeof bat, "  ·  Akku %d %%", v.batteryPct);
  Run r[4];
  int n = 0;
  r[n++] = {&R12, upd, BLACK};
  if (v.ip[0]) r[n++] = {&R12, ip, BLACK};
  if (v.batteryPct >= 0) r[n++] = {&R12, bat, low ? RED : BLACK};
  r[n++] = {&R12, v.wifiOk ? "  ·  WLAN ok" : "  ·  WLAN Fehler", v.wifiOk ? BLACK : RED};
  int x = Canvas::W - 14 - runsWidth(r, n);
  drawRuns(c, x, 467, r, n);

  // dazwischen: Hinweis (Fehlerursache, "Aktualisiert auf …", Akku fast leer)
  int room = x - 14 - (xl + 14);
  if (showNote && room > 50) {
    char fit[64];
    fitText(B12, note, room, fit, sizeof fit);
    drawText(c, B12, x - 14, 467, fit, (v.noteError || low) ? RED : BLUE, RIGHT);
  }
}

void renderMain(Canvas &c, const MainView &v) {
  c.clear(WHITE);
  header(c, v);
  leftColumn(c, v);
  rightColumn(c, v);
  footer(c, v);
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

  drawText(c, B17, Canvas::W / 2, 450, "Alles andere ist schon eingestellt. Viel Spaß beim günstigen Tanken!", BLUE,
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

void renderMessage(Canvas &c, const char *title, const char *line1, const char *line2) {
  c.clear(WHITE);
  c.fillRect(0, 0, Canvas::W, 14, GREEN);
  c.fillRect(0, Canvas::H - 14, Canvas::W, 14, GREEN);
  drawText(c, B46, Canvas::W / 2, 200, title, BLACK, CENTER);
  if (line1 && *line1) drawText(c, R22, Canvas::W / 2, 260, line1, BLACK, CENTER);
  if (line2 && *line2) drawText(c, R17, Canvas::W / 2, 300, line2, BLACK, CENTER);
}

}  // namespace ui
