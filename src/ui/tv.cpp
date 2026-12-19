#include "tv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calendar.h"

namespace tv {

const char *DEFAULT_CHANNELS =
    "373|Das Erste\n408|ZDF\n404|RTL\n381|SAT.1\n374|ProSieben\n385|VOX\n405|Kabel Eins\n382|RTLZWEI\n"
    "370|MDR Sachsen\n392|3sat\n";

int parseChannels(const char *text, Channel *out, int max) {
  int n = 0;
  const char *p = text ? text : "";
  while (*p && n < max) {
    const char *eol = strchr(p, '\n');
    if (!eol) eol = p + strlen(p);
    const char *bar = (const char *)memchr(p, '|', eol - p);
    if (bar && bar > p && eol > bar + 1) {
      Channel &c = out[n];
      int li = (int)(bar - p), ln = (int)(eol - bar - 1);
      if (li >= (int)sizeof c.id) li = sizeof c.id - 1;
      if (ln >= (int)sizeof c.name) ln = sizeof c.name - 1;
      memcpy(c.id, p, li);
      c.id[li] = 0;
      memcpy(c.name, bar + 1, ln);
      c.name[ln] = 0;
      if (c.name[ln - 1] == '\r') c.name[ln - 1] = 0;
      n++;
    }
    p = *eol ? eol + 1 : eol;
  }
  return n;
}

int pages(int nChannels) { return nChannels <= 0 ? 0 : (nChannels + PER_PAGE - 1) / PER_PAGE; }

bool parseTime(const char *s, int64_t &epoch) {
  int y, mo, d, h, mi, se;
  if (!s || sscanf(s, "%d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6) return false;
  if (y < 2000 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
  epoch = (int64_t)cal::daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + se;
  // Zeitzonenangabe "UTC+01:00" berücksichtigen (die Abfrage verlangt UTC, sicher ist sicher)
  const char *u = strstr(s, "UTC");
  if (u && (u[3] == '+' || u[3] == '-')) {
    int oh = 0, om = 0;
    if (sscanf(u + 4, "%d:%d", &oh, &om) >= 1) {
      int64_t off = oh * 3600 + om * 60;
      epoch += u[3] == '+' ? -off : off;
    }
  }
  return true;
}

void fmtRequestTime(int64_t epoch, char *out, int n) {
  int64_t days = epoch >= 0 ? epoch / 86400 : (epoch - 86399) / 86400;
  int sec = (int)(epoch - days * 86400);
  int y, m, d;
  cal::civilFromDays((int32_t)days, y, m, d);
  snprintf(out, n, "%04d%02d%02d%02d%02d%02d", y, m, d, sec / 3600, sec / 60 % 60, sec % 60);
}

void nowNext(const Item *items, int n, int64_t now, int &nowIdx, int &nextIdx) {
  nowIdx = nextIdx = -1;
  for (int i = 0; i < n; i++) {
    if (items[i].start <= now && now < items[i].end) {
      if (nowIdx < 0 || items[i].start > items[nowIdx].start) nowIdx = i;
    }
  }
  int64_t after = nowIdx >= 0 ? items[nowIdx].start : now;
  for (int i = 0; i < n; i++) {
    if (i == nowIdx || items[i].start <= after || items[i].start < now) continue;
    if (nextIdx < 0 || items[i].start < items[nextIdx].start) nextIdx = i;
  }
}

void firstGenre(const char *genres, char *out, int n) {
  if (n <= 0) return;
  const char *g = genres ? genres : "";
  int len = 0;
  while (g[len] && g[len] != ',') len++;
  if (len >= n) len = n - 1;
  memcpy(out, g, len);
  out[len] = 0;
}

}  // namespace tv
