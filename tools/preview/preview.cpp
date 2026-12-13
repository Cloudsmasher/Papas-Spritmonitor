// Rendert alle Bildschirme mit Beispieldaten als PPM-Bilder (am PC, ohne Display).
// Bauen und starten: tools/preview/run.sh
#include <stdio.h>
#include <string.h>

#include "../../src/ui/calendar.h"
#include "../../src/ui/render.h"
#include "../../src/ui/schedule.h"
#include "../../src/ui/ono.h"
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

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : ".";
  testCalendar();
  testSchedule();
  testOno(getenv("ONO_HTML"));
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
  }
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
  strcpy(s.version, "1.0.0");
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
  ui::renderGift(c, g);
  snprintf(path, sizeof path, "%s/gift.ppm", out);
  c.save(path);

  MaintenanceView m;
  memset(&m, 0, sizeof m);
  strcpy(m.ip, "192.168.178.57");
  strcpy(m.mdns, "spritmonitor.local");
  strcpy(m.version, "1.0.0");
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
