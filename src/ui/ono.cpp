#include "ono.h"

#include <stdlib.h>
#include <string.h>

namespace ono {

// Liest "  1<sup>502</sup>" ab p → 1.502
static bool readSupNumber(const char *p, const char *end, float &out) {
  while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
  if (p >= end || *p < '0' || *p > '9') return false;
  long whole = 0;
  while (p < end && *p >= '0' && *p <= '9') whole = whole * 10 + (*p++ - '0');
  if (end - p < 5 || strncmp(p, "<sup>", 5) != 0) return false;
  p += 5;
  long frac = 0, div = 1;
  while (p < end && *p >= '0' && *p <= '9' && div < 100000) {
    frac = frac * 10 + (*p++ - '0');
    div *= 10;
  }
  if (div == 1) return false;
  out = (float)whole + (float)frac / (float)div;
  return true;
}

bool parseEur(const char *html, const char *fuelName, float &eur) {
  size_t nl = strlen(fuelName);
  const char *p = html;
  while ((p = strstr(p, fuelName)) != nullptr) {
    const char *after = p + nl;
    // exakter Treffer: davor '>', danach nur Leerraum bis '<'
    bool startOk = p > html && p[-1] == '>';
    const char *q = after;
    while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
    if (!startOk || *q != '<') {
      p = after;
      continue;
    }
    // Preisfelder nur bis zum nächsten Eintrag suchen
    const char *next = strstr(q, "divrow2");
    const char *end = next ? next : q + strlen(q);
    const char *eu = strstr(q, "divpriceeu");
    if (!eu || eu > end) return false;
    const char *gt = strchr(eu, '>');
    if (!gt || gt > end) return false;
    float v;
    if (!readSupNumber(gt + 1, end, v)) return false;
    if (v < 1.0f || v > 3.0f) return false;
    eur = v;
    return true;
  }
  return false;
}

}  // namespace ono
