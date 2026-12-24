// Sonderseiten zu festen Terminen und Zeiten für die automatische Update-Suche.
// Ohne Hardware, in tools/preview getestet. Zeiten als „lokale Epoche“ (Sekunden, Tage seit 1970 · 86400 + Uhrzeit).
#pragma once
#include <stdint.h>

#include "calendar.h"

namespace special {

enum Kind : uint8_t { NONE = 0, XMAS = 1, NEWYEAR = 2 };

// Weihnachtsbild: 24.12. ab 16:00 bis Ende 26.12. · Neujahrsbild: 1.1. ab 0:00 bis Ende 1.1.
static const int XMAS_START_HOUR = 16;

inline Kind at(int month, int day, int hour) {
  if (month == 12 && ((day == 24 && hour >= XMAS_START_HOUR) || day == 25 || day == 26)) return XMAS;
  if (month == 1 && day == 1) return NEWYEAR;
  return NONE;
}

inline Kind atLocal(int64_t local) {
  int64_t days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
  int y, m, d;
  cal::civilFromDays((int32_t)days, y, m, d);
  return at(m, d, (int)((local - days * 86400) / 3600));
}

// Nächster Beginn einer Sonderseite nach local (lokale Epoche)
inline int64_t nextStart(int64_t local) {
  int64_t days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
  int y, m, d;
  cal::civilFromDays((int32_t)days, y, m, d);
  for (int yy = y; yy <= y + 1; yy++) {
    int64_t ny = (int64_t)cal::daysFromCivil(yy, 1, 1) * 86400;
    if (ny > local) return ny;
    int64_t s = (int64_t)cal::daysFromCivil(yy, 12, 24) * 86400 + XMAS_START_HOUR * 3600;
    if (s > local) return s;
  }
  return 0;
}

// Automatische Update-Suche täglich um 12 und 21 Uhr, je Gerät ein paar Minuten später (offsetMin 0–9)
static const int UPDATE_HOURS[2] = {12, 21};

inline int64_t nextUpdateCheck(int64_t local, int offsetMin) {
  int64_t days = local >= 0 ? local / 86400 : (local - 86399) / 86400;
  for (int64_t dd = days; dd <= days + 1; dd++)
    for (int h : UPDATE_HOURS) {
      int64_t t = dd * 86400 + h * 3600 + offsetMin * 60;
      if (t > local) return t;
    }
  return 0;
}

}  // namespace special
