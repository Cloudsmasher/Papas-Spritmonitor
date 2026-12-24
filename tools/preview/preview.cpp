// Rendert alle Bildschirme mit Beispieldaten als PPM-Bilder (am PC, ohne Display).
// Bauen und starten: tools/preview/run.sh
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include <string.h>

#include "../../src/ui/calendar.h"
#include "../../src/ui/render.h"
#include "../../src/ui/schedule.h"
#include "../../src/ui/ono.h"
#include "../../src/ui/insights.h"
#include "../../src/ui/transit.h"
#include "../../src/ui/tv.h"
#include "../../src/ui/radar.h"
#include "../../src/ui/rescue_logic.h"
#include "../../src/ui/special.h"
#include <zlib.h>
#include "../../src/version.h"
#include <stdlib.h>

class PpmCanvas : public Canvas {
 public:
  uint8_t px[W * H];
  void setPixel(int x, int y, Color c) override {
    if (x >= 0 && y >= 0 && x < W && y < H) px[y * W + x] = c;
  }
  void save(const char *path) {
    // ungefähre Farben des Spectra-6-Panels
    static const uint8_t pal[6][3] = {{245, 245, 240}, {20, 20, 20},  {200, 30, 30},
                                      {235, 200, 0},   {30, 140, 60}, {30, 70, 180}};
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) fwrite(pal[px[i]], 1, 3, f);
    fclose(f);
  }
};

static void check(bool ok, const char *what) {
  printf("%s %s\n", ok ? "OK  " : "FEHLER", what);
}

static void testCalendar() {
  int m, d;
  cal::easterSunday(2026, m, d);
  check(m == 4 && d == 5, "Ostern 2026 = 05.04.");
  check(cal::holidaySachsen(2026, 4, 3) != nullptr, "Karfreitag 03.04.2026");
  check(cal::holidaySachsen(2026, 4, 6) != nullptr, "Ostermontag 06.04.2026");
  check(cal::holidaySachsen(2026, 5, 14) != nullptr, "Himmelfahrt 14.05.2026");
  check(cal::holidaySachsen(2026, 5, 25) != nullptr, "Pfingstmontag 25.05.2026");
  check(cal::holidaySachsen(2027, 11, 17) != nullptr, "Buß- und Bettag 17.11.2027");
  check(cal::holidaySachsen(2026, 11, 18) != nullptr, "Buß- und Bettag 18.11.2026");
  check(cal::holidaySachsen(2026, 6, 4) == nullptr, "Fronleichnam 04.06.2026 kein Feiertag");
  check(cal::isoWeek(2026, 12, 18) == 51, "KW 51 am 18.12.2026");
  check(cal::isoWeek(2027, 1, 1) == 53, "KW 53 am 01.01.2027");
  check(cal::weekday(2026, 12, 18) == 4, "18.12.2026 ist Freitag");
}

static uint32_t rngState = 12345;
static uint32_t rng() {
  rngState = rngState * 1103515245u + 12345u;
  return rngState >> 8;
}

static void testSchedule() {
  sched::Params p{30, 17, true, 22 * 60, 6 * 60};
  int64_t day = (int64_t)cal::daysFromCivil(2026, 12, 18) * 86400;
  bool ok = true;
  for (int i = 0; i < 2000; i++) {
    int64_t now = day + (int64_t)(rng() % 86400);
    int64_t t = sched::nextWake(now, p, rng);
    int s = (int)(t % 1800);
    if (t - now < 300) ok = false;
    if (s < 120 || s > 1800 - 120) ok = false;
    if (sched::inNight(t, p)) ok = false;
  }
  check(ok, "Weckzeiten: >=5 min, nicht um :00/:30, nicht in der Nacht");
}

// Simuliert Tage mit Preisen: morgens teuer, abends günstig
static const int DEV_CT[24] = {0, 0, 0, 0, 0, 0, 6, 6, 6, 6, 3, 3, 3, 3, 3, 3, 3, 0, -4, -4, -4, -4, 0, 0};
static void simulate(insights::PriceLearn &L, int32_t day0, int days) {
  for (int d = 0; d < days; d++)
    for (int h = 6; h < 22; h++)
      for (int k = 0; k < 2; k++) {
        float mn = 1.700f + DEV_CT[h] / 100.0f;
        float mins[3] = {mn, mn - 0.06f, mn - 0.10f}, avgs[3] = {mn + 0.04f, mn - 0.02f, mn - 0.06f};
        insights::learnAdd(L, day0 + d, h, avgs, mins);
      }
}

static void testInsights() {
  using namespace insights;
  static PriceLearn L;
  memset(&L, 0, sizeof L);
  int32_t day0 = cal::daysFromCivil(2026, 12, 10);
  TipParams tp{true, 22 * 60, 6 * 60};
  char t[120];
  simulate(L, day0, 1);
  check(tankTip(L, 0, day0 + 1, 10, 1.73f, tp, t, sizeof t) == TIP_LEARN, "Tipp: nach 1 Tag noch Lernphase");
  memset(&L, 0, sizeof L);
  simulate(L, day0, 5);
  int32_t today = day0 + 5;
  TipKind k = tankTip(L, 0, today, 10, 1.730f, tp, t, sizeof t);
  printf("       10 Uhr, 1,730: %s\n", t);
  check(k == TIP_WAIT && strstr(t, "18 Uhr"), "Tipp: morgens teuer -> warten bis 18 Uhr");
  k = tankTip(L, 0, today, 19, 1.660f, tp, t, sizeof t);
  printf("       19 Uhr, 1,660: %s\n", t);
  check(k == TIP_NOW, "Tipp: abends günstig -> jetzt tanken");
  k = tankTip(L, 0, today, 21, 1.700f, tp, t, sizeof t);
  printf("       21 Uhr, 1,700: %s\n", t);
  check(k == TIP_INFO && strstr(t, "18–22 Uhr"), "Tipp: günstige Zeit vorbei -> Hinweis 18–22 Uhr");
  k = tankTip(L, 0, today, 10, 1.730f, tp, t, sizeof t, 17);
  check(k == TIP_INFO, "Tipp: Schicht um 17 Uhr -> kein Warten bis 18 Uhr");
  float wk = 0;
  check(weekTrend(L, 0, today - 1, 1.70f, wk) && fabsf(wk) < 0.5f, "Wochenvergleich: gleiches Niveau = 0 ct");

  DayWeather dry{3, -3, 10}, snow{73, -2, 80}, frz{66, 0, 60}, warm{63, 6, 90};
  check(iceWarning(dry, snow, 10, t, sizeof t) == 1 && !strcmp(t, "Glättegefahr morgen"), "Glätte: Schnee morgen");
  check(iceWarning(frz, dry, 10, t, sizeof t) == 2 && !strcmp(t, "Glatteisgefahr heute"), "Glätte: Eisregen heute");
  check(iceWarning(warm, dry, 10, t, sizeof t) == 0, "Glätte: Regen bei +6 ° keine Warnung");
  check(iceWarning(dry, dry, 10, t, sizeof t) == 0, "Glätte: Frost ohne Niederschlag keine Warnung");

  Event ev[MAX_EVENTS];
  int n = parseEvents("2000-12-24|1|Heiligabend\n2027-05-03|0|Zahnarzt\nkaputt\n", ev, MAX_EVENTS);
  check(n == 2 && ev[0].yearly && !ev[1].yearly && ev[1].day == 3, "Termine einlesen");
  MainView v;
  memset(&v, 0, sizeof v);
  v.year = 2027; v.month = 4; v.day = 11;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_NINO && !strcmp(v.badgeWhen, "in 14 Tagen"), "Badge: Ninos Geburtstag 14 Tage vorher");
  v.day = 10;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_NONE, "Badge: 15 Tage vorher noch nichts");
  v.day = 25;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_NINO && v.ninoToday, "Badge: am 25.4. Ninos Geburtstag heute");
  v.year = 2026; v.month = 12; v.day = 24;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_EVENT && !strcmp(v.badgeWhen, "heute"), "Badge: eigener Termin heute vor Feiertag morgen");
  v.year = 2027; v.month = 5; v.day = 1;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_HOLIDAY, "Badge: Feiertag heute vor Termin in 2 Tagen");
  v.day = 4;
  fillBadge(v, ev, n);
  check(v.badgeKind == BADGE_NONE || v.badgeKind == BADGE_HOLIDAY, "Badge: einmaliger Termin danach vorbei");
}

static void testShifts() {
  using namespace insights;
  // Fr+Sa 22–6 Uhr regelmäßig; Sa 19.12. frei; Extra-Schicht Di 22.12. 20–4 Uhr
  ShiftPlan plan;
  parseShifts("W|48|1320|360\nD|2026-12-19|0|0|1\nD|2026-12-22|1200|240|0\n", plan);
  check(plan.nRules == 1 && plan.nDates == 2, "Schichtplan einlesen");
  int64_t fr = (int64_t)cal::daysFromCivil(2026, 12, 18) * 1440;
  Shift sh;
  check(nextShift(plan, fr + 14 * 60 + 37, sh) && sh.start == fr + 22 * 60 && sh.end == fr + 1440 + 6 * 60,
        "Schicht: Fr 22 Uhr bis Sa 6 Uhr");
  check(nextShift(plan, fr + 23 * 60, sh) && sh.start == fr + 22 * 60, "Schicht: läuft um 23 Uhr");
  check(nextShift(plan, fr + 1440 + 10 * 60, sh) && sh.start == fr + 4 * 1440 + 20 * 60,
        "Schicht: Sa frei, nächste ist die Extra-Schicht Di 20 Uhr");
  MainView v;
  memset(&v, 0, sizeof v);
  v.year = 2026; v.month = 12; v.day = 18;
  nextShift(plan, fr + 14 * 60, sh);
  fillBadge(v, nullptr, 0, &sh, fr + 14 * 60);
  check(v.badgeKind == BADGE_SHIFT && !strcmp(v.badgeWhen, "heute 22–6 Uhr"), "Badge: Schicht heute vor Feiertag");
  fillBadge(v, nullptr, 0, &sh, fr + 23 * 60);
  check(v.badgeKind == BADGE_SHIFT && !strcmp(v.badgeName, "Schicht läuft") && !strcmp(v.badgeWhen, "bis 6 Uhr"),
        "Badge: Schicht läuft bis 6 Uhr");
  char t[24];
  HourWx a{-3, 3, 10}, b{-1, 71, 80}, c{4, 63, 70};
  tripCond(a, t, sizeof t);
  check(tripLevel(a) == 0 && !strcmp(t, "trocken"), "Fahrt: −3 ° trocken");
  tripCond(b, t, sizeof t);
  check(tripLevel(b) == 2 && !strcmp(t, "Glätte!"), "Fahrt: Schnee bei −1 ° = Glätte");
  tripCond(c, t, sizeof t);
  check(tripLevel(c) == 1 && !strcmp(t, "Regen 70 %"), "Fahrt: Regen bei +4 °");
}

static void testTv() {
  using namespace tv;
  Channel ch[MAX_CHANNELS];
  int n = parseChannels(DEFAULT_CHANNELS, ch, MAX_CHANNELS);
  check(n == 10 && !strcmp(ch[0].id, "373") && !strcmp(ch[0].name, "Das Erste") && !strcmp(ch[9].name, "3sat"),
        "TV: Voreinstellung 10 Sender");
  check(pages(10) == 1 && pages(11) == 2 && pages(20) == 2 && pages(0) == 0, "TV: Seitenzahl");
  int64_t e;
  check(parseTime("2026-12-19 19:15:00 UTC+00:00", e) && e == (int64_t)cal::daysFromCivil(2026, 12, 19) * 86400 + 19 * 3600 + 15 * 60,
        "TV: Zeit lesen (UTC)");
  check(parseTime("2026-12-19 20:15:00 UTC+01:00", e) && e == (int64_t)cal::daysFromCivil(2026, 12, 19) * 86400 + 19 * 3600 + 15 * 60,
        "TV: Zeit mit Zeitzone");
  char rq[16];
  fmtRequestTime((int64_t)cal::daysFromCivil(2026, 12, 19) * 86400 + 18 * 3600 + 5 * 60, rq, sizeof rq);
  check(!strcmp(rq, "20261219180500"), "TV: Anfragezeit");
  int64_t d0 = (int64_t)cal::daysFromCivil(2026, 12, 19) * 86400;
  Item it[3] = {{d0 + 19 * 3600, d0 + 19 * 3600 + 900, "Tagesschau", ""},
                {d0 + 20 * 3600 + 900, d0 + 21 * 3600 + 2700, "Film", ""},
                {d0 + 19 * 3600 + 900, d0 + 20 * 3600 + 900, "Quiz", ""}};
  int a, b;
  nowNext(it, 3, d0 + 19 * 3600 + 1800, a, b);
  check(a == 2 && b == 1, "TV: jetzt und danach (ungeordnet)");
  nowNext(it, 3, d0 + 23 * 3600, a, b);
  check(a == -1 && b == -1, "TV: nach Sendeschluss nichts");
  char g[24];
  firstGenre("Krimi,Thriller", g, sizeof g);
  bool g1 = !strcmp(g, "Krimi");
  firstGenre("", g, sizeof g);
  check(g1 && g[0] == 0, "TV: erstes Genre");
  Channel one[2];
  check(parseChannels("392|3sat\r\nkaputt\n|leer\n", one, 2) == 1 && !strcmp(one[0].name, "3sat"), "TV: fehlerhafte Zeilen ignoriert");
}

static void testTransit() {
  using namespace transit;
  const char *cfgText =
      "10000001|Postplatz|10000002|Albertplatz|62>Johannstadt>1>0\n"
      "10000003|S-Bahnhof Dresden-Neustadt|10000004|Hauptbahnhof|S2>Dresden Flughafen>1>1;S1>Meißen S-Bf. Triebischtal>1>1\n";
  Conn c[MAX_CONN];
  int n = parseConns(cfgText, c, MAX_CONN);
  check(n == 2 && c[0].nPairs == 1 && c[1].nPairs == 2 && !strcmp(c[1].pairs[1].dir, "Meißen S-Bf. Triebischtal") &&
            c[1].pairs[1].kind == KIND_TRAIN,
        "ÖPNV: Verbindungen einlesen");
  char buf[512] = "";
  appendConn(c[0], buf, sizeof buf);
  appendConn(c[1], buf, sizeof buf);
  check(!strcmp(buf, cfgText), "ÖPNV: Verbindungen speichern (gleicher Text)");
  check(matches(c[0], "62", "Johannstadt", "1") && !matches(c[0], "62", "Dölzschen", "2") && !matches(c[0], "88", "Johannstadt", "1"),
        "ÖPNV: Bus 62 nur Richtung Johannstadt");
  check(matches(c[1], "S1", "Dresden Hbf", "1") && !matches(c[1], "S1", "Schöna Bahnhof", "2"),
        "ÖPNV: S1 mit anderem Ziel über den Bahnsteig erkannt");
  char b[8];
  badge(c[0], b, sizeof b);
  check(!strcmp(b, "62") && !multiLine(c[0]), "ÖPNV: Kennzeichen 62");
  badge(c[1], b, sizeof b);
  check(!strcmp(b, "S") && multiLine(c[1]), "ÖPNV: Kennzeichen S bei S1/S2");
  int64_t e;
  check(parseDate("/Date(1797678300000-0000)/", e) && e == 1797678300, "ÖPNV: Zeitangabe lesen");
  check(kindOf("SuburbanRailway") == KIND_TRAIN && kindOf("CityBus") == KIND_BUS && kindOf("Tram") == KIND_TRAM &&
            kindOf("RapidTransit") == KIND_TRAIN,
        "ÖPNV: Verkehrsmittel");
  Dep d[3] = {{1000, 0, false, ""}, {1600, 3, false, ""}, {2200, 0, true, ""}};
  int idx[2];
  int k = upcoming(d, 3, 1700, idx, 2);
  check(k == 2 && idx[0] == 1 && idx[1] == 2, "ÖPNV: vergangene Abfahrt ausgeblendet, verspätete bleibt");
  char nm[] = "A|B;C>D";
  sanitize(nm);
  check(!strcmp(nm, "A B C D"), "ÖPNV: Trennzeichen aus Namen entfernt");
  {
    char dn[32];
    transit::displayName("S-Bahnhof Dresden-Neustadt", dn, sizeof dn);
    bool a1 = !strcmp(dn, "Dresden-Neustadt");
    transit::displayName("Albertplatz", dn, sizeof dn);
    check(a1 && !strcmp(dn, "Albertplatz"), "ÖPNV: kurzer Haltestellenname");
  }
}

static void testOno(const char *path) {
  // Ausschnitt im Aufbau der echten Seite (Abruf 10.12.2026)
  const char *snip =
      "<div class=\"divrow2\"><div class=\"divprgw\">NATURAL 95\r\n</div>\n"
      "<div class=\"divprice\"> 36<sup>50</sup> </div>\n<div class=\"divpriceeu\"> 1<sup>502</sup></div>\n"
      "</div><div class=\"divrow2\"><div class=\"divprgw\">NATURAL 95+\n</div>\n"
      "<div class=\"divprice\"> 36<sup>90</sup> </div>\n<div class=\"divpriceeu\"> 1<sup>519</sup></div>\n"
      "</div><div class=\"divrow2\"><div class=\"divprbw\">DIESEL+\n</div>\n"
      "<div class=\"divprice\"> 39<sup>50</sup> </div>\n<div class=\"divpriceeu\"> 1<sup>626</sup></div>\n"
      "</div><div class=\"divrow2\"><div class=\"divprbw\">DIESEL\n</div>\n"
      "<div class=\"divprice\"> 38<sup>90</sup> </div>\n<div class=\"divpriceeu\"> 1<sup>601</sup></div>\n"
      "</div><div class=\"divrow2\"><div class=\"divprbw\">OM\n</div>\n"
      "<div class=\"divpriceeu\"> 4<sup>074</sup></div></div>";
  float e = 0;
  check(ono::parseEur(snip, "NATURAL 95", e) && e > 1.5015f && e < 1.5025f, "ONO: Natural 95 = 1,502 (nicht 95+)");
  check(ono::parseEur(snip, "DIESEL", e) && e > 1.6005f && e < 1.6015f, "ONO: Diesel = 1,601 (nicht Diesel+)");
  check(!ono::parseEur(snip, "OM", e), "ONO: 4,074 € als unplausibel verworfen");
  check(!ono::parseEur("<html>Wartung</html>", "DIESEL", e), "ONO: fehlender Eintrag erkannt");
  if (path) {
    FILE *f = fopen(path, "rb");
    if (f) {
      static char buf[65536];
      size_t n = fread(buf, 1, sizeof buf - 1, f);
      buf[n] = 0;
      fclose(f);
      float a = 0, b = 0;
      bool ok = ono::parseEur(buf, "NATURAL 95", a) && ono::parseEur(buf, "DIESEL", b);
      printf("%s echte Seite: Natural 95 %.3f €, Diesel %.3f €\n", ok ? "OK  " : "FEHLER", a, b);
    }
  }
}

static bool zInflate(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen) {
  uLongf n = outLen;
  return uncompress(out, &n, in, inLen) == Z_OK && n == outLen;
}

static void testRadar() {
  int64_t e;
  check(radar::parseIso("2026-12-20T09:35:00+00:00", e) && e == 1797759300, "Radar: ISO-Zeit UTC");
  check(radar::parseIso("2026-12-20T10:35:00+01:00", e) && e == 1797759300, "Radar: ISO-Zeit mit Versatz");
  char buf[48];
  radar::fmtIso(1797759300, buf, sizeof buf);
  check(!strcmp(buf, "2026-12-20T09:35:00%2B00:00"), "Radar: Anfragezeit");
  check(radar::classify(0) == radar::DRY && radar::classify(1) == radar::TRACE && radar::classify(17) == radar::MODERATE &&
            radar::classify(200) == radar::EXTREME, "Radar: Stufen");
  // Projektion: Abstand Dresden – Bad Segeberg im Bright-Sky-Raster (247,45 / 321,15 Zellen)
  double x1, y1, x2, y2;
  radar::project(51.05, 13.74, x1, y1);
  radar::project(53.9, 10.407, x2, y2);
  check(fabs((x1 - x2) - 247.45) < 1.5 && fabs((y1 - y2) - 321.15) < 1.5, "Radar: Projektion");
  uint8_t s1[25] = {0}, s2[25] = {0}, s3[25] = {0};
  bool wet;
  char out[80];
  radar::summarize(s1, 25, 13, 40, false, out, sizeof out, wet);
  check(!wet && !strcmp(out, "Bis 15:40 trocken"), "Radar: trocken");
  s2[3] = s2[4] = radar::LIGHT;
  radar::summarize(s2, 25, 13, 40, false, out, sizeof out, wet);
  check(wet && !strcmp(out, "Regen ab ca. 13:55"), "Radar: Regen ab");
  for (int i = 0; i < 6; i++) s3[i] = radar::MODERATE;
  radar::summarize(s3, 25, 13, 40, true, out, sizeof out, wet);
  check(wet && !strcmp(out, "Schnee hört gegen 14:10 auf"), "Radar: Schnee hört auf");
  // Antwort im Format von Bright Sky (2 Bilder 10×10, eins gemessen)
  static uint16_t pool[radar::MAX_FRAMES * radar::MAXC * radar::MAXC];
  static uint8_t tmp[radar::TMP_BYTES];
  uint16_t grid[100];
  for (int i = 0; i < 100; i++) grid[i] = (uint16_t)i;
  uint8_t z[400];
  uLongf zn = sizeof z;
  compress(z, &zn, (const uint8_t *)grid, sizeof grid);
  static const char *B = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char b64[600];
  int bn = 0;
  for (uLongf i = 0; i < zn; i += 3) {
    uint32_t v = z[i] << 16 | (i + 1 < zn ? z[i + 1] << 8 : 0) | (i + 2 < zn ? z[i + 2] : 0);
    b64[bn++] = B[v >> 18 & 63]; b64[bn++] = B[v >> 12 & 63];
    b64[bn++] = i + 1 < zn ? B[v >> 6 & 63] : '='; b64[bn++] = i + 2 < zn ? B[v & 63] : '=';
  }
  b64[bn] = 0;
  char json[2000];
  snprintf(json, sizeof json,
           "{\"radar\": [{\"timestamp\": \"2026-12-20T09:35:00+00:00\", \"source\": \"RADARCOMP::RV::2026-12-20T09:35:00+00:00\", "
           "\"precipitation_5\": \"%s\"}, {\"timestamp\": \"2026-12-20T09:40:00+00:00\", \"source\": "
           "\"RADARCOMP::RV::2026-12-20T09:35:00+00:00\", \"precipitation_5\": \"%s\"}], \"geometry\": {}, "
           "\"bbox\": [100, 200, 109, 209], \"latlon_position\": {\"x\": 4.5, \"y\": 5.25}}",
           b64, b64);
  radar::Raw raw;
  const char *err;
  bool ok = radar::parse(json, strlen(json), pool, tmp, zInflate, raw, err);
  check(ok && raw.nFrames == 2 && raw.size == 10 && raw.measured[0] && !raw.measured[1] && raw.t[1] == 1797759600 &&
            raw.data[1][57] == 57 && fabsf(raw.hy - 5.25f) < 1e-4f, "Radar: Antwort auswerten");
  check(!radar::parse("{\"radar\": []}", 13, pool, tmp, zInflate, raw, err), "Radar: kaputte Antwort abgelehnt");

  // Sonderseite Weihnachten und Zeiten der Update-Suche
  {
    auto L = [](int y, int m, int d, int h, int mi) {
      return (int64_t)cal::daysFromCivil(y, m, d) * 86400 + h * 3600 + mi * 60;
    };
    check(special::atLocal(L(2026, 12, 24, 15, 59)) == special::NONE &&
              special::atLocal(L(2026, 12, 24, 16, 0)) == special::XMAS &&
              special::atLocal(L(2026, 12, 25, 3, 0)) == special::XMAS &&
              special::atLocal(L(2026, 12, 26, 23, 59)) == special::XMAS &&
              special::atLocal(L(2026, 12, 27, 0, 0)) == special::NONE &&
              special::atLocal(L(2027, 12, 24, 16, 30)) == special::XMAS &&
              special::atLocal(L(2026, 7, 24, 18, 0)) == special::NONE,
          "Weihnachten: Zeitfenster");
    check(special::nextStart(L(2026, 12, 24, 9, 57)) == L(2026, 12, 24, 16, 0) &&
              special::nextStart(L(2026, 12, 24, 16, 0)) == L(2027, 1, 1, 0, 0) &&
              special::nextStart(L(2027, 1, 1, 0, 0)) == L(2027, 12, 24, 16, 0) &&
              special::nextStart(L(2026, 3, 1, 0, 0)) == L(2026, 12, 24, 16, 0),
          "Sonderseiten: nächster Beginn");
    check(special::atLocal(L(2026, 12, 31, 23, 59)) == special::NONE &&
              special::atLocal(L(2027, 1, 1, 0, 0)) == special::NEWYEAR &&
              special::atLocal(L(2027, 1, 1, 23, 59)) == special::NEWYEAR &&
              special::atLocal(L(2027, 1, 2, 0, 0)) == special::NONE &&
              special::nextStart(L(2026, 12, 31, 23, 59)) == L(2027, 1, 1, 0, 0),
          "Neujahr: Zeitfenster");
    check(special::nextUpdateCheck(L(2026, 12, 24, 9, 57), 3) == L(2026, 12, 24, 12, 3) &&
              special::nextUpdateCheck(L(2026, 12, 24, 12, 3), 3) == L(2026, 12, 24, 21, 3) &&
              special::nextUpdateCheck(L(2026, 12, 24, 21, 5), 3) == L(2026, 12, 25, 12, 3) &&
              special::nextUpdateCheck(L(2026, 12, 31, 23, 0), 0) == L(2027, 1, 1, 12, 0),
          "Update-Suche: 12 und 21 Uhr");
  }

  // Rettungsmodus: Abstürze in Folge
  {
    int n = 0;
    bool ok = rescue::onBoot(false, n) == rescue::BOOT_NORMAL && n == 0;
    ok = ok && rescue::onBoot(true, n) == rescue::BOOT_NORMAL && n == 1;
    ok = ok && rescue::onBoot(true, n) == rescue::BOOT_SAFE && n == 2;
    ok = ok && rescue::onBoot(false, n) == rescue::BOOT_SAFE && n == 2;  // normaler Neustart: Zähler bleibt
    ok = ok && rescue::onBoot(true, n) == rescue::BOOT_SAFE && n == 3;
    ok = ok && rescue::onBoot(true, n) == rescue::BOOT_ROLLBACK && n == 4;
    check(ok, "Rettung: Abstürze zählen");
    n = 100;
    check(rescue::onBoot(true, n) == rescue::BOOT_ROLLBACK && n == 100, "Rettung: Zähler begrenzt");
  }
  check(rescue::keyHold(0) == rescue::KEY_NONE && rescue::keyHold(2999) == rescue::KEY_NONE &&
            rescue::keyHold(3000) == rescue::KEY_MAINT && rescue::keyHold(9999) == rescue::KEY_MAINT &&
            rescue::keyHold(10000) == rescue::KEY_ROLLBACK,
        "Rettung: Tasten halten");
  {
    const int64_t now = 1798000000, D = rescue::SAFE_SECONDS;
    check(rescue::safeActive(true, 0, now) && !rescue::safeActive(false, 0, now) &&
              rescue::safeActive(false, now + 3600, now) && !rescue::safeActive(false, now - 1, now) &&
              !rescue::safeActive(false, now + D + 7200, now),
          "Rettung: abgesicherter Betrieb");
  }
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : ".";
  setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);  // wie auf dem Gerät (Europe/Berlin)
  tzset();
  testCalendar();
  testSchedule();
  testOno(getenv("ONO_HTML"));
  testInsights();
  testShifts();
  testTransit();
  testTv();
  testRadar();
  static PpmCanvas c;
  char path[512];

  MainView v;
  memset(&v, 0, sizeof v);
  v.year = 2026; v.month = 12; v.day = 18; v.wday = 4;
  v.dataHour = 14; v.dataMin = 37; v.hasData = true;
  v.batteryPct = 87; v.wifiOk = true;
  v.refreshH = 14; v.refreshM = 52; strcpy(v.ip, "192.168.2.95");
  v.fuel = FUEL_E5; v.radiusKm = 5;
  strcpy(v.place, "01067 Dresden");
  v.nStations = 4;
  const char *names[4] = {"JET Dresden", "ARAL Tankstelle", "Shell Dresden Hamburger Straße", "TotalEnergies"};
  const char *streets[4] = {"Großenhainer Str. 101", "Leipziger Str. 31", "Hamburger Str. 12a", "Bautzner Landstraße 7"};
  float prices[4] = {1.659f, 1.689f, 1.699f, 1.749f};
  float dists[4] = {1.2f, 2.4f, 3.1f, 4.8f};
  int8_t tr[4] = {-1, 0, 1, -1};
  for (int i = 0; i < 4; i++) {
    strcpy(v.st[i].name, names[i]);
    strcpy(v.st[i].street, streets[i]);
    v.st[i].price = prices[i];
    v.st[i].distKm = dists[i];
    v.st[i].trend = tr[i];
    v.st[i].hasTrend = i != 3;
    v.st[i].rank = i + 1;
  }
  v.tankLiters = 50; v.saveEur = (1.697f - 1.659f) * 50;
  v.hasWeek = true; v.weekCt = -3;
  v.tipKind = TIP_WAIT; strcpy(v.tip, "Warten lohnt: ab ca. 18 Uhr meist 7 ct günstiger");
  insights::fillBadge(v, nullptr, 0);
  v.nOpen = 11; v.avg = 1.697f; v.spanCt = 9;
  v.hasCz = true; v.czPrice = 1.502f; strcpy(v.czLabel, "Natural 95");
  v.hasDayLow = true; v.dayLow = 1.639f; v.dayLowHour = 19; v.dayLowMin = 42;
  strcpy(v.dayLowName, "JET Dresden");
  v.hasWeather = true; v.tempNow = 3.4f; v.codeNow = 3; v.isDay = true;
  v.tmin = -1; v.tmax = 5; v.rainProb = 40;
  v.fc[0] = {5, 61, 1, 6};
  v.fc[1] = {6, 71, -3, 2};
  v.fc[2] = {0, 1, -4, 3};
  v.hasSun = true; v.sunriseH = 8; v.sunriseM = 5; v.sunsetH = 15; v.sunsetM = 58;
  v.hasRoom = true; v.roomT = 21.4f; v.roomH = 45;
  v.hasNext = true; v.nextH = 15; v.nextM = 9;
  v.nightEnabled = true; v.nightFromH = 22; v.nightToH = 6;
  ui::renderMain(c, v);
  snprintf(path, sizeof path, "%s/main.ppm", out);
  c.save(path);
  ui::renderMainModern(c, v);
  snprintf(path, sizeof path, "%s/modern.ppm", out);
  c.save(path);

  // Fehlerfall: veraltet, Akku niedrig, Feiertag heute
  MainView e = v;
  e.day = 25; e.wday = 4; e.stale = true; e.wifiOk = false; e.batteryPct = 12; e.ip[0] = 0;
  strcpy(e.statusNote, "Keine WLAN-Verbindung");
  e.noteError = true;
  e.nStations = 3;
  e.czPrice = 1.689f;
  ui::renderMain(c, e);
  snprintf(path, sizeof path, "%s/main_fehler.ppm", out);
  c.save(path);
  ui::renderMainModern(c, e);
  snprintf(path, sizeof path, "%s/modern_fehler.ppm", out);
  c.save(path);

  MainView z = v;
  z.nStations = 0; z.nOpen = 0; z.day = 23; z.wday = 2;
  ui::renderMain(c, z);
  snprintf(path, sizeof path, "%s/main_leer.ppm", out);
  c.save(path);
  ui::renderMainModern(c, z);
  snprintf(path, sizeof path, "%s/modern_leer.ppm", out);
  c.save(path);
  MainView k = v;
  strcpy(k.statusNote, "API-Key ungültig"); k.noteError = true; k.stale = true;
  ui::renderMain(c, k);
  snprintf(path, sizeof path, "%s/main_keyfehler.ppm", out);
  c.save(path);
  ui::renderMainModern(c, k);
  snprintf(path, sizeof path, "%s/modern_keyfehler.ppm", out);
  c.save(path);

  // Extremfall für die moderne Ansicht: lange Texte, Minusgrade, Nacht
  MainView x = v;
  x.year = 2027; x.month = 9; x.day = 30; x.wday = 3; x.stale = true;
  x.tempNow = -12.4f; x.codeNow = 65; x.isDay = false; x.rainProb = 100;
  x.hasDayLow = false; x.nightFromH = 22; x.nightFromM = 30; x.nightToH = 5; x.nightToM = 45;
  x.fuel = FUEL_DIESEL; strcpy(x.czLabel, "Diesel"); x.czPrice = 1.659f;
  strcpy(x.place, "09618 Brand-Erbisdorf Langenau"); x.radiusKm = 25; x.nOpen = 1;
  strcpy(x.statusNote, "Aktualisiert auf v1.0.3"); x.noteError = false;
  ui::renderMainModern(c, x);
  snprintf(path, sizeof path, "%s/modern_extrem.ppm", out);
  c.save(path);

  // Neue Funktionen: Glätte, Lieblingstankstelle, Termine, Ninos Geburtstag, Lernphase
  struct Shot { const char *name; MainView v; };
  static Shot shots[32];
  int ns = 0;
  {
    MainView g = v;  // Glättewarnung, Schnee morgen, dazu "Jetzt tanken"
    g.codeNow = 71; g.tempNow = -1.2f; g.isDay = true;
    insights::DayWeather td{3, -3, 20}, tm{73, -4, 80};
    g.ice = insights::iceWarning(td, tm, 14, g.iceText, sizeof g.iceText);
    g.tipKind = TIP_NOW; strcpy(g.tip, "Jetzt tanken – günstiger wird es heute kaum");
    g.fc[0] = {5, 73, -4, 0};
    shots[ns++] = {"glaette", g};
  }
  {
    MainView f = v;  // Lieblingstankstelle auf Platz 7 ersetzt Platz 4
    strcpy(f.st[3].name, "Aral"); strcpy(f.st[3].street, "Königsbrücker Str. 96");
    f.st[3].price = 1.769f; f.st[3].rank = 7; f.st[3].fav = true; f.st[3].hasTrend = true; f.st[3].trend = 1;
    f.st[1].fav = false;
    f.tipKind = TIP_INFO; strcpy(f.tip, "Meist am günstigsten 18–22 Uhr · jetzt 4 ct darüber");
    f.weekCt = 2.4f;
    shots[ns++] = {"favorit", f};
  }
  {
    MainView t = v;  // eigener Termin morgen
    insights::Event ev[1];
    insights::parseEvents("1960-12-19|1|Mamas Geburtstag", ev, 1);
    insights::fillBadge(t, ev, 1);
    t.tipKind = TIP_LEARN; strcpy(t.tip, "Ich lerne noch die günstigsten Tankzeiten (noch ca. 2 Tage)");
    t.hasWeek = false;
    shots[ns++] = {"termin", t};
  }
  {
    MainView b = v;  // 5 Tage vor Ninos Geburtstag
    b.year = 2027; b.month = 4; b.day = 20; b.wday = 1;
    insights::fillBadge(b, nullptr, 0);
    shots[ns++] = {"nino_bald", b};
    b.day = 25; b.wday = 6;
    insights::fillBadge(b, nullptr, 0);
    shots[ns++] = {"nino_heute", b};
  }
  {
    MainView w = v;  // Schicht heute 22–6 Uhr, Heimweg glatt, Tipp vor der Schicht
    w.dataHour = 20; w.dataMin = 43;
    w.badgeKind = BADGE_SHIFT; strcpy(w.badgeName, "Schicht"); strcpy(w.badgeWhen, "heute 22–6 Uhr");
    w.tipKind = TIP_WAIT; strcpy(w.tip, "Vor der Schicht: ab ca. 21 Uhr meist 3 ct günstiger");
    w.nTrips = 2;
    strcpy(w.tripLabel[0], "Hinweg Fr 22 Uhr"); w.tripTemp[0] = 1; strcpy(w.tripCond[0], "trocken"); w.tripLevel[0] = 0;
    strcpy(w.tripLabel[1], "Heimweg Sa 6 Uhr"); w.tripTemp[1] = -3; strcpy(w.tripCond[1], "Glätte!"); w.tripLevel[1] = 2;
    shots[ns++] = {"schicht", w};
    MainView g = w;  // dazu Glättewarnung für morgen
    insights::DayWeather td{3, -3, 20}, tm{73, -4, 80};
    g.ice = insights::iceWarning(td, tm, 14, g.iceText, sizeof g.iceText);
    g.tipKind = TIP_NOW; strcpy(g.tip, "Vor der Schicht tanken: jetzt günstig");
    shots[ns++] = {"schicht_glaette", g};
  }
  {
    MainView o = v;  // Bus und Bahn statt Platz 4 (Beispieldaten)
    o.nTransit = 2;
    o.priceInSub = true; o.priceH = 14; o.priceM = 12;  // Preise älter als die Anzeige
    o.dataHour = 14; o.dataMin = 37;
    TransitView &bus = o.tr[0];
    bus.kind = 0; strcpy(bus.line, "62");
    strcpy(bus.from, "Postplatz"); strcpy(bus.to, "Albertplatz");
    bus.nDep = 2;
    bus.dep[0] = {14, 46, 2, false, ""};
    bus.dep[1] = {15, 6, 0, false, ""};
    TransitView &zug = o.tr[1];
    zug.kind = 1; strcpy(zug.line, "S");
    transit::displayName("S-Bahnhof Dresden-Neustadt", zug.from, sizeof zug.from); strcpy(zug.to, "Hauptbahnhof");  // Namen wie vom VVO
    zug.nDep = 2;
    zug.dep[0] = {14, 49, 0, false, "S2"};
    zug.dep[1] = {14, 54, 3, false, "S1"};
    shots[ns++] = {"oepnv", o};
    MainView x = o;  // Ausfall und längere Verspätung
    x.tr[0].dep[0].cancelled = true; x.tr[0].dep[0].delay = 0;
    x.tr[1].dep[1].delay = 12;
    strcpy(x.statusNote, "Bus/Bahn: keine aktuellen Abfahrten"); x.noteError = true;  // längste Fußzeile
    shots[ns++] = {"oepnv_ausfall", x};
    MainView g = o;  // Bus & Bahn groß: 2 Tankstellen, 3 Abfahrten
    g.transitBig = true;
    g.tr[0].nDep = 3; g.tr[0].dep[2] = {15, 26, 0, false, ""};
    g.tr[1].nDep = 3; g.tr[1].dep[2] = {15, 4, 0, false, "S1"};
    shots[ns++] = {"oepnv_gross", g};
    MainView gx = g;  // groß mit Ausfall, langer Verspätung und langen Namen
    gx.tr[0].dep[0].cancelled = true; gx.tr[0].dep[0].delay = 0;
    gx.tr[1].dep[1].delay = 12;
    strcpy(gx.tr[0].from, "Dresden Wilhelm-Franke-Straße"); strcpy(gx.tr[0].to, "Pirna Bahnhof/ZOB");
    shots[ns++] = {"oepnv_gross_ausfall", gx};
    MainView g1 = g;  // groß mit nur einer Verbindung, ohne CZ-Zeile
    g1.nTransit = 1; g1.hasCz = false;
    shots[ns++] = {"oepnv_gross_eine", g1};
  }  {
    MainView t = v;  // Seite „Jetzt im TV“ um 20:43
    t.tvPage = true;
    t.dataHour = 20; t.dataMin = 43;
    t.tv.page = 1; t.tv.nPages = 1;
    struct S { const char *ch; int sh, sm, eh, em; const char *ti, *ge; int nh, nm; const char *nt, *ng; } rows[] = {
        {"Das Erste", 20, 15, 23, 25, "Die große Maus-Show", "Show", 23, 25, "Tagesthemen", "Nachrichten"},
        {"ZDF", 20, 15, 21, 45, "München Mord – Das Recht auf Glück", "Krimi", 21, 45, "heute journal", "Nachrichten"},
        {"RTL", 20, 15, 23, 15, "Wer weiß wie wann was war? – Die Show der Generationen", "Show", 23, 15, "Michael Mittermeier live!", "Comedy"},
        {"SAT.1", 20, 15, 22, 45, "Jumanji: The Next Level", "Action", 22, 45, "Ghostbusters: Legacy", "Komödie"},
        {"ProSieben", 20, 15, 22, 50, "Schlag den Star", "Show", 22, 50, "Schlag den Star (Fortsetzung)", "Show"},
        {"VOX", 20, 15, 22, 30, "Kitchen Impossible – Weihnachtsspecial", "Kochshow", 22, 30, "Grill den Henssler", "Kochshow"},
        {"Kabel Eins", 20, 15, 22, 40, "Kevin – Allein zu Haus", "Komödie", 22, 40, "Kevin – Allein in New York", "Komödie"},
        {"RTLZWEI", 20, 15, 22, 10, "Die Geissens", "Doku-Soap", 22, 10, "Die Geissens", "Doku-Soap"},
        {"MDR Sachsen", 20, 15, 21, 45, "Advent im Erzgebirge", "Musik", 21, 45, "MDR aktuell", "Nachrichten"},
        {"3sat", 20, 15, 21, 50, "Der Nussknacker", "Ballett", 21, 50, "Kulturzeit extra", ""}};
    t.tv.nRows = 10;
    for (int i = 0; i < 10; i++) {
      TvRow &r = t.tv.row[i];
      strcpy(r.channel, rows[i].ch);
      r.hasNow = r.hasNext = true;
      int st = rows[i].sh * 60 + rows[i].sm, en = rows[i].eh * 60 + rows[i].em, now = 20 * 60 + 43;
      r.now = {(int8_t)rows[i].sh, (int8_t)rows[i].sm, (int8_t)rows[i].eh, (int8_t)rows[i].em,
               (uint8_t)((now - st) * 100 / (en - st)), (int16_t)(en - now), "", ""};
      snprintf(r.now.title, sizeof r.now.title, "%s", rows[i].ti);
      snprintf(r.now.genre, sizeof r.now.genre, "%s", rows[i].ge);
      r.next = {(int8_t)rows[i].nh, (int8_t)rows[i].nm, 0, 0, 0, 0, "", ""};
      snprintf(r.next.title, sizeof r.next.title, "%s", rows[i].nt);
      snprintf(r.next.genre, sizeof r.next.genre, "%s", rows[i].ng);
    }
    shots[ns++] = {"tv", t};
    MainView f = t;  // Abruf fehlgeschlagen
    f.tv.error = true;
    f.tv.nRows = 0;
    shots[ns++] = {"tv_fehler", f};
  }

  // Regenradar aus echten Antworten (tools/preview/radar_sample.py), optional
  static radar::View rv[4];
  if (const char *rd = getenv("RADAR_FILES")) {
    char list[1024];
    snprintf(list, sizeof list, "%s", rd);
    int k = 0;
    static uint16_t pool[radar::MAX_FRAMES * radar::MAXC * radar::MAXC];
    static uint8_t tmp[radar::TMP_BYTES];
    for (char *tok = strtok(list, ","); tok && k < 4; tok = strtok(nullptr, ","), k++) {
      FILE *f = fopen(tok, "rb");
      if (!f) { printf("FEHLER Radar-Datei %s fehlt\n", tok); continue; }
      static char json[1 << 20];
      size_t len = fread(json, 1, sizeof json - 1, f);
      fclose(f);
      json[len] = 0;
      radar::Raw raw;
      const char *err;
      if (!radar::parse(json, len, pool, tmp, zInflate, raw, err)) { printf("FEHLER Radar %s: %s\n", tok, err); continue; }
      radar::build(rv[k], raw.t, raw.measured, raw.data, raw.nFrames, raw.size, raw.hx, raw.hy, false);
      MainView r = v;
      r.radarPage = true; r.radar = &rv[k];
      r.dataHour = rv[k].sh; r.dataMin = rv[k].sm;
      static char names[4][24];
      snprintf(names[k], sizeof names[k], "radar%d", k + 1);
      printf("Radar %d: %d Bilder, %s\n", k + 1, raw.nFrames, rv[k].summary);
      shots[ns++] = {names[k], r};
    }
    MainView e = v;
    e.radarPage = true;
    static radar::View err;
    err.error = true;
    e.radar = &err;
    shots[ns++] = {"radar_fehler", e};
  }

  for (int i = 0; i < ns; i++) {
    ui::renderMain(c, shots[i].v);
    snprintf(path, sizeof path, "%s/neu_%s_klassisch.ppm", out, shots[i].name);
    c.save(path);
    ui::renderMainModern(c, shots[i].v);
    snprintf(path, sizeof path, "%s/neu_%s_modern.ppm", out, shots[i].name);
    c.save(path);
  }

  // Wetter-Icons
  c.clear(WHITE);
  int codes[] = {0, 1, 2, 3, 45, 53, 63, 65, 73, 81, 95, 67};
  for (int i = 0; i < 12; i++) {
    ui::drawWeatherIcon(c, 70 + (i % 6) * 130, 100 + (i / 6) * 150, 66, codes[i], i != 1);
    ui::drawWeatherIcon(c, 50 + i * 64, 420, 42, codes[i], true);
  }
  ui::drawWeatherIcon(c, 70, 300, 66, 0, false);
  snprintf(path, sizeof path, "%s/icons.ppm", out);
  c.save(path);

  SetupView s;
  memset(&s, 0, sizeof s);
  strcpy(s.ssid, "Spritmonitor-Setup");
  strcpy(s.password, "tanken2026");
  strcpy(s.title, "Einrichtung");
  strcpy(s.reason, "Das Display ist noch nicht eingerichtet.");
  strcpy(s.version, FW_VERSION);
  ui::renderSetup(c, s);
  snprintf(path, sizeof path, "%s/setup.ppm", out);
  c.save(path);

  GiftView g;
  memset(&g, 0, sizeof g);
  strcpy(g.line1, "Frohe Weihnachten!");
  strcpy(g.line2, "Hier kommt Papas persönlicher Spritmonitor!");
  strcpy(g.ssid, "Spritmonitor-Setup");
  strcpy(g.password, "tanken2026");
  strcpy(g.switchHint, "Schalter auf ON stellen, dann grüne Taste drücken");
  ui::renderXmas(c, 2026);
  snprintf(path, sizeof path, "%s/weihnachten.ppm", out);
  c.save(path);
  ui::renderNewYear(c, 2027);
  snprintf(path, sizeof path, "%s/neujahr.ppm", out);
  c.save(path);
  ui::renderGift(c, g);
  snprintf(path, sizeof path, "%s/gift.ppm", out);
  c.save(path);

  MaintenanceView m;
  memset(&m, 0, sizeof m);
  strcpy(m.ip, "192.168.178.57");
  strcpy(m.mdns, "spritmonitor.local");
  strcpy(m.version, FW_VERSION);
  m.minutes = 15;
  ui::renderMaintenance(c, m);
  snprintf(path, sizeof path, "%s/wartung.ppm", out);
  c.save(path);

  ui::renderGiftConfirm(c);
  snprintf(path, sizeof path, "%s/gift_confirm.ppm", out);
  c.save(path);

  ui::renderMessage(c, "Verbunden!", "Die ersten Preise werden geladen …", "Das dauert etwa eine Minute.");
  snprintf(path, sizeof path, "%s/verbunden.ppm", out);
  c.save(path);
  return 0;
}
