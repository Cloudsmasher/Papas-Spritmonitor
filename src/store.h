// Laufzeitdaten, die zwischen den Aufwachvorgängen erhalten bleiben:
// letzte Preisabfrage, Vorwerte für Trendpfeile, Tagestief, Wetter, Fehlerzustand.
// Liegen als ein Blob im NVS (übersteht auch einen leeren Akku).
#pragma once
#include <Arduino.h>

#include "ui/insights.h"
#include "ui/model.h"
#include "ui/transit.h"

static const int MAX_STATIONS = 13;  // je Sorte die 4 günstigsten + Lieblingstankstelle

struct StationRec {
  char id[37];
  char title[32];   // Marke, sonst Name
  char street[40];
  float dist;
  float price[3];   // E5, E10, Diesel (0 = kein Preis)
  bool open;
  uint8_t rank[3];  // Rang unter allen geöffneten Stationen im Umkreis (0 = keiner)
};

struct FuelStats {
  uint16_t nOpen;
  float avg, minP, maxP;
};

struct PrevPrice {
  char id[37];
  float price[3];
};

struct DayLow {
  int32_t day;  // Tage seit 1970 (lokal), 0 = leer
  float price;
  uint8_t hour, min;
  char name[32];
};

struct WeatherCache {
  int64_t fetched;  // UTC-Epoche, 0 = nie
  float tempNow;
  int16_t codeNow;
  bool isDay;
  float tmin, tmax;
  int16_t rainProb;
  int16_t codeToday;  // Tages-Wettercode (für die Glättewarnung)
  int16_t fcRain[3];  // Regenwahrscheinlichkeit der nächsten Tage
  // Stundenwerte der nächsten 48 h (für Hin- und Rückweg zur Schicht)
  int64_t hStart;     // lokale Zeit der ersten Stunde, Sekunden seit 1970
  uint8_t hN;
  int8_t hTemp[48];
  uint8_t hProb[48], hCode[48];
  int16_t fcCode[3];
  int8_t fcWday[3];
  float fcMin[3], fcMax[3];
  uint8_t sunriseH, sunriseM, sunsetH, sunsetM;
};

struct OnoCache {
  int64_t fetched;  // UTC-Epoche des letzten erfolgreichen Abrufs, 0 = nie
  int64_t nextDue;  // frühester nächster Abruf
  float natural95, diesel;
  char status[48];  // für das Portal, z. B. "Tank ONO: Preis nicht gefunden"
};

// Bus und Bahn: zuletzt abgerufene Abfahrten je Verbindung
struct TransitCache {
  int64_t fetched;  // UTC-Epoche des letzten erfolgreichen Abrufs, 0 = nie
  uint8_t nDeps;
  transit::Dep deps[transit::MAX_DEPS];
};

enum ErrorKind : uint8_t { ERR_NONE = 0, ERR_WIFI, ERR_API, ERR_KEY, ERR_NET };

struct Store {
  uint32_t magic;
  int64_t fetched;  // UTC-Epoche der letzten erfolgreichen Preisabfrage, 0 = nie
  uint8_t nStations;
  StationRec st[MAX_STATIONS];
  FuelStats stats[3];
  uint8_t nPrev;
  PrevPrice prev[MAX_STATIONS];
  DayLow low[3];
  WeatherCache wx;
  OnoCache ono;
  ErrorKind lastError;
  char errorMsg[48];
  int64_t lastAttempt;  // UTC-Epoche des letzten Abrufversuchs bei Tankerkönig
  int64_t nextWake;     // UTC-Epoche
  int8_t validated;     // OTA: Firmware hat sich schon als gültig markiert
  insights::PriceLearn learn;  // gelernte Tankzeiten und Tageswerte (bleibt im Geschenkmodus erhalten)
  // Bus und Bahn
  TransitCache ov[transit::MAX_CONN];
  bool ovError;           // letzter Abruf fehlgeschlagen
  int64_t ovLearnedAt;    // UTC-Epoche: wann die Linien/Richtungen zuletzt gelernt wurden
  int64_t nextFuelAt;     // UTC-Epoche: nächste fällige Preisabfrage (die Anzeige wacht mit Bus/Bahn öfter auf)
};

extern Store store;

void storeLoad();
void storeSave();
void storeClearHistory();  // Trend, Tagestief, Fehler (für Geschenkmodus)
