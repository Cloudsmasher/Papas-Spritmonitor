#include "insights.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "calendar.h"

namespace insights {

// ---------------------------------------------------------------- Preis-Lernen

static const float ALPHA = 0.2f;    // Gewicht einer neuen Messung je Stunde (~ die letzten 2–3 Tage)
static const int MIN_DAYS = 3;      // so viele Tage mit Messungen, bevor ein Tipp erscheint
static const int MIN_HOURS = 6;     // so viele Stunden mit genug Messungen
static const int TOL = 10;          // 1 ct Toleranz (Einheit 0,1 ct)

static DayStat *slotFor(PriceLearn &L, int32_t day) {
  DayStat *oldest = &L.days[0];
  for (auto &d : L.days) {
    if (d.day == day) return &d;
    if (d.day < oldest->day) oldest = &d;
  }
  memset(oldest, 0, sizeof *oldest);
  oldest->day = day;
  return oldest;
}

// Niveau der Vortage: Mittel der günstigsten Preise der letzten (bis zu 3) Tage
static float prevRef(const PriceLearn &L, int f, int32_t day, int &nDays) {
  nDays = 0;
  float sum = 0;
  for (int back = 1; back <= 7 && nDays < 3; back++)
    for (auto &d : L.days)
      if (d.day == day - back && d.n[f]) {
        sum += d.sumMin[f] / d.n[f];
        nDays++;
      }
  return nDays ? sum / nDays : 0;
}

static int daysWithData(const PriceLearn &L, int f, int32_t day) {
  int n = 0;
  for (auto &d : L.days)
    if (d.day && d.day <= day && d.day > day - LEARN_DAYS && d.n[f]) n++;
  return n;
}

void learnAdd(PriceLearn &L, int32_t day, int hour, const float avg[3], const float minP[3]) {
  if (hour < 0 || hour > 23) return;
  DayStat *cur = slotFor(L, day);
  for (int f = 0; f < 3; f++) {
    if (minP[f] <= 0 || avg[f] <= 0) continue;
    int nRef;
    float ref = prevRef(L, f, day, nRef);
    if (nRef) {
      float dev = (minP[f] - ref) * 1000.0f;  // in 0,1 ct
      if (dev > 3000) dev = 3000;
      if (dev < -3000) dev = -3000;
      int16_t &h = L.hdev[f][hour];
      uint8_t &c = L.hcnt[f][hour];
      h = c == 0 ? (int16_t)lroundf(dev) : (int16_t)lroundf(h + (dev - h) * ALPHA);
      if (c < 255) c++;
    }
    cur->sumAvg[f] += avg[f];
    cur->sumMin[f] += minP[f];
    cur->n[f]++;
  }
}

static bool inNight(int hour, const TipParams &p) {
  if (!p.nightEnabled) return false;
  int m = hour * 60 + 30;
  if (p.nightFromMin <= p.nightToMin) return m >= p.nightFromMin && m < p.nightToMin;
  return m >= p.nightFromMin || m < p.nightToMin;
}

TipKind tankTip(const PriceLearn &L, int f, int32_t day, int hour, float minNow, const TipParams &p, char *out,
                int outSize, int deadlineHour) {
  out[0] = 0;
  if (minNow <= 0) return TIP_NONE;
  int nRef;
  float ref = prevRef(L, f, day, nRef);
  int nd = daysWithData(L, f, day);
  bool valid[24];
  int nValid = 0, best = 0, worst = 0, bestH = -1;
  for (int h = 0; h < 24; h++) {
    valid[h] = L.hcnt[f][h] >= 2 && !inNight(h, p);
    if (!valid[h]) continue;
    int v = L.hdev[f][h];
    if (bestH < 0 || v < best) {
      best = v;
      bestH = h;
    }
    if (nValid == 0 || v > worst) worst = v;
    nValid++;
  }
  if (!nRef || nd < MIN_DAYS || nValid < MIN_HOURS) {
    int left = MIN_DAYS - nd;
    if (left < 1) left = 1;
    snprintf(out, outSize, "Ich lerne noch die günstigsten Tankzeiten (noch ca. %d %s)", left,
             left == 1 ? "Tag" : "Tage");
    return TIP_LEARN;
  }
  if (worst - best < 20) {
    snprintf(out, outSize, "Die Preise schwanken kaum über den Tag – tanken, wann es passt");
    return TIP_FLAT;
  }
  // zusammenhängendes günstiges Zeitfenster um die beste Stunde
  int ws = bestH, we = bestH;
  while (ws > 0 && valid[ws - 1] && L.hdev[f][ws - 1] <= best + TOL) ws--;
  while (we < 23 && valid[we + 1] && L.hdev[f][we + 1] <= best + TOL) we++;

  int cur = (int)lroundf((minNow - ref) * 1000.0f);
  if (cur <= best + TOL) {
    snprintf(out, outSize, "Jetzt tanken – günstiger wird es heute kaum");
    return TIP_NOW;
  }
  for (int h = hour + 1; h < 24 && h < deadlineHour; h++) {
    if (!valid[h] || L.hdev[f][h] > best + TOL) continue;
    int save = cur - L.hdev[f][h];
    if (save >= 15) {
      snprintf(out, outSize, "Warten lohnt: ab ca. %d Uhr meist %d ct günstiger", h, (int)lroundf(save / 10.0f));
      return TIP_WAIT;
    }
    break;
  }
  int over = (int)lroundf((cur - best) / 10.0f);
  if (over < 1) over = 1;
  snprintf(out, outSize, "Meist am günstigsten %d–%d Uhr · jetzt %d ct darüber", ws, we + 1, over);
  return TIP_INFO;
}

bool weekTrend(const PriceLearn &L, int f, int32_t day, float avgNow, float &diffCt) {
  float today = avgNow, sum = 0;
  int n = 0;
  for (auto &d : L.days) {
    if (!d.n[f]) continue;
    if (d.day == day) today = d.sumAvg[f] / d.n[f];
    else if (d.day < day && d.day >= day - 7) {
      sum += d.sumAvg[f] / d.n[f];
      n++;
    }
  }
  if (n < 3 || today <= 0) return false;
  diffCt = (today - sum / n) * 100.0f;
  return true;
}

// ---------------------------------------------------------------- Glätte

static bool isFreezing(int c) { return c == 56 || c == 57 || c == 66 || c == 67; }
static bool isWet(int c, int rain) { return (c >= 51 && c <= 67) || (c >= 71 && c <= 86) || c >= 95 || rain >= 50; }

static int iceLevel(const DayWeather &d) {
  if (isFreezing(d.code)) return 2;
  if (d.tmin <= 1.0f && isWet(d.code, d.rainProb)) return 1;
  return 0;
}

int iceWarning(const DayWeather &today, const DayWeather &tomorrow, int hourNow, char *out, int outSize) {
  out[0] = 0;
  int lv = hourNow < 20 ? iceLevel(today) : 0;
  const char *when = "heute";
  if (!lv) {
    lv = iceLevel(tomorrow);
    when = "morgen";
  }
  if (lv == 2) snprintf(out, outSize, "Glatteisgefahr %s", when);
  else if (lv == 1) snprintf(out, outSize, "Glättegefahr %s", when);
  return lv;
}

// ---------------------------------------------------------------- Schichtplan

void parseShifts(const char *text, ShiftPlan &plan) {
  plan.nRules = plan.nDates = 0;
  const char *p = text;
  while (p && *p) {
    const char *end = strchr(p, '\n');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    char line[64];
    if (len >= sizeof line) len = sizeof line - 1;
    memcpy(line, p, len);
    line[len] = 0;
    p = end ? end + 1 : nullptr;
    char *f[6];
    int nf = 0;
    for (char *q = line; nf < 6;) {
      f[nf++] = q;
      char *bar = strchr(q, '|');
      if (!bar) break;
      *bar = 0;
      q = bar + 1;
    }
    if (line[0] == 'W' && nf >= 4 && plan.nRules < MAX_SHIFT_RULES) {
      ShiftRule &r = plan.rules[plan.nRules];
      r.mask = (uint8_t)(atoi(f[1]) & 0x7F);
      r.start = (uint16_t)(atoi(f[2]) % 1440);
      r.end = (uint16_t)(atoi(f[3]) % 1440);
      if (r.mask) plan.nRules++;
    } else if (line[0] == 'D' && nf >= 5 && plan.nDates < MAX_SHIFT_DATES && strlen(f[1]) == 10) {
      ShiftDate &d = plan.dates[plan.nDates];
      d.day = cal::daysFromCivil(atoi(f[1]), atoi(f[1] + 5), atoi(f[1] + 8));
      d.start = (uint16_t)(atoi(f[2]) % 1440);
      d.end = (uint16_t)(atoi(f[3]) % 1440);
      d.off = f[4][0] == '1';
      plan.nDates++;
    }
  }
}

static Shift makeShift(int32_t day, int start, int end) {
  Shift s;
  s.start = (int64_t)day * 1440 + start;
  s.end = (int64_t)day * 1440 + end + (end <= start ? 1440 : 0);
  return s;
}

bool shiftOnDay(const ShiftPlan &plan, int32_t day, Shift &out) {
  for (int i = 0; i < plan.nDates; i++) {
    const ShiftDate &d = plan.dates[i];
    if (d.day != day) continue;
    if (d.off) return false;  // frei: die regelmäßige Schicht fällt aus
    out = makeShift(day, d.start, d.end);
    return true;
  }
  int wd = (int)(((day + 3) % 7 + 7) % 7);  // 1.1.1970 war ein Donnerstag; 0 = Montag
  for (int i = 0; i < plan.nRules; i++)
    if (plan.rules[i].mask & (1 << wd)) {
      out = makeShift(day, plan.rules[i].start, plan.rules[i].end);
      return true;
    }
  return false;
}

bool nextShift(const ShiftPlan &plan, int64_t nowMin, Shift &out) {
  int32_t today = (int32_t)(nowMin / 1440);
  for (int32_t d = today - 1; d <= today + 8; d++) {
    Shift s;
    if (shiftOnDay(plan, d, s) && s.end > nowMin) {
      out = s;
      return true;
    }
  }
  return false;
}

int tripLevel(const HourWx &w) {
  if (isFreezing(w.code)) return 2;
  bool wet = isWet(w.code, w.prob >= 40 ? 50 : 0);
  if (w.temp <= 1 && wet) return 2;
  return wet ? 1 : 0;
}

void tripCond(const HourWx &w, char *out, int outSize) {
  int lv = tripLevel(w);
  bool snow = (w.code >= 71 && w.code <= 77) || w.code == 85 || w.code == 86;
  if (lv == 2) snprintf(out, outSize, "Glätte!");
  else if (snow) snprintf(out, outSize, "Schnee");
  else if (lv == 1) snprintf(out, outSize, "Regen %d %%", w.prob);
  else snprintf(out, outSize, "trocken");
}

// ---------------------------------------------------------------- Termine

int parseEvents(const char *text, Event *out, int max) {
  int n = 0;
  const char *p = text;
  while (p && *p && n < max) {
    const char *end = strchr(p, '\n');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    char line[96];
    if (len >= sizeof line) len = sizeof line - 1;
    memcpy(line, p, len);
    line[len] = 0;
    p = end ? end + 1 : nullptr;
    // "JJJJ-MM-TT|1|Name"
    char *a = strchr(line, '|');
    if (!a) continue;
    char *b = strchr(a + 1, '|');
    if (!b || strlen(line) < 10) continue;
    Event &e = out[n];
    e.year = (uint16_t)atoi(line);
    e.month = (uint8_t)atoi(line + 5);
    e.day = (uint8_t)atoi(line + 8);
    e.yearly = a[1] == '1';
    snprintf(e.name, sizeof e.name, "%s", b + 1);
    if (e.month < 1 || e.month > 12 || e.day < 1 || e.day > 31 || !e.name[0]) continue;
    n++;
  }
  return n;
}

// Tage bis zum nächsten Auftreten (jährlich) bzw. bis zum Datum (einmalig); -1 = vorbei
static int daysUntil(int y, int m, int d, const Event &e) {
  int32_t today = cal::daysFromCivil(y, m, d);
  if (!e.yearly) {
    int32_t t = cal::daysFromCivil(e.year, e.month, e.day);
    return t >= today ? (int)(t - today) : -1;
  }
  int32_t t = cal::daysFromCivil(y, e.month, e.day);
  if (t < today) t = cal::daysFromCivil(y + 1, e.month, e.day);
  return (int)(t - today);
}

static void fmtClock(int minOfDay, char *out, int n) {
  int h = minOfDay / 60, m = minOfDay % 60;
  if (m) snprintf(out, n, "%d:%02d", h, m);
  else snprintf(out, n, "%d", h);
}

void fillBadge(MainView &v, const Event *ev, int nEv, const Shift *shift, int64_t nowMin) {
  v.badgeKind = BADGE_NONE;
  v.badgeName[0] = v.badgeWhen[0] = 0;
  v.ninoToday = false;

  struct Cand {
    BadgeKind kind;
    const char *name;
    int in;
  } best = {BADGE_NONE, "", 999};
  // Rang: heute zuerst (Nino vor Terminen vor Feiertagen), dann Ninos Geburtstag, dann das Nächste
  auto score = [](const Cand &c) {
    if (c.in == 0) return c.kind == BADGE_NINO ? 0 : (c.kind == BADGE_SHIFT ? 1 : (c.kind == BADGE_EVENT ? 2 : 3));
    if (c.kind == BADGE_NINO) return 10;
    if (c.kind == BADGE_SHIFT) return 15;
    return 20 + c.in * 2 + (c.kind == BADGE_HOLIDAY ? 1 : 0);
  };
  auto consider = [&](const Cand &c) {
    if (best.kind == BADGE_NONE || score(c) < score(best)) best = c;
  };

  Event nino = {0, 4, 25, true, "Ninos Geburtstag"};
  int in = daysUntil(v.year, v.month, v.day, nino);
  if (in >= 0 && in <= 14) consider({BADGE_NINO, "Ninos Geburtstag", in});
  v.ninoToday = in == 0;

  for (int i = 0; i < nEv; i++) {
    int d = daysUntil(v.year, v.month, v.day, ev[i]);
    if (d >= 0 && d <= 7) consider({BADGE_EVENT, ev[i].name, d});
  }
  const char *hname;
  int hin;
  if (cal::nextHolidaySachsen(v.year, v.month, v.day, 7, hname, hin)) consider({BADGE_HOLIDAY, hname, hin});

  // Schicht: läuft gerade, heute oder morgen
  char shiftWhen[40] = "";
  if (shift) {
    int32_t today = cal::daysFromCivil(v.year, v.month, v.day);
    int32_t sday = (int32_t)(shift->start / 1440);
    char a[12], b[12];
    fmtClock((int)(shift->start % 1440), a, sizeof a);
    fmtClock((int)(shift->end % 1440), b, sizeof b);
    if (shift->start <= nowMin) {
      snprintf(shiftWhen, sizeof shiftWhen, "bis %s Uhr", b);
      consider({BADGE_SHIFT, "Schicht läuft", 0});
    } else if (sday - today <= 1) {
      snprintf(shiftWhen, sizeof shiftWhen, "%s %s–%s Uhr", sday == today ? "heute" : "morgen", a, b);
      consider({BADGE_SHIFT, "Schicht", (int)(sday - today)});
    }
  }

  if (best.kind == BADGE_NONE) return;
  v.badgeKind = best.kind;
  if (best.kind == BADGE_SHIFT) {
    snprintf(v.badgeName, sizeof v.badgeName, "%s", best.name);
    snprintf(v.badgeWhen, sizeof v.badgeWhen, "%s", shiftWhen);
    return;
  }
  snprintf(v.badgeName, sizeof v.badgeName, "%s", best.name);
  if (best.in == 0) snprintf(v.badgeWhen, sizeof v.badgeWhen, "heute");
  else if (best.in == 1) snprintf(v.badgeWhen, sizeof v.badgeWhen, "morgen");
  else snprintf(v.badgeWhen, sizeof v.badgeWhen, "in %d Tagen", best.in);
}

}  // namespace insights
