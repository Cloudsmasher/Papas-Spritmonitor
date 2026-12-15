// Auswertungen ohne Hardware-Bezug (auch am PC testbar, siehe tools/preview):
// - Lernen der günstigsten Tankzeiten und Tank-Tipp
// - Wochenvergleich des Durchschnittspreises
// - Glättewarnung aus der Wettervorhersage
// - Eigene Termine mit Countdown (plus fest eingebauter Geburtstag von Nino)
#pragma once
#include <stdint.h>

#include "model.h"

namespace insights {

// ---------------------------------------------------------------- Preis-Lernen

static const int LEARN_DAYS = 8;

struct DayStat {
  int32_t day;      // Tage seit 1970 (lokal), 0 = leer
  float sumAvg[3];  // Summe der Durchschnittspreise im Umkreis
  float sumMin[3];  // Summe der günstigsten Preise im Umkreis
  uint16_t n[3];
};

struct PriceLearn {
  uint32_t key;               // Ort/Umkreis; ändert er sich, wird neu gelernt
  DayStat days[LEARN_DAYS];   // Tageswerte der letzten Tage
  int16_t hdev[3][24];        // je Stunde: typische Abweichung vom Niveau der Vortage (0,1 ct)
  uint8_t hcnt[3][24];        // Anzahl Messungen je Stunde (gedeckelt)
};

// Messung eintragen: avg/minP je Sorte (0 = kein Wert)
void learnAdd(PriceLearn &L, int32_t day, int hour, const float avg[3], const float minP[3]);

struct TipParams {
  bool nightEnabled;
  int nightFromMin, nightToMin;
};

// Tank-Tipp für die Sorte f. minNow = günstigster Preis jetzt.
// Liefert die Art (TIP_…) und den Text.
TipKind tankTip(const PriceLearn &L, int f, int32_t day, int hour, float minNow, const TipParams &p, char *out,
                int outSize);

// Durchschnitt heute gegenüber dem Mittel der Vortage (bis 7 Tage, mindestens 3).
// diffCt < 0 = heute günstiger.
bool weekTrend(const PriceLearn &L, int f, int32_t day, float avgNow, float &diffCt);

// ---------------------------------------------------------------- Glätte

struct DayWeather {
  int code;      // WMO-Wettercode des Tages
  float tmin;    // Tiefstwert
  int rainProb;  // max. Niederschlagswahrscheinlichkeit in %
};
// 0 = keine Warnung, 1 = Glättegefahr, 2 = Glatteisgefahr. out z. B. "Glättegefahr morgen"
int iceWarning(const DayWeather &today, const DayWeather &tomorrow, int hourNow, char *out, int outSize);

// ---------------------------------------------------------------- Termine

static const int MAX_EVENTS = 12;

struct Event {
  uint16_t year;  // nur für einmalige Termine wichtig
  uint8_t month, day;
  bool yearly;
  char name[40];
};

// Format (eine Zeile je Termin): "JJJJ-MM-TT|1|Name" (1 = jedes Jahr, 0 = einmalig)
int parseEvents(const char *text, Event *out, int max);

// Wählt, was in der Kopfleiste als Hinweis erscheint: Ninos Geburtstag (14 Tage vorher),
// eigene Termine und Feiertage (7 Tage vorher). Füllt v.badge* und v.ninoToday.
void fillBadge(MainView &v, const Event *ev, int nEv);

}  // namespace insights
