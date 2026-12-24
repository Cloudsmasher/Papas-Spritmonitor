#include "app.h"

#include <Preferences.h>
#include <WiFi.h>

#include <algorithm>

#include "config.h"
#include "hw.h"
#include "net.h"
#include "ota.h"
#include "rescue.h"
#include "services.h"
#include "store.h"
#include "ui/calendar.h"
#include "ui/render.h"
#include "ui/schedule.h"
#include "ui/special.h"
#include "ui/tv.h"
#include "version.h"

namespace app {

static const int WEATHER_MAX_AGE_S = 55 * 60;
static const int MIN_FETCH_GAP_S = 5 * 60;
static const int OV_RELEARN_S = 3 * 86400;  // Linien/Richtungen alle 3 Tage neu lernen

// lokale Zeit als "Epoche" (für Tagesrechnungen und den Zeitplan)
static int64_t localEpoch(time_t utc) {
  struct tm lt;
  localtime_r(&utc, &lt);
  return (int64_t)cal::daysFromCivil(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) * 86400 + lt.tm_hour * 3600 +
         lt.tm_min * 60 + lt.tm_sec;
}

static uint32_t rnd() { return esp_random(); }

static sched::Params schedParams() {
  sched::Params p;
  p.intervalMin = cfg.intervalMin;
  p.deviceOffset = cfg.deviceOffset < 0 ? 7 : cfg.deviceOffset;
  p.nightEnabled = cfg.nightEnabled;
  p.nightFromMin = cfg.nightFrom;
  p.nightToMin = cfg.nightTo;
  return p;
}

// nächste Schicht laut Schichtplan (lokale Zeit in Minuten)
static bool upcomingShift(time_t now, insights::Shift &s) {
  if (!cfg.shifts.length()) return false;
  static insights::ShiftPlan plan;
  insights::parseShifts(cfg.shifts.c_str(), plan);
  return insights::nextShift(plan, localEpoch(now) / 60, s);
}

bool preShiftWindow(time_t now) {
  insights::Shift s;
  if (!upcomingShift(now, s)) return false;
  int64_t lnMin = localEpoch(now) / 60;
  return s.start > lnMin && s.start - lnMin <= 3 * 60;
}

time_t computeNextWake(time_t now) {
  int64_t ln = localEpoch(now);
  int64_t lw = sched::nextWake(ln, schedParams(), rnd);
  // Vor einer Schicht: zusätzliche Aktualisierung ca. 70–80 min vor Beginn (auch in der Nachtpause),
  // damit Tank-Tipp und Wetter für den Hinweg frisch sind
  insights::Shift s;
  if (upcomingShift(now, s)) {
    int64_t pre = s.start * 60 - 80 * 60 + (int64_t)(rnd() % 600) + (rnd() % 60);
    int sec = (int)(((pre % 1800) + 1800) % 1800);  // nicht um :00 oder :30
    if (sec <= 120) pre += 150 + rnd() % 60;
    else if (sec >= 1800 - 120) pre += (1800 - sec) + 150 + rnd() % 60;
    if (pre > ln + 5 * 60 && pre < lw) lw = pre;
  }
  return (time_t)(now + (lw - ln));
}

// ---------------------------------------------------------------- Automatische Updates
// Täglich um 12 und 21 Uhr (plus 0–9 min je Gerät) auf GitHub nach einer neuen Version suchen und sie
// installieren. NVS-Namespace "au": nc = nächste Suche (UTC), tgt = Version, die gerade installiert wird,
// bad = Version, die nicht lief (Rollback durch Bootloader oder Rettungsmodus) – die wird übersprungen.
static time_t localToUtc(time_t now, int64_t local) { return now + (time_t)(local - localEpoch(now)); }
static int updateOffsetMin() { return (cfg.deviceOffset < 0 ? 7 : cfg.deviceOffset) % 10; }

static time_t updateNextCheck() {
  Preferences p;
  if (!p.begin("au", true)) return 0;
  time_t nc = (time_t)p.getLong64("nc", 0);
  p.end();
  return nc;
}

// Beim Start: Hat die letzte automatische Installation geklappt?
static void autoUpdateBootCheck() {
  Preferences p;
  p.begin("au", false);
  String tgt = p.getString("tgt", "");
  if (tgt.length()) {
    if (tgt == FW_VERSION) {
      LOG.printf("[au] v%s läuft\n", FW_VERSION);
    } else {
      LOG.printf("[au] v%s lief nicht (jetzt v%s) – wird übersprungen\n", tgt.c_str(), FW_VERSION);
      p.putString("bad", tgt);
    }
    p.remove("tgt");
  }
  p.end();
}

static void autoUpdate(time_t now) {
  Preferences p;
  p.begin("au", false);
  int64_t nc = p.getLong64("nc", 0);
  int64_t ln = localEpoch(now);
  if (!nc || nc - (int64_t)now > 24 * 3600) {
    // erster Start mit dieser Funktion oder Uhr verstellt: nächsten Termin merken
    p.putLong64("nc", localToUtc(now, special::nextUpdateCheck(ln, updateOffsetMin())));
    p.end();
    return;
  }
  if ((int64_t)now < nc - 120 || ota::isPendingVerify()) {  // noch nicht fällig bzw. erst bestätigen
    p.end();
    return;
  }
  // nächster Termin (5 min weiter gerechnet, damit nicht derselbe herauskommt), vorab gespeichert,
  // damit ein Fehler beim Installieren keine Schleife auslöst
  p.putLong64("nc", localToUtc(now, special::nextUpdateCheck(ln + 300, updateOffsetMin())));
  String bad = p.getString("bad", "");
  p.end();
  ota::Manifest m;
  ota::checkManifest(cfg.effectiveRepo(), m);
  if (!m.ok) {
    LOG.printf("[au] keine Auskunft: %s\n", m.error.c_str());
    return;
  }
  if (ota::compareVersions(m.version, FW_VERSION) <= 0) {
    LOG.printf("[au] aktuell (v%s)\n", FW_VERSION);
    return;
  }
  if (m.version == bad) {
    LOG.printf("[au] v%s lief schon einmal nicht – übersprungen\n", m.version.c_str());
    return;
  }
  String why;
  if (!ota::powerOk(why)) {
    LOG.printf("[au] %s\n", why.c_str());
    return;
  }
  LOG.printf("[au] installiere v%s\n", m.version.c_str());
  p.begin("au", false);
  p.putString("tgt", m.version);
  p.end();
  ota::idleHook = hw::wdtFeed;
  bool ok = ota::installFromUrl(m.url, m.sha256);
  ota::idleHook = nullptr;
  if (ok) {
    storeSave();
    LOG.println("[au] installiert – Neustart");
    LOG.flush();
    delay(200);
    ESP.restart();
  }
  LOG.printf("[au] fehlgeschlagen: %s\n", ota::status);
  p.begin("au", false);
  p.remove("tgt");  // beim nächsten Termin erneut versuchen
  p.end();
}

time_t nextExtraWake(time_t now) {
  time_t best = 0;
  time_t nc = updateNextCheck();
  if (nc > now) best = nc;
  // Beginn der Sonderseite (24.12. 16 Uhr, 1.1. 0 Uhr), ein paar Sekunden danach
  int64_t xs = special::nextStart(localEpoch(now));
  if (xs) {
    time_t t = localToUtc(now, xs) + 5 + (time_t)(rnd() % 10);
    if (t > now && (!best || t < best)) best = t;
  }
  return best;
}

bool extraWakeDue(time_t now) {
  time_t nc = updateNextCheck();
  if (nc && now >= nc - 120) return true;
  // Beginn einer Sonderseite (z. B. Neujahr um 0 Uhr, auch in der Nachtpause): 2 min vorher bis 15 min danach
  int64_t ln = localEpoch(now), st = special::nextStart(ln - 900);
  return st && ln >= st - 120 && ln < st + 900;
}

void maybeFetchOno(time_t now, bool force) {
  if (!cfg.czEnabled) return;
  OnoCache &o = store.ono;
  if (!force && o.nextDue && now >= o.fetched && now < o.nextDue) return;
  bool ok = svc::fetchOno(o);
  // selten abfragen: 2–3 h plus zufällige Sekunden; nach Fehlern nach 60–90 min erneut
  int64_t base = ok ? 120 * 60 : 60 * 60;
  o.nextDue = now + base + (int64_t)(esp_random() % (60 * 60)) + (esp_random() % 60);
}

// Kennung für Ort und Umkreis: ändert sie sich, werden die Tankzeiten neu gelernt
static uint32_t learnKey() {
  int32_t a = (int32_t)lroundf(cfg.lat * 1000), b = (int32_t)lroundf(cfg.lon * 1000);
  return (uint32_t)a * 2654435761u ^ (uint32_t)b * 40503u ^ cfg.radiusKm;
}

String stationList() {
  Preferences p;
  p.begin("stl", true);
  size_t n = p.getBytesLength("list");
  String s;
  if (n) {
    char *buf = (char *)malloc(n + 1);
    if (buf) {
      p.getBytes("list", buf, n);
      buf[n] = 0;
      s = buf;
      free(buf);
    }
  }
  p.end();
  return s.length() ? s : String("[]");
}

static void saveStationList(const String &list) {
  if (!list.length() || list == stationList()) return;  // Flash schonen
  Preferences p;
  p.begin("stl", false);
  p.putBytes("list", list.c_str(), list.length());
  p.end();
}

void applyPrices(const svc::PriceResult &r, time_t now) {
  // Vorwerte für die Trendpfeile sichern
  if (store.fetched) {
    store.nPrev = store.nStations;
    for (int i = 0; i < store.nStations; i++) {
      memcpy(store.prev[i].id, store.st[i].id, sizeof store.prev[i].id);
      memcpy(store.prev[i].price, store.st[i].price, sizeof store.prev[i].price);
    }
  }
  store.nStations = r.n;
  memcpy(store.st, r.st, sizeof(StationRec) * r.n);
  memcpy(store.stats, r.stats, sizeof store.stats);
  store.fetched = now;

  // Tagestief je Sorte
  int64_t ln = localEpoch(now);
  int32_t today = (int32_t)(ln / 86400);
  for (int fu = 0; fu < 3; fu++) {
    const StationRec *best = nullptr;
    for (int i = 0; i < r.n; i++)
      if (r.st[i].open && r.st[i].price[fu] > 0 && (!best || r.st[i].price[fu] < best->price[fu])) best = &r.st[i];
    DayLow &d = store.low[fu];
    if (d.day != today) d.day = 0;
    if (best && (d.day == 0 || best->price[fu] < d.price - 0.0005f)) {
      d.day = today;
      d.price = best->price[fu];
      d.hour = (ln % 86400) / 3600;
      d.min = (ln % 3600) / 60;
      memcpy(d.name, best->title, sizeof d.name);
    }
  }

  // Tankzeiten lernen (je Sorte günstigster Preis und Durchschnitt im Umkreis)
  if (store.learn.key != learnKey()) {
    memset(&store.learn, 0, sizeof store.learn);
    store.learn.key = learnKey();
  }
  float avg[3], mn[3];
  for (int fu = 0; fu < 3; fu++) {
    avg[fu] = r.stats[fu].nOpen ? r.stats[fu].avg : 0;
    mn[fu] = r.stats[fu].nOpen ? r.stats[fu].minP : 0;
  }
  insights::learnAdd(store.learn, today, (int)((ln % 86400) / 3600), avg, mn);
  saveStationList(r.stationList);
}

// ---------------------------------------------------------------- Fernsehprogramm
// Programm nur der angezeigten Seite, im PSRAM (nicht gespeichert)
static tv::Item (*tvItems)[tv::MAX_ITEMS] = nullptr;
static int tvCounts[tv::PER_PAGE];
static bool tvLoaded = false;

// angezeigte TV-Seite (1…), 0 = Spritpreise
static int tvPageShown() { return (cfg.page && cfg.page <= tvPages() && !rescue::safe()) ? cfg.page : 0; }
// Bus & Bahn aktiv (im abgesicherten Betrieb aus)
static bool ovActive() { return cfg.ovEnabled && !rescue::safe(); }

// Programm der Sender auf der angezeigten TV-Seite laden (laufende Sendung kann Stunden vorher begonnen haben)
static void fetchTv(time_t now) {
  static tv::Channel ch[tv::MAX_CHANNELS];
  int n = tv::parseChannels(cfg.tvChannels.c_str(), ch, tv::MAX_CHANNELS);
  int first = (tvPageShown() - 1) * tv::PER_PAGE;
  int cnt = n - first < tv::PER_PAGE ? n - first : tv::PER_PAGE;
  if (cnt <= 0) return;
  if (!tvItems) {
    size_t sz = sizeof(tv::Item) * tv::MAX_ITEMS * tv::PER_PAGE;
    tvItems = (tv::Item(*)[tv::MAX_ITEMS])ps_malloc(sz);
    if (!tvItems) tvItems = (tv::Item(*)[tv::MAX_ITEMS])malloc(sz);
    if (!tvItems) return;
  }
  tvLoaded = svc::tvLoad(ch + first, cnt, now - 6 * 3600, now + 8 * 3600, tvItems, tvCounts) > 0;
}

static void fillTvShow(TvShow &o, const tv::Item &it, time_t now) {
  struct tm a, b;
  time_t s = (time_t)it.start, e = (time_t)it.end;
  localtime_r(&s, &a);
  localtime_r(&e, &b);
  o.sh = a.tm_hour;
  o.sm = a.tm_min;
  o.eh = b.tm_hour;
  o.em = b.tm_min;
  int64_t len = it.end - it.start;
  o.pct = len > 0 && now > it.start ? (uint8_t)((now - it.start) * 100 / len) : 0;
  int64_t left = (it.end - now + 59) / 60;
  o.leftMin = (int16_t)(left < 0 ? 0 : (left > 9999 ? 9999 : left));
  snprintf(o.title, sizeof o.title, "%s", it.title);
  snprintf(o.genre, sizeof o.genre, "%s", it.genre);
}

static void buildTv(TvView &t, time_t now) {
  static tv::Channel ch[tv::MAX_CHANNELS];
  int n = tv::parseChannels(cfg.tvChannels.c_str(), ch, tv::MAX_CHANNELS);
  t.page = tvPageShown();
  t.nPages = tv::pages(n);
  t.error = !tvLoaded;
  if (t.error) return;
  int first = (t.page - 1) * tv::PER_PAGE;
  for (int i = first; i < n && t.nRows < tv::PER_PAGE; i++) {
    TvRow &r = t.row[t.nRows++];
    snprintf(r.channel, sizeof r.channel, "%s", ch[i].name);
    int a, b;
    int k = i - first;
    tv::nowNext(tvItems[k], tvCounts[k], now, a, b);
    if ((r.hasNow = a >= 0)) fillTvShow(r.now, tvItems[k][a], now);
    if ((r.hasNext = b >= 0)) fillTvShow(r.next, tvItems[k][b], now);
  }
}

// ---------------------------------------------------------------- Regenradar
// Ansicht im PSRAM (ca. 90 KB), nur geladen, wenn die Radar-Seite angezeigt wird
static radar::View *radarView = nullptr;

// Selbstheilung (v1.2.2): Vor jedem Schritt des Radarabrufs steht der Schritt im NVS
// (Namespace "rdx", Schlüssel "st"), nach dem Zeichnen wieder 0. Steht beim nächsten Start
// noch ein Schritt dort, ist der letzte Versuch hängen geblieben oder abgestürzt: dann zurück
// zur Spritseite und das Radar für 6 Stunden aussetzen.
static const int RADAR_SKIP_S = 6 * 3600;
static uint8_t radarFailStage = 0;  // Schritt, an dem der letzte Versuch hing (0 = keiner)
static int64_t radarSkipUntil = 0;
static char radarWhyBuf[80];

static const char *radarStageName(uint8_t st) {
  switch (st) {
    case 1: return "beim Laden";
    case 2: return "beim Entpacken";
    case 3: return "beim Aufbereiten";
    case 4: return "beim Zeichnen";
    default: return "";
  }
}

static void radarStage(uint8_t st) {
  Preferences p;
  p.begin("rdx", false);
  p.putUChar("st", st);
  p.end();
  LOG.printf("[radar] Schritt %u\n", st);
}

// Beim Start: hängengebliebenen Versuch erkennen und Aussetzen laden
static void radarCheckHealth(time_t now) {
  Preferences p;
  p.begin("rdx", false);
  uint8_t st = p.getUChar("st", 0);
  radarSkipUntil = p.getLong64("skip", 0);
  radarFailStage = p.getUChar("fs", 0);
  // Neue Firmware: Aussetzen der alten Version aufheben (der Fehler ist womöglich behoben).
  // Ein hängender Schritt der neuen Version wird weiterhin erkannt.
  if (p.getString("v", "") != FW_VERSION) {
    if (radarSkipUntil || radarFailStage) LOG.println("[radar] neue Firmware – Aussetzen aufgehoben");
    st = 0;  // ein offener Schritt stammt von der alten Version
    radarSkipUntil = 0;
    radarFailStage = 0;
    p.putUChar("st", 0);
    p.putLong64("skip", 0);
    p.putUChar("fs", 0);
    p.putString("v", FW_VERSION);
  }
  if (st) {
    radarFailStage = st;
    radarSkipUntil = (int64_t)now + RADAR_SKIP_S;
    p.putUChar("st", 0);
    p.putUChar("fs", st);
    p.putLong64("skip", radarSkipUntil);
    LOG.printf("[radar] letzter Versuch hing %s – Radar 6 h ausgesetzt\n", radarStageName(st));
    if (cfg.page == PAGE_RADAR) {
      cfg.page = 0;  // zurück zur Spritseite
      configSave();
    }
  }
  p.end();
  // Uhr zurückgestellt oder Aussetzen abgelaufen
  if (radarSkipUntil && ((int64_t)now >= radarSkipUntil || radarSkipUntil - (int64_t)now > RADAR_SKIP_S))
    radarSkipUntil = 0;
}

static bool radarSkipped(time_t now) { return radarSkipUntil && (int64_t)now < radarSkipUntil; }

static void fetchRadar(time_t now) {
  if (radarSkipped(now)) {
    struct tm lt;
    time_t u = (time_t)radarSkipUntil;
    localtime_r(&u, &lt);
    snprintf(radarWhyBuf, sizeof radarWhyBuf, "ausgesetzt bis %02d:%02d (hing zuletzt %s)", lt.tm_hour, lt.tm_min,
             radarStageName(radarFailStage));
    return;
  }
  if (!radarView) radarView = (radar::View *)ps_malloc(sizeof(radar::View));
  if (!radarView) return;
  // Schnee statt Regen, wenn es laut aktuellem Wetter höchstens 1 °C hat
  bool snow = store.wx.fetched && now - store.wx.fetched < 3 * 3600 && store.wx.tempNow <= 1.0f;
  svc::radarLoad(now, snow, *radarView, radarStage);
}

static void buildView(MainView &v, time_t now, time_t nextWake, bool wifiOk, const String &ip) {
  memset(&v, 0, sizeof v);
  struct tm lt;
  localtime_r(&now, &lt);
  v.refreshH = lt.tm_hour;
  v.refreshM = lt.tm_min;
  snprintf(v.ip, sizeof v.ip, "%s", ip.c_str());
  v.year = lt.tm_year + 1900;
  v.month = lt.tm_mon + 1;
  v.day = lt.tm_mday;
  v.wday = (lt.tm_wday + 6) % 7;

  v.hasData = store.fetched > 0;
  if (v.hasData) {
    struct tm ft;
    time_t f = (time_t)store.fetched;
    localtime_r(&f, &ft);
    v.dataHour = ft.tm_hour;
    v.dataMin = ft.tm_min;
  }
  v.stale = store.lastError != ERR_NONE;

  // Seite „Jetzt im TV“: Kopfleiste zeigt die Uhrzeit der Anzeige
  if (tvPageShown()) {
    v.tvPage = true;
    buildTv(v.tv, now);
    v.hasData = true;
    v.dataHour = lt.tm_hour;
    v.dataMin = lt.tm_min;
    v.stale = !wifiOk;
  }

  // Seite „Regenradar“: Kopfleiste zeigt die Uhrzeit der Anzeige
  if (radarPageShown()) {
    v.radarPage = true;
    v.radar = radarSkipped(now) ? nullptr : radarView;  // nullptr zeigt die Fehlerseite
    if (!v.radar)
      v.radarWhy = radarSkipped(now) ? radarWhyBuf : wifiOk ? "kein Speicher" : "keine WLAN-Verbindung";
    v.hasData = true;
    v.dataHour = lt.tm_hour;
    v.dataMin = lt.tm_min;
    v.stale = !wifiOk;
  }

  // Bus und Bahn: nächste Abfahrten aus dem Zwischenspeicher
  if (ovActive() && !v.tvPage && !v.radarPage) {
    v.transitBig = cfg.ovBig;
    const int maxDep = cfg.ovBig ? 3 : 2;
    static transit::Conn conns[transit::MAX_CONN];
    int nc = transit::parseConns(cfg.ovConn.c_str(), conns, transit::MAX_CONN);
    for (int c = 0; c < nc; c++) {
      TransitView &t = v.tr[v.nTransit++];
      const transit::Conn &cn = conns[c];
      t.kind = cn.nPairs ? cn.pairs[0].kind : (uint8_t)transit::KIND_BUS;
      transit::badge(cn, t.line, sizeof t.line);
      transit::displayName(cn.fromName, t.from, sizeof t.from);
      transit::displayName(cn.toName, t.to, sizeof t.to);
      const TransitCache &tc = store.ov[c];
      // nur Abfahrten aus einem Abruf, der höchstens 3 h zurückliegt
      if (!tc.fetched || now - tc.fetched > 3 * 3600) continue;
      int ix[3];
      int k = transit::upcoming(tc.deps, tc.nDeps, now, ix, maxDep);
      for (int i = 0; i < k; i++) {
        const transit::Dep &d = tc.deps[ix[i]];
        TransitDep &o = t.dep[t.nDep++];
        struct tm dt;
        time_t s = (time_t)d.sched;
        localtime_r(&s, &dt);
        o.h = dt.tm_hour;
        o.m = dt.tm_min;
        o.delay = d.delay > 99 ? 99 : d.delay;
        o.cancelled = d.cancelled;
        snprintf(o.line, sizeof o.line, "%s", d.line);
      }
    }
    if (v.nTransit) {
      // Das Display aktualisiert öfter als die Preise: Kopfleiste = Uhrzeit der Anzeige,
      // der Stand der Preise steht bei der Sorte
      v.priceInSub = v.hasData;
      v.priceH = v.dataHour;
      v.priceM = v.dataMin;
      v.priceStale = v.stale;
      v.dataHour = lt.tm_hour;
      v.dataMin = lt.tm_min;
      v.stale = !wifiOk;
    }
  }
  v.wifiOk = wifiOk;
  float bv = hw::batteryVolts();
  v.batteryPct = hw::batteryPercent(bv);
  LOG.printf("[bat] %.2f V = %d %%\n", bv, v.batteryPct);

  if (store.lastError != ERR_NONE && !v.tvPage && !v.radarPage) {  // Preisfehler gehören nicht auf TV/Radar
    snprintf(v.statusNote, sizeof v.statusNote, "%s", store.errorMsg);
    v.noteError = true;
  } else if (rescue::safe()) {
    // nach Abstürzen: nur Spritseite (Radar, TV, Bus & Bahn ruhen)
    time_t u = rescue::safeUntil();
    if (u > now) {
      struct tm ut;
      localtime_r(&u, &ut);
      snprintf(v.statusNote, sizeof v.statusNote, "Abgesicherter Betrieb bis %02d:%02d", ut.tm_hour, ut.tm_min);
    } else {
      snprintf(v.statusNote, sizeof v.statusNote, "Abgesicherter Betrieb");
    }
    v.noteError = true;
  } else if (cfg.lastVersion.length() && cfg.lastVersion != FW_VERSION) {
    snprintf(v.statusNote, sizeof v.statusNote, "Aktualisiert auf v%s", FW_VERSION);
  } else if (v.nTransit && store.ovError && wifiOk) {
    snprintf(v.statusNote, sizeof v.statusNote, "Bus/Bahn: keine aktuellen Abfahrten");
    v.noteError = true;
  } else if (!v.radarPage && radarSkipped(now) && cfg.radarEnabled) {
    snprintf(v.statusNote, sizeof v.statusNote, "Regenradar ausgesetzt (hing %s)", radarStageName(radarFailStage));
    v.noteError = true;
  }

  Fuel fu = cfg.fuel;
  v.fuel = fu;
  v.radiusKm = cfg.radiusKm;
  snprintf(v.place, sizeof v.place, "%s", cfg.place.c_str());

  // Stationen für die gewählte Sorte, nach Preis sortiert
  int idx[MAX_STATIONS], n = 0;
  for (int i = 0; i < store.nStations; i++)
    if (store.st[i].open && store.st[i].price[fu] > 0) idx[n++] = i;
  // Einfügesortierung nach Preis, bei Gleichstand nach Entfernung (n <= 12)
  auto less = [&](int a, int b) {
    if (store.st[a].price[fu] != store.st[b].price[fu]) return store.st[a].price[fu] < store.st[b].price[fu];
    return store.st[a].dist < store.st[b].dist;
  };
  for (int i = 1; i < n; i++) {
    int x = idx[i], j = i - 1;
    while (j >= 0 && less(x, idx[j])) {
      idx[j + 1] = idx[j];
      j--;
    }
    idx[j + 1] = x;
  }
  // mit Bus und Bahn nur 3 Tankstellen
  int rows = v.nTransit ? (v.transitBig ? 2 : 3) : 4;
  v.nStations = n < rows ? n : rows;
  // Lieblingstankstelle: steht sie nicht unter den angezeigten, ersetzt sie die letzte Zeile
  if (cfg.favId.length()) {
    for (int k = 0; k < n; k++)
      if (cfg.favId == store.st[idx[k]].id) {
        if (k >= rows) {
          idx[rows - 1] = idx[k];
        }
        break;
      }
  }
  for (int k = 0; k < v.nStations; k++) {
    const StationRec &s = store.st[idx[k]];
    StationView &o = v.st[k];
    o.rank = s.rank[fu] ? s.rank[fu] : k + 1;
    o.fav = cfg.favId.length() && cfg.favId == s.id;
    snprintf(o.name, sizeof o.name, "%s", s.title);
    snprintf(o.street, sizeof o.street, "%s", s.street);
    o.distKm = s.dist;
    o.price = s.price[fu];
    for (int p = 0; p < store.nPrev; p++) {
      if (strcmp(store.prev[p].id, s.id) == 0 && store.prev[p].price[fu] > 0) {
        float d = s.price[fu] - store.prev[p].price[fu];
        o.hasTrend = true;
        o.trend = d < -0.0005f ? -1 : (d > 0.0005f ? 1 : 0);
        break;
      }
    }
  }
  const FuelStats &st = store.stats[fu];
  v.nOpen = st.nOpen;
  v.avg = st.avg;
  v.spanCt = (st.maxP - st.minP) * 100.0f;

  int64_t lnow = localEpoch(now);
  int32_t today = (int32_t)(lnow / 86400);
  int hourNow = (int)((lnow % 86400) / 3600);
  // Ersparnis beim Volltanken an Platz 1 gegenüber dem Durchschnitt
  v.tankLiters = cfg.tankLiters;
  if (v.nStations > 0 && st.nOpen > 1) v.saveEur = (st.avg - v.st[0].price) * cfg.tankLiters;
  insights::Shift shift;
  bool hasShift = upcomingShift(now, shift);
  int64_t nowMin = lnow / 60;
  bool shiftSoon = hasShift && shift.start > nowMin && shift.start - nowMin <= 4 * 60;

  // Wochenvergleich und Tank-Tipp (nur mit aktuellen Daten, höchstens 2 h alt)
  if (v.hasData && st.nOpen > 0) {
    v.hasWeek = insights::weekTrend(store.learn, fu, today, st.avg, v.weekCt);
    if (now - store.fetched < 2 * 3600) {
      insights::TipParams tp{cfg.nightEnabled, cfg.nightFrom, cfg.nightTo};
      // vor einer Schicht zählt nur die Zeit bis Schichtbeginn
      int deadline = shiftSoon && shift.start / 1440 == today ? (int)((shift.start % 1440) / 60) : 24;
      v.tipKind = insights::tankTip(store.learn, fu, today, hourNow, st.minP, tp, v.tip, sizeof v.tip, deadline);
      if (shiftSoon) {
        if (v.tipKind == TIP_NOW) snprintf(v.tip, sizeof v.tip, "Vor der Schicht tanken: jetzt günstig");
        else if (v.tipKind == TIP_WAIT && strncmp(v.tip, "Warten lohnt: ", 14) == 0) {
          char rest[78];
          snprintf(rest, sizeof rest, "%s", v.tip + 14);
          snprintf(v.tip, sizeof v.tip, "Vor der Schicht: %s", rest);
        } else if (v.tipKind == TIP_INFO)
          snprintf(v.tip, sizeof v.tip, "Vor der Schicht am besten jetzt tanken – bis Schichtbeginn wird es kaum günstiger");
      }
    }
  }
  // Hinweis in der Kopfleiste: Ninos Geburtstag, Schicht, eigene Termine, Feiertage
  {
    static insights::Event ev[insights::MAX_EVENTS];
    int ne = insights::parseEvents(cfg.events.c_str(), ev, insights::MAX_EVENTS);
    insights::fillBadge(v, ev, ne, hasShift ? &shift : nullptr, nowMin);
  }

  // Tschechien-Vergleich: nur gültige Werte jünger als 24 h
  const OnoCache &o = store.ono;
  float cz = fu == FUEL_DIESEL ? o.diesel : o.natural95;
  if (cfg.czEnabled && o.fetched && now >= o.fetched && now - o.fetched < 24 * 3600 && cz >= 1.0f && cz <= 3.0f) {
    v.hasCz = true;
    v.czPrice = cz;
    snprintf(v.czLabel, sizeof v.czLabel, "%s", fu == FUEL_DIESEL ? "Diesel" : "Natural 95");
  }

  const DayLow &dl = store.low[fu];
  if (dl.day == today) {
    v.hasDayLow = true;
    v.dayLow = dl.price;
    v.dayLowHour = dl.hour;
    v.dayLowMin = dl.min;
    snprintf(v.dayLowName, sizeof v.dayLowName, "%s", dl.name);
  }

  const WeatherCache &w = store.wx;
  if (w.fetched && now - w.fetched < 6 * 3600) {
    v.hasWeather = true;
    v.tempNow = w.tempNow;
    v.codeNow = w.codeNow;
    v.isDay = w.isDay;
    v.tmin = w.tmin;
    v.tmax = w.tmax;
    v.rainProb = w.rainProb;
    for (int i = 0; i < 3; i++) v.fc[i] = {w.fcWday[i], w.fcCode[i], w.fcMin[i], w.fcMax[i]};
    insights::DayWeather td{w.codeToday, w.tmin, w.rainProb}, tm{w.fcCode[0], w.fcMin[0], w.fcRain[0]};
    v.ice = insights::iceWarning(td, tm, hourNow, v.iceText, sizeof v.iceText);
    // Wetter für Hin- und Rückweg zur nächsten Schicht (innerhalb der nächsten 24 h)
    if (hasShift && w.hN && shift.start - nowMin <= 24 * 60) {
      struct Trip {
        const char *what;
        int64_t atMin;    // Zeitpunkt für das Wetter (Hinweg: 30 min vor Beginn)
        int64_t showMin;  // angezeigte Uhrzeit
      } trips[2] = {{"Hinweg", shift.start - 30, shift.start}, {"Heimweg", shift.end, shift.end}};
      for (int i = 0; i < 2; i++) {
        if (i == 0 && shift.start <= nowMin) continue;  // Schicht läuft schon: nur Heimweg
        int idx = (int)((trips[i].atMin * 60 - w.hStart) / 3600);
        if (idx < 0 || idx >= w.hN) continue;
        insights::HourWx hw{w.hTemp[idx], w.hCode[idx], w.hProb[idx]};
        int k = v.nTrips++;
        int32_t d = (int32_t)(trips[i].showMin / 1440);
        int mod = (int)(trips[i].showMin % 1440);
        char t[8];
        if (mod % 60) snprintf(t, sizeof t, "%d:%02d", mod / 60, mod % 60);
        else snprintf(t, sizeof t, "%d", mod / 60);
        snprintf(v.tripLabel[k], sizeof v.tripLabel[k], "%s %s %s Uhr", trips[i].what,
                 cal::WEEKDAY_SHORT[((d + 3) % 7 + 7) % 7], t);
        v.tripTemp[k] = hw.temp;
        insights::tripCond(hw, v.tripCond[k], sizeof v.tripCond[k]);
        v.tripLevel[k] = (uint8_t)insights::tripLevel(hw);
      }
    }
    v.hasSun = true;
    v.sunriseH = w.sunriseH;
    v.sunriseM = w.sunriseM;
    v.sunsetH = w.sunsetH;
    v.sunsetM = w.sunsetM;
  }

  float t, h;
  if (hw::readSht4x(t, h)) {
    v.hasRoom = true;
    v.roomT = t;
    v.roomH = h;
  }

  if (nextWake) {
    struct tm nt;
    localtime_r(&nextWake, &nt);
    v.hasNext = true;
    v.nextH = nt.tm_hour;
    v.nextM = nt.tm_min;
  }
  v.nightEnabled = cfg.nightEnabled;
  v.nightFromH = cfg.nightFrom / 60;
  v.nightFromM = cfg.nightFrom % 60;
  v.nightToH = cfg.nightTo / 60;
  v.nightToM = cfg.nightTo % 60;
}

// Abfahrten aller Verbindungen holen; alle paar Tage auch die Linien neu lernen
static void fetchTransit(time_t now, bool mayRelearn) {
  static transit::Conn conns[transit::MAX_CONN];
  int nc = transit::parseConns(cfg.ovConn.c_str(), conns, transit::MAX_CONN);
  if (!nc) return;
  if (mayRelearn && (!store.ovLearnedAt || now - store.ovLearnedAt > OV_RELEARN_S || now < store.ovLearnedAt)) {
    bool all = true;
    for (int c = 0; c < nc; c++) {
      String err;
      transit::Conn tmp = conns[c];
      if (svc::vvoLearn(tmp, err)) {
        // Mit den bisher bekannten Linien zusammenführen: Abends oder am Wochenende fahren nicht alle
        // Linien, die sollen dadurch nicht verloren gehen
        for (int i = 0; i < conns[c].nPairs && tmp.nPairs < transit::MAX_PAIRS; i++) {
          const transit::Pair &o = conns[c].pairs[i];
          bool known = false;
          for (int j = 0; j < tmp.nPairs; j++)
            if (!strcmp(tmp.pairs[j].line, o.line) && !strcmp(tmp.pairs[j].dir, o.dir)) known = true;
          if (!known) tmp.pairs[tmp.nPairs++] = o;
        }
        conns[c] = tmp;
      } else {  // bei Fehlern die alten Linien behalten
        all = false;
        LOG.printf("[vvo] Lernen fehlgeschlagen: %s\n", err.c_str());
      }
    }
    if (all) store.ovLearnedAt = now;
    static char buf[1400];
    buf[0] = 0;
    for (int c = 0; c < nc; c++) transit::appendConn(conns[c], buf, sizeof buf);
    if (cfg.ovConn != buf) {
      cfg.ovConn = buf;
      configSave();
    }
  }
  bool ok = true;
  for (int c = 0; c < nc; c++) {
    if (!conns[c].nPairs) continue;
    TransitCache tc = store.ov[c];
    if (svc::vvoDepartures(conns[c], tc)) {
      tc.fetched = now;
      store.ov[c] = tc;
    } else ok = false;
  }
  store.ovError = !ok;
}

// Art der Sonderseite, die gerade auf dem Display steht (0 = keine; dann bei Timer-Weckungen nicht neu zeichnen)
RTC_DATA_ATTR static uint8_t rtcSpecialDrawn = 0;

void runCycle(bool alreadyOnline, bool timerWake) {
  // Schutz gegen Einfrieren: hängt ein Schritt länger als 2 Minuten, startet der Chip neu
  hw::wdtStart(120);
  autoUpdateBootCheck();
  bool online = alreadyOnline || net::connect(cfg.wifiSsid, cfg.wifiPass);
  if (online && cfg.deviceOffset < 0) {
    // esp_random() liefert erst mit aktivem WLAN echte Zufallswerte
    cfg.deviceOffset = esp_random() % 60;
    configSave();
  }
  bool timeOk = net::syncTime(online);
  time_t now = time(nullptr);
  rescue::update(now, timeOk);
  radarCheckHealth(now);
  struct tm nowLt;
  localtime_r(&now, &nowLt);
  // Sonderseite (Weihnachten/Neujahr): zu Beginn des Zeitraums einmal je Jahr von selbst zeigen, danach zurück
  uint8_t spKind = specialKind();
  if (timeOk) {
    if (spKind != special::NONE) {
      Preferences p;
      p.begin("sp", false);
      const char *key = spKind == special::NEWYEAR ? "n" : "x";
      if (p.getUShort(key, 0) != nowLt.tm_year + 1900) {
        p.putUShort(key, nowLt.tm_year + 1900);
        cfg.page = PAGE_SPECIAL;
        configSave();
        LOG.printf("[sp] Sonderseite %u\n", spKind);
      }
      p.end();
    } else if (cfg.page == PAGE_SPECIAL) {
      cfg.page = 0;
      configSave();
    }
  }
  // Frisch installierte Firmware: erst die Spritseite zeigen und sich damit bestätigen.
  // Sonst könnte ein Neustart durch den Watchdog auf eine ältere (womöglich hängende) Version zurückfallen.
  if (ota::isPendingVerify() && cfg.page == PAGE_RADAR) {
    LOG.println("[ota] neue Firmware noch unbestätigt – zuerst die Spritseite");
    cfg.page = 0;
    configSave();
  }
  bool shown = false;
  bool dataOk = false;  // für Rollback-Schutz: hat der Abruf geklappt?

  // Mit Bus und Bahn weckt der Timer öfter; Preise nur, wenn sie laut Zeitplan fällig sind
  bool fuelDue = !timerWake || !store.nextFuelAt || now >= store.nextFuelAt - 90 || now < store.lastAttempt ||
                 store.nextFuelAt - now > 6 * 3600;
  LOG.printf("[cycle] Preise %s\n", fuelDue ? "fällig" : "noch nicht fällig");

  if (online) {
    if (!cfg.apiKey.length()) {
      store.lastError = ERR_KEY;
      snprintf(store.errorMsg, sizeof store.errorMsg, "Kein Tankerkönig-API-Key eingetragen");
    } else if (fuelDue && (!store.fetched || now - store.lastAttempt >= MIN_FETCH_GAP_S || now < store.lastAttempt)) {
      store.lastAttempt = now;
      static svc::PriceResult r;
      r = svc::PriceResult();
      svc::fetchPrices(cfg.lat, cfg.lon, cfg.radiusKm, cfg.apiKey, cfg.favId, r);
      if (r.err == ERR_NONE) {
        applyPrices(r, now);
        store.lastError = ERR_NONE;
        store.errorMsg[0] = 0;
        dataOk = true;
      } else {
        store.lastError = r.err;
        snprintf(store.errorMsg, sizeof store.errorMsg, "%s", r.message.c_str());
      }
    } else {
      LOG.println("[tk] Preise nicht fällig bzw. letzte Abfrage < 5 min her, nutze gespeicherte Daten");
      dataOk = store.lastError == ERR_NONE;
    }
    bool wxOk = store.wx.fetched && now - store.wx.fetched <= WEATHER_MAX_AGE_S && now >= store.wx.fetched;
    if (!wxOk) {
      WeatherCache w = store.wx;
      wxOk = svc::fetchWeather(cfg.lat, cfg.lon, w);
      if (wxOk) store.wx = w;
    }
    maybeFetchOno(now);
    if (tvPageShown()) fetchTv(now);
    else if (radarPageShown()) fetchRadar(now);
    else if (ovActive() && !specialPageShown()) fetchTransit(now, fuelDue);
    // täglich 12 und 21 Uhr: neue Firmware suchen und installieren (startet dann neu)
    if (timeOk) autoUpdate(now);
    // ohne API-Key gilt der Wetterabruf als Nachweis, dass Netz und Daten funktionieren
    if (!cfg.apiKey.length()) dataOk = wxOk;
  } else {
    store.lastError = ERR_WIFI;
    snprintf(store.errorMsg, sizeof store.errorMsg, "Keine WLAN-Verbindung");
  }
  String ip = online ? WiFi.localIP().toString() : String();
  net::off();

  time_t next = 0;
  if (timeOk) {
    // Zeitplan der Preise (mit Zufallsanteil) nur nach einer Abfrage neu würfeln
    if (fuelDue || !store.nextFuelAt || store.nextFuelAt <= now) store.nextFuelAt = computeNextWake(now);
    next = (time_t)store.nextFuelAt;
    if (radarPageShown()) {
      // Regenradar veraltet schnell: alle 15 min (plus ein paar Sekunden Zufall), nicht in der Nachtpause
      time_t tw = now + radar::INTERVAL_MIN * 60 + (time_t)(rnd() % 40);
      if (tw < next && !sched::inNight(localEpoch(tw), schedParams())) next = tw;
    } else if (ovActive() && cfg.ovConn.length() && !tvPageShown() && !specialPageShown()) {
      // Abfahrten öfter: nach dem eingestellten Intervall (plus ein paar Sekunden Zufall),
      // aber nicht in der Nachtpause
      time_t tw = now + cfg.ovInterval * 60 + (time_t)(rnd() % 40);
      if (tw < next && (!sched::inNight(localEpoch(tw), schedParams()) || preShiftWindow(tw))) next = tw;
    }
    // Update-Suche und Beginn der Sonderseite
    time_t ex = nextExtraWake(now);
    if (ex > now && ex < next) next = ex;
  }
  store.nextWake = next;
  static MainView v;
  bool radarShown = radarPageShown();
  bool xmShown = specialPageShown();
  bool spDrawn = xmShown && rtcSpecialDrawn == spKind;
  // nicht neu zeichnen: Sonderseite steht schon / Weckung nur für die Update-Suche in der Nachtpause.
  // Eine neue Sonderseite (Neujahr um 0 Uhr) wird auch in der Nachtpause gezeichnet.
  bool nightNow = timerWake && timeOk && sched::inNight(localEpoch(now), schedParams()) && !preShiftWindow(now);
  bool skipDraw = (spDrawn && timerWake) || (nightNow && !(xmShown && !spDrawn));
  if (skipDraw) {
    LOG.println("[epd] Bild bleibt stehen");
  } else {
    if (radarShown) radarStage(4);
    hw::wdtFeed();
    if (xmShown) {
      if (spKind == special::NEWYEAR) ui::renderNewYear(hw::canvas(), nowLt.tm_year + 1900);
      else ui::renderXmas(hw::canvas(), nowLt.tm_year + 1900);
    } else {
      buildView(v, now, next, online, ip);
      if (cfg.layout == 1) ui::renderMainModern(hw::canvas(), v);
      else ui::renderMain(hw::canvas(), v);
    }
    hw::displayShow();
    if (radarShown) radarStage(0);
    rtcSpecialDrawn = xmShown ? spKind : (uint8_t)special::NONE;
  }
  shown = true;
  rescue::cycleOk();

  // Rollback-Schutz: nur bestätigen, wenn WLAN + Daten + Anzeige geklappt haben
  if (online && dataOk && shown) ota::markValidIfPending();
  if (cfg.lastVersion != FW_VERSION) {
    // "Aktualisiert auf …" nur einmal anzeigen (also erst, wenn die normale Seite gezeichnet wurde)
    if (dataOk && !xmShown && !skipDraw) {
      cfg.lastVersion = FW_VERSION;
      configSave();
    }
  }
  storeSave();
  // ohne gültige Uhrzeit in 30 min erneut versuchen
  hw::deepSleep(next ? next : time(nullptr) + 30 * 60, hw::WAKE_KEY0 | hw::WAKE_KEY1 | hw::WAKE_KEY2);
}

static void fillGift(GiftView &g) {
  memset(&g, 0, sizeof g);
  snprintf(g.line1, sizeof g.line1, "%s", cfg.giftLine1.c_str());
  snprintf(g.line2, sizeof g.line2, "%s", cfg.giftLine2.c_str());
  snprintf(g.ssid, sizeof g.ssid, "%s", cfg.apSsid.c_str());
  snprintf(g.password, sizeof g.password, "%s", cfg.apPass.c_str());
  snprintf(g.switchHint, sizeof g.switchHint, "%s", GIFT_SWITCH_HINT);
}

void showGiftAndSleep() {
  static GiftView g;
  fillGift(g);
  ui::renderGift(hw::canvas(), g);
  hw::displayShow();
  hw::deepSleep(0, hw::WAKE_KEY0);
}

void activateGiftMode() {
  LOG.println("[gift] Geschenkmodus wird aktiviert");
  WiFi.disconnect(true, true);  // auch die im WLAN-Treiber gespeicherten Daten
  cfg.wifiSsid = "";
  cfg.wifiPass = "";
  cfg.giftMode = true;
  configSave();
  storeClearHistory();
  WiFi.mode(WIFI_OFF);
  showGiftAndSleep();
}

void drawSetupScreen(const char *title, const char *reason, bool gift) {
  static SetupView s;
  memset(&s, 0, sizeof s);
  snprintf(s.ssid, sizeof s.ssid, "%s", cfg.apSsid.c_str());
  snprintf(s.password, sizeof s.password, "%s", cfg.apPass.c_str());
  snprintf(s.title, sizeof s.title, "%s", title);
  snprintf(s.reason, sizeof s.reason, "%s", reason);
  snprintf(s.version, sizeof s.version, "%s", FW_VERSION);
  s.gift = gift;
  ui::renderSetup(hw::canvas(), s);
  hw::displayShow();
}

void drawMaintenanceScreen(const String &ip, int minutes) {
  static MaintenanceView m;
  memset(&m, 0, sizeof m);
  snprintf(m.ip, sizeof m.ip, "%s", ip.c_str());
  snprintf(m.mdns, sizeof m.mdns, "%s.local", MDNS_NAME);
  snprintf(m.version, sizeof m.version, "%s", FW_VERSION);
  m.minutes = minutes;
  ui::renderMaintenance(hw::canvas(), m);
  hw::displayShow();
}

void drawMessage(const char *title, const char *l1, const char *l2) {
  ui::renderMessage(hw::canvas(), title, l1, l2);
  hw::displayShow();
}

void drawGiftConfirm() {
  ui::renderGiftConfirm(hw::canvas());
  hw::displayShow();
}

}  // namespace app
