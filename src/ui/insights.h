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
// deadlineHour: "Warten lohnt" nur bis zu dieser Stunde (z. B. Schichtbeginn), 24 = ganzer Tag
TipKind tankTip(const PriceLearn &L, int f, int32_t day, int hour, float minNow, const TipParams &p, char *out,
                int outSize, int deadlineHour = 24);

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

// ---------------------------------------------------------------- Schichtplan

static const int MAX_SHIFT_RULES = 4;   // regelmäßige Schichten (Wochentage + Uhrzeit)
static const int MAX_SHIFT_DATES = 16;  // einzelne Schichten und freie Tage

struct ShiftRule {
  uint8_t mask;            // Bit 0 = Montag … Bit 6 = Sonntag
  uint16_t start, end;     // Minuten seit Mitternacht; end <= start = über Mitternacht
};
struct ShiftDate {
  int32_t day;             // Tage seit 1970
  uint16_t start, end;
  bool off;                // true = an diesem Tag frei (regelmäßige Schicht fällt aus)
};
struct ShiftPlan {
  int nRules, nDates;
  ShiftRule rules[MAX_SHIFT_RULES];
  ShiftDate dates[MAX_SHIFT_DATES];
};
struct Shift {
  int64_t start, end;      // lokale Zeit in Minuten seit 1970
};

// Format je Zeile: "W|Maske|Beginn|Ende" oder "D|JJJJ-MM-TT|Beginn|Ende|frei" (Zeiten in Minuten)
void parseShifts(const char *text, ShiftPlan &plan);
// Schicht, die an diesem Tag beginnt (Einzeltermin vor Regel). false = keine
bool shiftOnDay(const ShiftPlan &plan, int32_t day, Shift &out);
// Nächste Schicht, die noch nicht vorbei ist (läuft gerade oder beginnt in den nächsten 8 Tagen)
bool nextShift(const ShiftPlan &plan, int64_t nowMin, Shift &out);

// Wetter zu einer Fahrtzeit: 0 = unkritisch, 1 = Regen/Schnee, 2 = Glätte
struct HourWx {
  int temp, code, prob;
};
int tripLevel(const HourWx &w);
// "Glätte!", "Schnee", "Regen 40 %", "trocken"
void tripCond(const HourWx &w, char *out, int outSize);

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
// die nächste Schicht (heute/morgen), eigene Termine und Feiertage (7 Tage vorher).
// shift/nowMin: nächste Schicht und lokale Zeit in Minuten (shift = nullptr: keine).
// Füllt v.badge* und v.ninoToday.
void fillBadge(MainView &v, const Event *ev, int nEv, const Shift *shift = nullptr, int64_t nowMin = 0);

}  // namespace insights
