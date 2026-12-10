#include "schedule.h"

namespace sched {

static const int MIN_GAP_S = 5 * 60;   // Tankerkönig: mindestens 5 Minuten Abstand
static const int JITTER_S = 4 * 60;    // ±4 Minuten

static int minuteOfDay(int64_t t) { return (int)(((t % 86400) + 86400) % 86400 / 60); }

bool inNight(int64_t t, const Params &p) {
  if (!p.nightEnabled || p.nightFromMin == p.nightToMin) return false;
  int m = minuteOfDay(t);
  if (p.nightFromMin < p.nightToMin) return m >= p.nightFromMin && m < p.nightToMin;
  return m >= p.nightFromMin || m < p.nightToMin;  // über Mitternacht
}

static int64_t randRange(RandomFn rnd, int64_t lo, int64_t hi) {  // inklusive
  if (hi <= lo) return lo;
  return lo + (int64_t)(rnd() % (uint32_t)(hi - lo + 1));
}

// Verschiebt Zeiten, die bis zu 2 Minuten um :00 oder :30 liegen
static int64_t avoidRoundTimes(int64_t t, RandomFn rnd) {
  int secOfHalfHour = (int)(((t % 1800) + 1800) % 1800);
  if (secOfHalfHour >= 1800 - 120) t += (1800 - secOfHalfHour) + 120 + randRange(rnd, 20, 150);
  else if (secOfHalfHour <= 120) t += (120 - secOfHalfHour) + randRange(rnd, 20, 150);
  return t;
}

int64_t nextWake(int64_t now, const Params &p, RandomFn rnd) {
  int interval = p.intervalMin < 10 ? 10 : p.intervalMin;
  int64_t step = (int64_t)interval * 60;
  int64_t off = (int64_t)(((p.deviceOffset % interval) + interval) % interval) * 60;
  // nächster Rasterpunkt (Tagesminuten + Offset), mit Mindestabstand
  int64_t dayStart = now - (((now % 86400) + 86400) % 86400);
  int64_t t = dayStart + off;
  while (t < now + MIN_GAP_S + JITTER_S) t += step;
  t += randRange(rnd, -JITTER_S, JITTER_S) + randRange(rnd, 0, 59);
  if (t < now + MIN_GAP_S) t = now + MIN_GAP_S + randRange(rnd, 0, 59);

  if (inNight(t, p)) {
    // Nachtpause: erst nach deren Ende wieder aufwachen
    int64_t ds = t - (((t % 86400) + 86400) % 86400);
    int64_t end = ds + (int64_t)p.nightToMin * 60;
    if (end <= t) end += 86400;
    t = end + off % (15 * 60) + randRange(rnd, 60, 6 * 60);
  }
  return avoidRoundTimes(t, rnd);
}

}  // namespace sched
