// Datumsfunktionen und gesetzliche Feiertage in Sachsen (offline berechnet)
#pragma once
#include <stdint.h>

namespace cal {
// Tage seit 1970-01-01 (proleptischer Gregorianischer Kalender)
int32_t daysFromCivil(int y, int m, int d);
void civilFromDays(int32_t z, int &y, int &m, int &d);
// 0 = Montag … 6 = Sonntag
int weekday(int y, int m, int d);
int isoWeek(int y, int m, int d);
void easterSunday(int year, int &month, int &day);
// Name des Feiertags oder nullptr
const char *holidaySachsen(int y, int m, int d);
// Sucht den nächsten Feiertag ab heute (0 = heute) bis maxDays. true, wenn gefunden.
bool nextHolidaySachsen(int y, int m, int d, int maxDays, const char *&name, int &inDays);

extern const char *const WEEKDAY_LONG[7];   // Montag …
extern const char *const WEEKDAY_SHORT[7];  // Mo …
extern const char *const MONTH_LONG[12];    // Januar …
}  // namespace cal
