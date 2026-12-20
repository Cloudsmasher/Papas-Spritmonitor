// Regenradar (Seite „Regenradar“): Daten des Deutschen Wetterdienstes (RV-Produkt,
// 1 km, 5 Minuten, gemessen + 2 h Vorhersage) über die Schnittstelle Bright Sky.
// Grundkarte: Flüsse und Kreisgrenzen vom DWD-Kartendienst, Ortsnamen aus OpenStreetMap.
// Hardwareunabhängig, damit es am PC getestet werden kann (tools/preview).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace radar {

static const int MAXC = 101;       // Rohdaten: Zellen je Seite (Radargitter, 50 km Radius)
static const int RADIUS_KM = 20;   // gezeigter Ausschnitt: 40 × 40 km, Norden oben
static const int GRID = 120;       // Karte: 0,5 km je Zelle
static const int MAP_PX = 352;     // Größe der großen Karte in Punkten (Grundkarte in dieser Auflösung)
static const int MAX_SERIES = 25;  // jetzt + 24 × 5 min = 2 Stunden
static const int MAX_MAPS = 4;     // jetzt, +30, +60, +90 min
static const int MAX_LABELS = 120;
static const int MAX_FRAMES = 32;  // Bilder je Abruf (20 min zurück + 2 h Vorhersage = 28)
static const int INTERVAL_MIN = 15;  // Aktualisierung, solange die Radar-Seite angezeigt wird

// Stufen (mm/h): 0 trocken, 1 Niesel < 0,6, 2 leicht < 2, 3 mäßig < 5, 4 kräftig < 15, 5 Starkregen
enum Level : uint8_t { DRY = 0, TRACE, LIGHT, MODERATE, HEAVY, EXTREME };

// Rohwert von Bright Sky (0,01 mm je 5 Minuten) → Stufe
uint8_t classify(uint16_t v);

// Position im Radargitter des DWD (polarstereografisch, 1 km, Zeilen nach Süden)
void project(double lat, double lon, double &x, double &y);

struct Map {
  int8_t h, m;     // Uhrzeit (lokal)
  int16_t offMin;  // Minuten nach der letzten Messung
  uint8_t cell[GRID * GRID];  // Zeile 0 = Norden, Standort in der Mitte
};

// Ortsname auf der Karte
enum LabelKind : uint8_t { CITY = 0, TOWN, DISTRICT, PART };  // Stadt, Kleinstadt, Stadtbezirk, Ortsteil/Dorf
struct Label {
  const char *name;
  float ex, ny;  // km östlich / nördlich vom Standort
  uint8_t kind;
  int32_t pop;
};

// Grundkarte: fest eingebaut (src/ui/radar_map.cpp, erzeugt mit tools/make_radar_map.py)
struct Base {
  int nLabels;
  const Label *label;
  const uint8_t *river;   // Flüsse/Seen, 1 Bit je Punkt (MAP_PX × MAP_PX), Zeile für Zeile
  const uint8_t *border;  // Kreisgrenzen
};
inline bool pixelSet(const uint8_t *b, int x, int y) {
  int i = y * MAP_PX + x;
  return b[i >> 3] & (0x80 >> (i & 7));
}
// Wichtigkeit eines Orts (größer = zuerst zeichnen)
double importance(const Label &l);

// Fester Standort der Radar-Seite (Mitte der Karte)
extern const double HOME_LAT, HOME_LON;
extern const char *const HOME_PLACE;
extern const Base MAP;

struct View {
  bool error;
  char errorText[64];  // Grund für die Fehlerseite (klein angezeigt)
  int nMaps;
  Map map[MAX_MAPS];
  int nSeries;  // Werte am Standort ab der letzten Messung
  uint8_t series[MAX_SERIES];
  int8_t sh, sm;  // Uhrzeit des ersten Werts
  bool snow;      // Temperatur um/unter 1 °C → „Schnee“ statt „Regen“
  char summary[80];
  bool wet;  // Niederschlag in den nächsten 2 Stunden
  char place[40];
  const Base *base;  // Grundkarte (build setzt &MAP)
  int16_t idx[GRID * GRID];  // intern: Kartenzelle → Radarzelle
};

// Rohdaten eines Abrufs (Antwort von Bright Sky /radar?format=compressed)
struct Raw {
  int nFrames;
  int size;       // Zellen je Seite
  float hx, hy;   // Standort im Ausschnitt (Zellen)
  int64_t t[MAX_FRAMES];
  bool measured[MAX_FRAMES];
  const uint16_t *data[MAX_FRAMES];
};
// Entpackt zlib-Daten (Gerät: miniz im ROM, PC: zlib). true, wenn genau outLen Bytes herauskommen.
typedef bool (*InflateFn)(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen);
// Speicherbedarf für parse(): pool = MAX_FRAMES·MAXC·MAXC Werte, tmp = TMP_BYTES
static const size_t TMP_BYTES = 64 * 1024 + 128 * 128 * 2;
// Antwort auswerten. err: kurze Fehlerbeschreibung fürs Log
bool parse(const char *json, size_t len, uint16_t *pool, uint8_t *tmp, InflateFn inflate, Raw &out, const char *&err);
// "2026-12-20T09:35:00+00:00" → Sekunden seit 1970 (UTC)
bool parseIso(const char *s, int64_t &epoch);
// Sekunden seit 1970 (UTC) → "2026-12-20T09:35:00%2B00:00" (für die Anfrage)
void fmtIso(int64_t epoch, char *out, int n);

// Baut die Ansicht aus den Rohdaten.
// t: Zeitstempel (UTC), measured: true = gemessen, sonst Vorhersage
// data[i]: size×size Rohwerte (Zeile für Zeile), hx/hy: Standort im Ausschnitt (Zellen, von Bright Sky)
// Der Standort ist fest: HOME_LAT/HOME_LON
bool build(View &out, const int64_t *t, const bool *measured, const uint16_t *const *data, int nFrames,
           int size, float hx, float hy, bool snow);

// Satz für den Standort aus der Reihe (5-Minuten-Schritte ab h:m)
void summarize(const uint8_t *series, int n, int h, int m, bool snow, char *out, int outSize, bool &wet);

}  // namespace radar
