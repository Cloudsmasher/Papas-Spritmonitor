// Berechnung der nächsten Weckzeit mit Zufallsanteil (Tankerkönig-Vorgabe:
// keine glatten Uhrzeiten, keine festen Raster über viele Geräte hinweg).
#pragma once
#include <stdint.h>

namespace sched {

struct Params {
  int intervalMin;    // Basisintervall, z. B. 30
  int deviceOffset;   // fester Minuten-Offset je Gerät (0 … intervalMin-1)
  bool nightEnabled;
  int nightFromMin;   // Minuten seit Mitternacht, z. B. 22*60
  int nightToMin;     // z. B. 6*60
};

typedef uint32_t (*RandomFn)();

// localNow: lokale Zeit als "Sekunden seit 1970" (UTC-Epoche + Zeitzonenversatz).
// Ergebnis ebenfalls in lokaler Zeit.
int64_t nextWake(int64_t localNow, const Params &p, RandomFn rnd);

bool inNight(int64_t localTime, const Params &p);

}  // namespace sched
