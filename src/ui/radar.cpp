#include "radar.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>

#include "calendar.h"

namespace radar {

uint8_t classify(uint16_t v) {
  // mm/h = v × 12 / 100
  if (v == 0) return DRY;
  if (v < 5) return TRACE;      // < 0,6 mm/h
  if (v < 17) return LIGHT;     // < 2 mm/h
  if (v < 42) return MODERATE;  // < 5 mm/h
  if (v < 125) return HEAVY;    // < 15 mm/h
  return EXTREME;
}

void project(double lat, double lon, double &x, double &y) {
  // RADOLAN: polarstereografisch, wahr bei 60° N, Bezugsmeridian 10° O, Erdradius 6370,04 km
  const double R = 6370.04, D = M_PI / 180;
  double m = (1 + sin(60 * D)) / (1 + sin(lat * D));
  x = R * m * cos(lat * D) * sin((lon - 10) * D);
  y = R * m * cos(lat * D) * cos((lon - 10) * D);  // wächst nach Süden (wie die Zeilen)
}

// Wichtigkeit (auch Reihenfolge beim Zeichnen): Großstadt, große Städte, Ortsteile in der Nähe,
// übrige Städte nach Einwohnern, übrige Ortsteile nach Nähe
double importance(const Label &l) {
  double d2 = l.ex * l.ex + l.ny * l.ny;
  if (l.kind == CITY) return 6e9 + l.pop;
  if (l.kind == TOWN && l.pop >= 20000) return 5e9 + l.pop;
  if (l.kind == DISTRICT && d2 < 12.0 * 12.0) return 4e9 - d2;
  if (l.kind == PART && d2 < 4.0 * 4.0) return 3e9 - d2;
  if (l.kind == TOWN) return 2e9 + l.pop;
  return 1e9 - d2;
}

static void localHM(int64_t t, int8_t &h, int8_t &m) {
  time_t tt = (time_t)t;
  struct tm lt;
  localtime_r(&tt, &lt);
  h = lt.tm_hour;
  m = lt.tm_min;
}

static void addMin(int h, int m, int add, int &oh, int &om) {
  int t = (h * 60 + m + add) % 1440;
  oh = t / 60;
  om = t % 60;
}

void summarize(const uint8_t *s, int n, int h, int m, bool snow, char *out, int outSize, bool &wet) {
  const char *what = snow ? "Schnee" : "Regen";
  int first = -1, maxL = 0;
  for (int i = 0; i < n; i++) {
    if (s[i] > maxL) maxL = s[i];
    if (s[i] && first < 0) first = i;
  }
  wet = first >= 0;
  int eh, em;
  if (!wet) {
    addMin(h, m, (n - 1) * 5, eh, em);
    snprintf(out, outSize, "Bis %02d:%02d trocken", eh, em);
    return;
  }
  if (first == 0) {
    if (maxL <= TRACE) what = snow ? "Leichter Schnee" : "Niesel";
    // Es regnet gerade: Ende = erste Lücke von mindestens 15 Minuten
    int end = -1;
    for (int i = 1; i + 2 < n; i++)
      if (!s[i] && !s[i + 1] && !s[i + 2]) { end = i; break; }
    if (end < 0) {
      addMin(h, m, (n - 1) * 5, eh, em);
      snprintf(out, outSize, "%s hält an, bis mindestens %02d:%02d", what, eh, em);
    } else {
      addMin(h, m, end * 5, eh, em);
      snprintf(out, outSize, "%s hört gegen %02d:%02d auf", what, eh, em);
    }
    return;
  }
  addMin(h, m, first * 5, eh, em);
  if (maxL <= TRACE) snprintf(out, outSize, "%s ab ca. %02d:%02d", snow ? "Leichter Schnee" : "Niesel", eh, em);
  else if (maxL >= HEAVY) snprintf(out, outSize, "Kräftiger %s ab ca. %02d:%02d", what, eh, em);
  else snprintf(out, outSize, "%s ab ca. %02d:%02d", what, eh, em);
}

bool parseIso(const char *s, int64_t &epoch) {
  int y, mo, d, h, mi, se;
  if (!s || sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) != 6) return false;
  int64_t e = (int64_t)cal::daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
  const char *z = s + 19;
  while (*z == '.' || (*z >= '0' && *z <= '9')) z++;  // Sekundenbruchteile
  if (*z == '+' || *z == '-') {
    int oh = 0, om = 0;
    sscanf(z + 1, "%2d:%2d", &oh, &om);
    int off = (oh * 60 + om) * 60;
    e -= *z == '+' ? off : -off;
  }
  epoch = e;
  return true;
}

void fmtIso(int64_t epoch, char *out, int n) {
  int64_t days = epoch >= 0 ? epoch / 86400 : (epoch - 86399) / 86400;
  int64_t rem = epoch - days * 86400;
  // Tage → Datum (Howard Hinnant, civil_from_days)
  int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
  int64_t doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t y = yoe + era * 400, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  int d = (int)(doy - (153 * mp + 2) / 5 + 1), m = (int)(mp < 10 ? mp + 3 : mp - 9);
  if (m <= 2) y++;
  snprintf(out, n, "%04d-%02d-%02dT%02d:%02d:00%%2B00:00", (int)y, m, d, (int)(rem / 3600), (int)(rem % 3600 / 60));
}

static int b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
// Base64 bis zum schließenden Anführungszeichen dekodieren; gibt die Länge zurück (-1 = Fehler)
static long b64decode(const char *s, const char *end, uint8_t *out, size_t cap) {
  size_t n = 0;
  uint32_t acc = 0;
  int bits = 0;
  for (; s < end && *s != '"'; s++) {
    if (*s == '=') break;
    if (*s == '\\') continue;  // JSON-Maskierung von '/' ("\/")
    int v = b64val(*s);
    if (v < 0) return -1;
    acc = (acc << 6) | v;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (n >= cap) return -1;
      out[n++] = (uint8_t)(acc >> bits);
    }
  }
  return (long)n;
}

// Wert nach "key": suchen (ab p, vor end)
static const char *findKey(const char *p, const char *end, const char *key) {
  size_t kl = strlen(key);
  for (; p + kl < end; p++)
    if (*p == '"' && !strncmp(p + 1, key, kl) && p[kl + 1] == '"') {
      const char *q = p + kl + 2;
      while (q < end && (*q == ' ' || *q == ':')) q++;
      return q;
    }
  return nullptr;
}

bool parse(const char *json, size_t len, uint16_t *pool, uint8_t *tmp, InflateFn inflate, Raw &o, const char *&err) {
  memset(&o, 0, sizeof o);
  const char *end = json + len;
  err = "";
  // Ausschnitt [oben, links, unten, rechts] und Lage des Standorts
  const char *p = findKey(json, end, "bbox");
  int top, left, bottom, right;
  if (!p || sscanf(p, "[%d ,%d ,%d ,%d", &top, &left, &bottom, &right) != 4) {
    err = "bbox fehlt";
    return false;
  }
  int h = bottom - top + 1, w = right - left + 1;
  if (h < 10 || w < 10 || h > 128 || w > 128) {
    err = "bbox ungültig";
    return false;
  }
  p = findKey(json, end, "latlon_position");
  const char *px = p ? findKey(p, end, "x") : nullptr, *py = p ? findKey(p, end, "y") : nullptr;
  if (!px || !py) {
    err = "latlon_position fehlt";
    return false;
  }
  o.hx = strtof(px, nullptr);
  o.hy = strtof(py, nullptr);
  o.size = h < w ? h : w;
  if (o.size > MAXC) o.size = MAXC;
  uint8_t *comp = tmp;
  const size_t compCap = 64 * 1024;
  uint16_t *full = (uint16_t *)(tmp + compCap);  // w·h Werte, höchstens 128·128
  // Bilder: {"timestamp": "…", "source": "…", "precipitation_5": "<base64>"}
  p = findKey(json, end, "radar");
  while (p && o.nFrames < MAX_FRAMES) {
    const char *ts = findKey(p, end, "timestamp");
    if (!ts) break;
    const char *src = findKey(ts, end, "source"), *pr = findKey(ts, end, "precipitation_5");
    if (!src || !pr || *ts != '"' || *src != '"' || *pr != '"') {
      err = "Bild unvollständig";
      return false;
    }
    int64_t t;
    if (!parseIso(ts + 1, t)) {
      err = "Zeitstempel ungültig";
      return false;
    }
    // gemessen, wenn die Quelle auf den eigenen Zeitstempel endet ("RADARCOMP::RV::<Zeit>")
    const char *tsEnd = strchr(ts + 1, '"'), *srcEnd = strchr(src + 1, '"');
    size_t tl = tsEnd ? tsEnd - (ts + 1) : 0;
    bool meas = srcEnd && tl && (size_t)(srcEnd - (src + 1)) >= tl && !strncmp(srcEnd - tl, ts + 1, tl);
    long n = b64decode(pr + 1, end, comp, compCap);
    if (n <= 0 || !inflate(comp, (size_t)n, (uint8_t *)full, (size_t)w * h * 2)) {
      err = "Daten nicht entpackbar";
      return false;
    }
    uint16_t *dst = pool + (size_t)o.nFrames * MAXC * MAXC;
    for (int y = 0; y < o.size; y++) memcpy(dst + y * o.size, full + y * w, o.size * 2);
    o.t[o.nFrames] = t;
    o.measured[o.nFrames] = meas;
    o.data[o.nFrames] = dst;
    o.nFrames++;
    const char *q = strchr(pr + 1, '"');
    p = q ? q + 1 : nullptr;
  }
  if (!o.nFrames) {
    err = "keine Bilder";
    return false;
  }
  return true;
}

bool build(View &v, const int64_t *t, const bool *measured, const uint16_t *const *data, int nFrames, int size,
           float hx, float hy, bool snow) {
  const double lat = HOME_LAT, lon = HOME_LON;
  memset(&v, 0, sizeof v);
  v.base = &MAP;
  snprintf(v.place, sizeof v.place, "%s", HOME_PLACE);
  if (nFrames <= 0 || size <= 0 || size > MAXC) {
    v.error = true;
    return false;
  }
  v.snow = snow;
  int last = -1;
  for (int i = 0; i < nFrames; i++)
    if (measured[i]) last = i;
  if (last < 0) {
    v.error = true;
    return false;
  }
  // Für jede Kartenzelle (Norden oben, 0,5 km) die passende Radarzelle suchen
  int16_t *idx = v.idx;
  double x0, y0;
  project(lat, lon, x0, y0);
  const double kmLat = 110.574, kmLon = 111.320 * cos(lat * M_PI / 180);
  for (int r = 0; r < GRID; r++)
    for (int c = 0; c < GRID; c++) {
      double ex = (c + 0.5) * 2.0 * RADIUS_KM / GRID - RADIUS_KM;
      double ny = RADIUS_KM - (r + 0.5) * 2.0 * RADIUS_KM / GRID;
      double x, y;
      project(lat + ny / kmLat, lon + ex / kmLon, x, y);
      int gx = (int)floor(hx + (x - x0) + 0.5), gy = (int)floor(hy + (y - y0) + 0.5);
      idx[r * GRID + c] = (gx < 0 || gy < 0 || gx >= size || gy >= size) ? -1 : (int16_t)(gy * size + gx);
    }
  // Karten: jetzt, +30, +60, +90 min (soweit vorhanden)
  for (int k = 0; k < MAX_MAPS; k++) {
    int64_t want = t[last] + k * 1800;
    int fi = -1;
    for (int i = last; i < nFrames; i++)
      if (t[i] == want) { fi = i; break; }
    if (fi < 0) continue;
    Map &mp = v.map[v.nMaps++];
    localHM(t[fi], mp.h, mp.m);
    mp.offMin = k * 30;
    for (int j = 0; j < GRID * GRID; j++) mp.cell[j] = idx[j] < 0 ? (uint8_t)DRY : classify(data[fi][idx[j]]);
  }
  // Reihe am Standort: höchster Wert im Umkreis von 1 km
  int cx = (int)(hx + 0.5f), cy = (int)(hy + 0.5f);
  localHM(t[last], v.sh, v.sm);
  for (int i = last; i < nFrames && v.nSeries < MAX_SERIES; i++) {
    uint8_t mx = 0;
    for (int dy = -1; dy <= 1; dy++)
      for (int dx = -1; dx <= 1; dx++) {
        int x = cx + dx, y = cy + dy;
        if (x < 0 || y < 0 || x >= size || y >= size) continue;
        uint8_t l = classify(data[i][y * size + x]);
        if (l > mx) mx = l;
      }
    v.series[v.nSeries++] = mx;
  }
  summarize(v.series, v.nSeries, v.sh, v.sm, snow, v.summary, sizeof v.summary, v.wet);
  return true;
}

}  // namespace radar
