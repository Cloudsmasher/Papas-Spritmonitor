// Bus und Bahn (VVO): Verbindungen aus den Einstellungen, Abfahrten filtern.
// Hardwareunabhängig, damit es am PC getestet werden kann (tools/preview).
#pragma once
#include <stdint.h>

namespace transit {

static const int MAX_CONN = 2;   // angezeigte Verbindungen
static const int MAX_PAIRS = 6;  // gelernte Linie/Richtung je Verbindung
static const int MAX_DEPS = 4;   // zwischengespeicherte Abfahrten je Verbindung

enum Kind : uint8_t { KIND_BUS = 0, KIND_TRAIN = 1, KIND_TRAM = 2 };

// Eine Linie mit Richtung und Bahnsteig, die direkt (ohne Umstieg) zum Ziel fährt
struct Pair {
  char line[8];
  char dir[40];
  char plat[8];
  uint8_t kind;
};

struct Conn {
  char fromId[12], fromName[40];
  char toId[12], toName[40];
  int nPairs;
  Pair pairs[MAX_PAIRS];
};

// Einstellung "ovc": je Verbindung eine Zeile
//   fromId|fromName|toId|toName|Linie>Richtung>Bahnsteig>Art;…
int parseConns(const char *text, Conn *out, int max);
// Eine Verbindung als Zeile (mit '\n') an out anhängen
void appendConn(const Conn &c, char *out, int outSize);

// Zeichen, die das Speicherformat stören würden, durch Leerzeichen ersetzen
void sanitize(char *s);

// "/Date(1797678300000-0000)/" → Sekunden seit 1970 (UTC)
bool parseDate(const char *s, int64_t &epoch);

// Verkehrsmittel der VVO ("CityBus", "SuburbanRailway", "Tram", …) → Art
uint8_t kindOf(const char *mot);

// Gehört diese Abfahrt zu einer direkten Fahrt zum Ziel?
// Die Linie muss passen, dazu die Richtung oder der Bahnsteig.
bool matches(const Conn &c, const char *line, const char *dir, const char *plat);

// Linien-Kennzeichen für die Anzeige: eine Linie → "65", mehrere S-Bahnen → "S"
void badge(const Conn &c, char *out, int n);
// true, wenn die Verbindung mehrere Linien hat (dann steht die Linie vor jeder Abfahrt)
bool multiLine(const Conn &c);

// Kurzer Name für das Display: "S-Bahnhof Dresden-Neustadt" → "Dresden-Neustadt" (das S-Zeichen steht davor)
void displayName(const char *in, char *out, int n);

// Zwischengespeicherte Abfahrt
struct Dep {
  int64_t sched;     // planmäßig, UTC
  int16_t delay;     // Minuten
  bool cancelled;
  char line[8];
};

// Die nächsten bis zu n Abfahrten ab now (Echtzeit), sortiert; gibt die Anzahl zurück
int upcoming(const Dep *deps, int nDeps, int64_t now, int *idxOut, int n);

}  // namespace transit
