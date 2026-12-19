// Fernsehprogramm (Seite „Jetzt im TV“): Senderliste, Zeiten, Jetzt/Danach.
// Hardwareunabhängig, damit es am PC getestet werden kann (tools/preview).
#pragma once
#include <stdint.h>

namespace tv {

static const int MAX_CHANNELS = 20;  // höchstens 2 Seiten
static const int PER_PAGE = 10;
static const int MAX_ITEMS = 24;     // Sendungen je Sender im Abfragefenster

struct Channel {
  char id[12];
  char name[32];
};

// Voreinstellung: die großen 10 (Kennungen der Magenta-TV-Senderliste)
extern const char *DEFAULT_CHANNELS;

// Einstellung "tvc": je Sender eine Zeile "id|Name"
int parseChannels(const char *text, Channel *out, int max);

// Anzahl der TV-Seiten für n Sender (0 bei keinem Sender)
int pages(int nChannels);

// "2026-12-19 18:05:00 UTC+00:00" → Sekunden seit 1970 (UTC)
bool parseTime(const char *s, int64_t &epoch);
// Sekunden seit 1970 (UTC) → "YYYYMMDDHHmmss" (Format der Anfrage)
void fmtRequestTime(int64_t epoch, char *out, int n);

struct Item {
  int64_t start, end;  // UTC
  char title[64];
  char genre[24];      // erstes Genre, z. B. "Krimi"
};

// Läuft gerade (start <= now < end) bzw. kommt als Nächstes; -1 = keine
void nowNext(const Item *items, int n, int64_t now, int &nowIdx, int &nextIdx);

// "Krimi,Thriller" → "Krimi"
void firstGenre(const char *genres, char *out, int n);

}  // namespace tv
