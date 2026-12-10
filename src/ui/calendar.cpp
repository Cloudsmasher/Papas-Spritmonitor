#include "calendar.h"

namespace cal {

const char *const WEEKDAY_LONG[7] = {"Montag", "Dienstag", "Mittwoch", "Donnerstag",
                                     "Freitag", "Samstag", "Sonntag"};
const char *const WEEKDAY_SHORT[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
const char *const MONTH_LONG[12] = {"Januar", "Februar", "März", "April", "Mai", "Juni",
                                    "Juli", "August", "September", "Oktober", "November",
                                    "Dezember"};

// Algorithmen nach Howard Hinnant (chrono-compatible low-level date algorithms)
int32_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

void civilFromDays(int32_t z, int &y, int &m, int &d) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t yy = (int32_t)yoe + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp < 10 ? mp + 3 : mp - 9);
  y = (int)(yy + (m <= 2));
}

int weekday(int y, int m, int d) {
  int32_t z = daysFromCivil(y, m, d);
  // 1970-01-01 war ein Donnerstag (3)
  int w = (int)((z % 7 + 7 + 3) % 7);
  return w;
}

int isoWeek(int y, int m, int d) {
  int32_t z = daysFromCivil(y, m, d);
  int wd = weekday(y, m, d);
  // Donnerstag derselben Woche bestimmt das Jahr
  int32_t thu = z - wd + 3;
  int ty, tm, td;
  civilFromDays(thu, ty, tm, td);
  int32_t jan1 = daysFromCivil(ty, 1, 1);
  return (int)((thu - jan1) / 7 + 1);
}

// Gauß/Meeus (anonymer Gregorianischer Algorithmus)
void easterSunday(int year, int &month, int &day) {
  int a = year % 19;
  int b = year / 100, c = year % 100;
  int d = b / 4, e = b % 4;
  int f = (b + 8) / 25;
  int g = (b - f + 1) / 3;
  int h = (19 * a + b - d - g + 15) % 30;
  int i = c / 4, k = c % 4;
  int l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  month = (h + l - 7 * m + 114) / 31;
  day = ((h + l - 7 * m + 114) % 31) + 1;
}

const char *holidaySachsen(int y, int m, int d) {
  if (m == 1 && d == 1) return "Neujahr";
  if (m == 5 && d == 1) return "Tag der Arbeit";
  if (m == 10 && d == 3) return "Tag der Deutschen Einheit";
  if (m == 10 && d == 31) return "Reformationstag";
  if (m == 12 && d == 25) return "1. Weihnachtstag";
  if (m == 12 && d == 26) return "2. Weihnachtstag";
  // Buß- und Bettag: Mittwoch zwischen 16. und 22. November
  if (m == 11 && d >= 16 && d <= 22 && weekday(y, m, d) == 2) return "Buß- und Bettag";
  int em, ed;
  easterSunday(y, em, ed);
  int32_t diff = daysFromCivil(y, m, d) - daysFromCivil(y, em, ed);
  switch (diff) {
    case -2: return "Karfreitag";
    case 1: return "Ostermontag";
    case 39: return "Christi Himmelfahrt";
    case 50: return "Pfingstmontag";
    default: break;
  }
  return nullptr;  // Fronleichnam bewusst nicht (gilt nur in einzelnen Gemeinden)
}

bool nextHolidaySachsen(int y, int m, int d, int maxDays, const char *&name, int &inDays) {
  int32_t z = daysFromCivil(y, m, d);
  for (int i = 0; i <= maxDays; i++) {
    int yy, mm, dd;
    civilFromDays(z + i, yy, mm, dd);
    const char *n = holidaySachsen(yy, mm, dd);
    if (n) {
      name = n;
      inDays = i;
      return true;
    }
  }
  return false;
}

}  // namespace cal
