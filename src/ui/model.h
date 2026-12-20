// Daten, die der Renderer anzeigt. Bewusst ohne Arduino-Typen, damit das Layout
// auch am PC (tools/preview) gerendert werden kann.
#pragma once
#include <stdint.h>

namespace radar { struct View; }

enum Fuel : uint8_t { FUEL_E5 = 0, FUEL_E10 = 1, FUEL_DIESEL = 2 };
const char *fuelLabel(Fuel f);  // "Super E5", "Super E10", "Diesel"

// Tank-Tipp (gelernt aus den Preisen der letzten Tage)
enum TipKind : uint8_t { TIP_NONE = 0, TIP_LEARN, TIP_NOW, TIP_WAIT, TIP_INFO, TIP_FLAT };
// Hinweis in der Kopfleiste
enum BadgeKind : uint8_t { BADGE_NONE = 0, BADGE_HOLIDAY, BADGE_EVENT, BADGE_NINO, BADGE_SHIFT };

struct StationView {
  char name[48];
  char street[64];
  float distKm;
  float price;
  int8_t trend;   // -1 günstiger, 0 gleich, +1 teurer
  bool hasTrend;  // false bei neuer Station ohne Vorwert
  bool fav;       // Lieblingstankstelle
  int rank;       // echter Rang im Umkreis (1 = günstigste)
};

struct ForecastDay {
  int8_t wday;  // 0 = Montag
  int16_t code;  // WMO-Wettercode
  float tmin, tmax;
};

// Bus und Bahn: eine Verbindung mit den nächsten Abfahrten an der Start-Haltestelle
struct TransitDep {
  int8_t h, m;      // planmäßige Abfahrt
  int8_t delay;     // Verspätung in Minuten (0 = pünktlich)
  bool cancelled;   // fällt aus
  char line[8];     // Linie dieser Abfahrt, z. B. "S1" (leer = Linie der Verbindung)
};
// Fernsehprogramm: je Sender die laufende und die nächste Sendung
struct TvShow {
  int8_t sh, sm;    // Beginn (lokal)
  int8_t eh, em;    // Ende (lokal)
  uint8_t pct;      // schon gelaufen in Prozent
  int16_t leftMin;  // noch … Minuten
  char title[64];
  char genre[24];
};
struct TvRow {
  char channel[32];
  bool hasNow, hasNext;
  TvShow now, next;
};
struct TvView {
  int page, nPages;  // 1-basiert
  int nRows;
  TvRow row[10];
  bool error;        // Programm konnte nicht geladen werden
};

struct TransitView {
  uint8_t kind;     // 0 = Bus, 1 = Zug/S-Bahn, 2 = Straßenbahn (wie transit::Kind)
  char line[8];     // "65", "S"
  char from[32], to[32];
  int nDep;
  TransitDep dep[3];  // normal 2, groß 3
};

struct MainView {
  // Datum/Uhrzeit (lokal)
  int year, month, day, wday;  // wday 0 = Montag
  int dataHour, dataMin;       // Stand der Preisdaten
  bool hasData;                // überhaupt schon Daten vorhanden?
  bool stale;                  // letzte Abfrage fehlgeschlagen

  // Akku / WLAN
  int batteryPct;  // -1 = unbekannt
  bool wifiOk;
  char statusNote[64];  // Fehlerursache oder "Aktualisiert auf vX.Y.Z"
  bool noteError;       // statusNote rot darstellen
  int refreshH, refreshM;  // Zeitpunkt dieser Display-Aktualisierung
  char ip[16];             // IP im Heim-WLAN, leer = keine

  // Preise
  Fuel fuel;
  int radiusKm;
  char place[64];  // "01067 Dresden"
  int nStations;   // 0 … 4 angezeigt
  StationView st[4];
  int nOpen;       // geöffnete Stationen mit Preis im Umkreis
  float avg;       // Durchschnitt im Umkreis
  float spanCt;    // max − min in Cent

  // Tschechien-Vergleich (Tank ONO)
  bool hasCz;
  float czPrice;
  char czLabel[24];  // "Natural 95" / "Diesel"

  // Ersparnis beim Volltanken an Platz 1 gegenüber dem Durchschnitt
  int tankLiters;  // 0 = aus
  float saveEur;
  // Wochenvergleich: Ø heute gegenüber dem Mittel der Vortage
  bool hasWeek;
  float weekCt;  // < 0 = heute günstiger
  // Tank-Tipp
  TipKind tipKind;
  char tip[96];

  // Hinweis in der Kopfleiste (Feiertag, eigener Termin, Ninos Geburtstag)
  BadgeKind badgeKind;
  char badgeName[48];
  char badgeWhen[40];  // "heute", "morgen", "in 5 Tagen"
  bool ninoToday;      // heute hat Nino Geburtstag

  bool hasDayLow;
  float dayLow;
  int dayLowHour, dayLowMin;
  char dayLowName[48];

  // Wetter
  bool hasWeather;
  float tempNow;
  int16_t codeNow;
  bool isDay;
  float tmin, tmax;
  int rainProb;
  ForecastDay fc[3];
  int ice;           // 0 = keine, 1 = Glättegefahr, 2 = Glatteisgefahr
  // Wetter für Hin- und Rückweg zur nächsten Schicht
  int nTrips;  // 0 = keine Schicht in Sicht, 1 = nur Heimweg (Schicht läuft), 2 = beide
  char tripLabel[2][32];  // "Hinweg Sa 22 Uhr", "Heimweg So 6 Uhr"
  int tripTemp[2];
  char tripCond[2][24];   // "Glätte!", "Regen 40 %", "trocken"
  uint8_t tripLevel[2];   // 0 unkritisch, 1 Regen/Schnee, 2 Glätte
  char iceText[40];  // "Glättegefahr morgen"
  // Bus und Bahn (ersetzt Platz 4 der Tankstellenliste)
  int nTransit;
  TransitView tr[2];
  bool transitBig;  // groß: nur 2 Tankstellen, Abfahrten in großer Schrift
  // Mit Bus und Bahn aktualisiert das Display öfter als die Preise: "Stand" in der Kopfleiste ist dann
  // die Uhrzeit der Anzeige, der Zeitpunkt der Preise steht bei der Sorte
  bool priceInSub;
  int priceH, priceM;
  bool priceStale;
  // Seite „Jetzt im TV“ statt der Spritpreise (Pfeiltasten)
  bool tvPage;
  TvView tv;
  // Seite „Regenradar“ (Daten liegen außerhalb, weil sie groß sind)
  bool radarPage;
  const radar::View *radar;
  const char *radarWhy;  // Grund, wenn keine Radardaten da sind (radar == nullptr)
  bool hasSun;
  int sunriseH, sunriseM, sunsetH, sunsetM;

  // Raumklima (SHT4x)
  bool hasRoom;
  float roomT, roomH;

  // Zeitplan
  bool hasNext;
  int nextH, nextM;
  bool nightEnabled;
  int nightFromH, nightFromM, nightToH, nightToM;
};

// Einrichtungs-/Hotspot-Bildschirm
struct SetupView {
  char ssid[33];
  char password[65];
  char title[64];   // z. B. "Einrichtung" / "Einrichtungs-WLAN ist an"
  char reason[96];  // z. B. "Noch nicht eingerichtet"
  bool gift;        // vereinfachte Anleitung (Geschenkmodus: nur WLAN wählen)
  char version[16];
};

// Geschenk-Startbildschirm
struct GiftView {
  char line1[64];
  char line2[96];  // Das Wort "Spritmonitor" wird grün und fett hervorgehoben
  char ssid[33];
  char password[65];
  char switchHint[96];  // Schritt 1, Haupttext
};

// Wartungsbildschirm
struct MaintenanceView {
  char ip[16];
  char mdns[48];
  char version[16];
  int minutes;
};
