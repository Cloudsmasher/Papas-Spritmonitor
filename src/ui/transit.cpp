#include "transit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace transit {

static void copy(char *dst, int n, const char *src, int len) {
  if (len >= n) len = n - 1;
  if (len < 0) len = 0;
  memcpy(dst, src, len);
  dst[len] = 0;
}

void sanitize(char *s) {
  for (; *s; s++)
    if (*s == '|' || *s == ';' || *s == '>' || *s == '\n' || *s == '\r') *s = ' ';
}

int parseConns(const char *text, Conn *out, int max) {
  int n = 0;
  const char *p = text;
  while (p && *p && n < max) {
    const char *eol = strchr(p, '\n');
    int len = eol ? (int)(eol - p) : (int)strlen(p);
    // Felder durch '|' getrennt
    const char *f[5];
    int fl[5], nf = 0;
    const char *q = p, *end = p + len;
    while (nf < 5) {
      const char *bar = (const char *)memchr(q, '|', end - q);
      f[nf] = q;
      fl[nf] = bar ? (int)(bar - q) : (int)(end - q);
      nf++;
      if (!bar) break;
      q = bar + 1;
    }
    if (nf >= 4 && fl[0] > 0 && fl[2] > 0) {
      Conn &c = out[n];
      memset(&c, 0, sizeof c);
      copy(c.fromId, sizeof c.fromId, f[0], fl[0]);
      copy(c.fromName, sizeof c.fromName, f[1], fl[1]);
      copy(c.toId, sizeof c.toId, f[2], fl[2]);
      copy(c.toName, sizeof c.toName, f[3], fl[3]);
      if (nf == 5) {
        // Linie>Richtung>Bahnsteig>Art;…
        const char *r = f[4], *rend = f[4] + fl[4];
        while (r < rend && c.nPairs < MAX_PAIRS) {
          const char *semi = (const char *)memchr(r, ';', rend - r);
          const char *pe = semi ? semi : rend;
          const char *g[4];
          int gl[4], ng = 0;
          const char *s = r;
          while (ng < 4) {
            const char *gt = (const char *)memchr(s, '>', pe - s);
            g[ng] = s;
            gl[ng] = gt ? (int)(gt - s) : (int)(pe - s);
            ng++;
            if (!gt) break;
            s = gt + 1;
          }
          if (ng == 4 && gl[0] > 0) {
            Pair &pr = c.pairs[c.nPairs++];
            copy(pr.line, sizeof pr.line, g[0], gl[0]);
            copy(pr.dir, sizeof pr.dir, g[1], gl[1]);
            copy(pr.plat, sizeof pr.plat, g[2], gl[2]);
            pr.kind = (uint8_t)atoi(g[3]);
          }
          r = semi ? semi + 1 : rend;
        }
      }
      n++;
    }
    p = eol ? eol + 1 : nullptr;
  }
  return n;
}

void appendConn(const Conn &c, char *out, int outSize) {
  int len = (int)strlen(out);
  int w = snprintf(out + len, outSize - len, "%s|%s|%s|%s|", c.fromId, c.fromName, c.toId, c.toName);
  if (w < 0 || len + w >= outSize) return;
  len += w;
  for (int i = 0; i < c.nPairs; i++) {
    const Pair &p = c.pairs[i];
    w = snprintf(out + len, outSize - len, "%s%s>%s>%s>%d", i ? ";" : "", p.line, p.dir, p.plat, p.kind);
    if (w < 0 || len + w >= outSize) return;
    len += w;
  }
  if (len + 1 < outSize) {
    out[len] = '\n';
    out[len + 1] = 0;
  }
}

bool parseDate(const char *s, int64_t &epoch) {
  if (!s) return false;
  const char *p = strchr(s, '(');
  if (!p) return false;
  char *end;
  long long ms = strtoll(p + 1, &end, 10);
  if (end == p + 1 || ms <= 0) return false;
  epoch = (int64_t)(ms / 1000);
  return true;
}

uint8_t kindOf(const char *mot) {
  if (!mot) return KIND_BUS;
  if (strcmp(mot, "Tram") == 0) return KIND_TRAM;
  if (strstr(mot, "Railway") || strcmp(mot, "Train") == 0 || strcmp(mot, "RapidTransit") == 0 ||
      strstr(mot, "Rail") || strstr(mot, "Train"))
    return KIND_TRAIN;
  return KIND_BUS;
}

bool matches(const Conn &c, const char *line, const char *dir, const char *plat) {
  for (int i = 0; i < c.nPairs; i++) {
    const Pair &p = c.pairs[i];
    if (strcmp(p.line, line ? line : "") != 0) continue;
    if (dir && p.dir[0] && strcmp(p.dir, dir) == 0) return true;
    if (plat && plat[0] && p.plat[0] && strcmp(p.plat, plat) == 0) return true;
  }
  return false;
}

bool multiLine(const Conn &c) {
  for (int i = 1; i < c.nPairs; i++)
    if (strcmp(c.pairs[i].line, c.pairs[0].line) != 0) return true;
  return false;
}

void badge(const Conn &c, char *out, int n) {
  if (!c.nPairs) {
    snprintf(out, n, "?");
    return;
  }
  if (!multiLine(c)) {
    snprintf(out, n, "%s", c.pairs[0].line);
    return;
  }
  // mehrere Linien: gemeinsamer Anfangsbuchstabe (S1, S2 → "S"), sonst die Art
  char first = c.pairs[0].line[0];
  bool same = first != 0;
  for (int i = 1; i < c.nPairs; i++)
    if (c.pairs[i].line[0] != first) same = false;
  if (same && (first < '0' || first > '9')) snprintf(out, n, "%c", first);
  else snprintf(out, n, "%s", c.pairs[0].kind == KIND_TRAIN ? "Zug" : (c.pairs[0].kind == KIND_TRAM ? "Tram" : "Bus"));
}

int upcoming(const Dep *deps, int nDeps, int64_t now, int *idxOut, int n) {
  int k = 0;
  // Abfahrten liegen zeitlich sortiert vor; vergangene überspringen
  for (int i = 0; i < nDeps && k < n; i++) {
    int64_t real = deps[i].sched + (deps[i].cancelled ? 0 : deps[i].delay * 60);
    if (real + 30 < now) continue;
    idxOut[k++] = i;
  }
  return k;
}

void displayName(const char *in, char *out, int n) {
  if (n <= 0) return;
  static const char *pre = "S-Bahnhof ";
  size_t l = strlen(pre);
  if (strncmp(in, pre, l) == 0 && in[l]) in += l;
  snprintf(out, n, "%s", in);
}

}  // namespace transit
