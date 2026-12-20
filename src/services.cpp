#include "services.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <array>
#include <vector>

#include "hw.h"
#include "net.h"
#include "version.h"

#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include "ui/calendar.h"
#include "ui/ono.h"
#include "ui/radar_inflate.h"

namespace svc {

// Texte wie "GROSSENHAINER STR." in "Großenhainer Str." umwandeln (nur bei reiner Großschreibung)
static String prettify(const String &in) {
  bool hasLower = false, hasUpper = false;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c >= 'a' && c <= 'z') hasLower = true;
    if (c >= 'A' && c <= 'Z') hasUpper = true;
  }
  String s = in;
  s.trim();
  if (hasLower || !hasUpper) return s;
  String o;
  bool start = true;
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    // UTF-8 Umlaute ÄÖÜ → äöü (0xC3 0x84/0x96/0x9C → 0xA4/0xB6/0xBC)
    if (c == 0xC3 && i + 1 < s.length()) {
      uint8_t d = s[i + 1];
      if (!start && (d == 0x84 || d == 0x96 || d == 0x9C)) d += 0x20;
      o += (char)c;
      o += (char)d;
      i++;
      start = false;
      continue;
    }
    if (isalpha(c)) {
      o += start ? (char)toupper(c) : (char)tolower(c);
      start = false;
    } else {
      o += (char)c;
      start = (c == ' ' || c == '-' || c == '/' || c == '(' || c == '.');
    }
  }
  o.replace("Strasse", "Straße");
  o.replace("strasse", "straße");
  return o;
}

static void copyStr(char *dst, size_t n, const String &s) {
  strncpy(dst, s.c_str(), n - 1);
  dst[n - 1] = 0;
}

static float priceOf(JsonVariantConst v) {
  if (v.is<float>() || v.is<int>()) return v.as<float>();
  return 0;  // false / null = kein Preis
}

void fetchPrices(float lat, float lon, int radiusKm, const String &apiKey, const String &favId, PriceResult &r) {
  char url[256];
  snprintf(url, sizeof url,
           "https://creativecommons.tankerkoenig.de/json/list.php?lat=%.5f&lng=%.5f&rad=%d&type=all&apikey=%s", lat,
           lon, radiusKm, net::urlEncode(apiKey).c_str());
  String body;
  int code = net::httpsGet(url, body, 96 * 1024);
  LOG.printf("[tk] HTTP %d, %u Bytes\n", code, (unsigned)body.length());
  if (code <= 0) {
    r.err = ERR_NET;
    r.message = "Tankerkönig nicht erreichbar";
    return;
  }
  JsonDocument filter;
  filter["ok"] = true;
  filter["message"] = true;
  JsonObject f = filter["stations"][0].to<JsonObject>();
  for (const char *k : {"id", "name", "brand", "street", "houseNumber", "dist", "e5", "e10", "diesel", "isOpen"})
    f[k] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  if (e) {
    r.err = ERR_API;
    r.message = code == 200 ? "Antwort nicht lesbar" : "API-Fehler (HTTP " + String(code) + ")";
    return;
  }
  if (!doc["ok"].as<bool>()) {
    String msg = doc["message"] | "";
    LOG.printf("[tk] Fehler: %s\n", msg.c_str());
    String low = msg;
    low.toLowerCase();
    if (low.indexOf("apikey") >= 0 || low.indexOf("api-key") >= 0 || code == 401 || code == 403) {
      r.err = ERR_KEY;
      r.message = "API-Key ungültig";
    } else {
      r.err = ERR_API;
      r.message = msg.length() ? msg.substring(0, 44) : "API-Fehler";
    }
    return;
  }

  struct Tmp {
    JsonObjectConst o;
    float p[3];
    bool open;
    float dist;
  };
  std::vector<Tmp> all;
  for (JsonObjectConst s : doc["stations"].as<JsonArrayConst>()) {
    Tmp t;
    t.o = s;
    t.p[0] = priceOf(s["e5"]);
    t.p[1] = priceOf(s["e10"]);
    t.p[2] = priceOf(s["diesel"]);
    t.open = s["isOpen"] | false;
    t.dist = s["dist"] | 0.0f;
    all.push_back(t);
  }
  // Statistik je Sorte über alle geöffneten Stationen mit Preis
  for (int fu = 0; fu < 3; fu++) {
    FuelStats &st = r.stats[fu];
    st = {};
    double sum = 0;
    for (auto &t : all) {
      if (!t.open || t.p[fu] <= 0) continue;
      if (st.nOpen == 0 || t.p[fu] < st.minP) st.minP = t.p[fu];
      if (t.p[fu] > st.maxP) st.maxP = t.p[fu];
      sum += t.p[fu];
      st.nOpen++;
    }
    st.avg = st.nOpen ? (float)(sum / st.nOpen) : 0;
  }
  // je Sorte die 4 günstigsten übernehmen; Rang jeder Station merken
  std::vector<int> chosen;
  std::vector<std::array<uint8_t, 3>> rank(all.size(), {0, 0, 0});
  for (int fu = 0; fu < 3; fu++) {
    std::vector<int> idx;
    for (int i = 0; i < (int)all.size(); i++)
      if (all[i].open && all[i].p[fu] > 0) idx.push_back(i);
    std::sort(idx.begin(), idx.end(), [&](int a, int b) {
      if (all[a].p[fu] != all[b].p[fu]) return all[a].p[fu] < all[b].p[fu];
      return all[a].dist < all[b].dist;
    });
    for (int k = 0; k < (int)idx.size(); k++) rank[idx[k]][fu] = k < 255 ? k + 1 : 255;
    for (int k = 0; k < (int)idx.size() && k < 4; k++)
      if (std::find(chosen.begin(), chosen.end(), idx[k]) == chosen.end()) chosen.push_back(idx[k]);
  }
  // Lieblingstankstelle immer mitnehmen
  if (favId.length())
    for (int i = 0; i < (int)all.size(); i++)
      if (favId == (all[i].o["id"] | "") && std::find(chosen.begin(), chosen.end(), i) == chosen.end())
        chosen.push_back(i);

  // Liste aller Stationen (nach Entfernung) für die Auswahl im Portal
  {
    std::vector<int> byDist;
    for (int i = 0; i < (int)all.size(); i++) byDist.push_back(i);
    std::sort(byDist.begin(), byDist.end(), [&](int a, int b) { return all[a].dist < all[b].dist; });
    JsonDocument ld;
    JsonArray arr = ld.to<JsonArray>();
    for (int k = 0; k < (int)byDist.size() && k < 40; k++) {
      JsonObjectConst s = all[byDist[k]].o;
      JsonObject o = arr.add<JsonObject>();
      o["id"] = s["id"] | "";
      String brand = s["brand"] | "";
      brand.trim();
      o["t"] = brand.length() ? brand : prettify(s["name"] | "");
      String street = prettify(s["street"] | "");
      String hn = s["houseNumber"] | "";
      hn.trim();
      if (hn.length()) street += " " + hn;
      o["s"] = street;
      o["d"] = all[byDist[k]].dist;
    }
    serializeJson(ld, r.stationList);
  }
  r.n = 0;
  for (int i : chosen) {
    if (r.n >= MAX_STATIONS) break;
    StationRec &d = r.st[r.n++];
    memset(&d, 0, sizeof d);
    JsonObjectConst s = all[i].o;
    copyStr(d.id, sizeof d.id, s["id"] | "");
    String brand = s["brand"] | "";
    brand.trim();
    String title = brand.length() ? brand : prettify(s["name"] | "");
    copyStr(d.title, sizeof d.title, title);
    String street = prettify(s["street"] | "");
    String hn = s["houseNumber"] | "";
    hn.trim();
    if (hn.length()) street += " " + hn;
    copyStr(d.street, sizeof d.street, street);
    d.dist = all[i].dist;
    for (int fu = 0; fu < 3; fu++) {
      d.price[fu] = all[i].p[fu];
      d.rank[fu] = rank[i][fu];
    }
    d.open = all[i].open;
  }
  LOG.printf("[tk] %u Stationen, %d übernommen\n", (unsigned)all.size(), r.n);
}

static void hm(const char *iso, uint8_t &h, uint8_t &m) {
  // "2026-12-18T08:05"
  const char *t = strchr(iso, 'T');
  if (t) {
    h = atoi(t + 1);
    m = atoi(t + 4);
  }
}

bool fetchWeather(float lat, float lon, WeatherCache &w) {
  char url[400];
  snprintf(url, sizeof url,
           "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
           "&current=temperature_2m,weather_code,is_day"
           "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
           "&hourly=temperature_2m,precipitation_probability,weather_code&forecast_hours=48"
           "&timezone=Europe%%2FBerlin&forecast_days=4",
           lat, lon);
  String body;
  int code = net::httpsGet(url, body, 16 * 1024);
  LOG.printf("[wx] HTTP %d, %u Bytes\n", code, (unsigned)body.length());
  if (code != 200) return false;
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  JsonObjectConst cur = doc["current"];
  JsonObjectConst d = doc["daily"];
  if (cur.isNull() || d.isNull()) return false;
  w.tempNow = cur["temperature_2m"] | 0.0f;
  w.codeNow = cur["weather_code"] | 0;
  w.isDay = (cur["is_day"] | 1) == 1;
  w.tmin = d["temperature_2m_min"][0] | 0.0f;
  w.tmax = d["temperature_2m_max"][0] | 0.0f;
  w.rainProb = d["precipitation_probability_max"][0] | 0;
  w.codeToday = d["weather_code"][0] | 0;
  hm(d["sunrise"][0] | "", w.sunriseH, w.sunriseM);
  hm(d["sunset"][0] | "", w.sunsetH, w.sunsetM);
  for (int i = 0; i < 3; i++) {
    const char *date = d["time"][i + 1] | "2026-01-01";
    int y = atoi(date), m = atoi(date + 5), dd = atoi(date + 8);
    w.fcWday[i] = cal::weekday(y, m, dd);
    w.fcCode[i] = d["weather_code"][i + 1] | 0;
    w.fcMin[i] = d["temperature_2m_min"][i + 1] | 0.0f;
    w.fcMax[i] = d["temperature_2m_max"][i + 1] | 0.0f;
    w.fcRain[i] = d["precipitation_probability_max"][i + 1] | 0;
  }
  // Stundenwerte (ab der aktuellen Stunde)
  JsonObjectConst hr = doc["hourly"];
  w.hN = 0;
  const char *t0 = hr["time"][0] | "";
  if (strlen(t0) >= 13) {
    w.hStart = (int64_t)cal::daysFromCivil(atoi(t0), atoi(t0 + 5), atoi(t0 + 8)) * 86400 + atoi(t0 + 11) * 3600;
    JsonArrayConst ta = hr["temperature_2m"], pa = hr["precipitation_probability"], ca = hr["weather_code"];
    int n = ta.size() < 48 ? (int)ta.size() : 48;
    for (int i = 0; i < n; i++) {
      w.hTemp[i] = (int8_t)lroundf(ta[i] | 0.0f);
      w.hProb[i] = (uint8_t)(pa[i] | 0);
      w.hCode[i] = (uint8_t)(ca[i] | 0);
    }
    w.hN = n;
  }
  w.fetched = time(nullptr);
  return true;
}

bool fetchOno(OnoCache &o) {
  String body;
  int code = net::httpsGet("https://m.tank-ono.cz/de/index.php?page=cenik", body, 32 * 1024, true);
  LOG.printf("[ono] HTTP %d, %u Bytes\n", code, (unsigned)body.length());
  if (code != 200) {
    snprintf(o.status, sizeof o.status, "Tank ONO: nicht erreichbar (%d)", code);
    return false;
  }
  float n95 = 0, dsl = 0;
  bool a = ono::parseEur(body.c_str(), "NATURAL 95", n95);
  bool b = ono::parseEur(body.c_str(), "DIESEL", dsl);
  if (!a && !b) {
    snprintf(o.status, sizeof o.status, "Tank ONO: Preis nicht gefunden");
    LOG.println("[ono] Preis nicht gefunden");
    return false;
  }
  o.natural95 = a ? n95 : 0;
  o.diesel = b ? dsl : 0;
  o.fetched = time(nullptr);
  snprintf(o.status, sizeof o.status, "%s", (a && b) ? "" : "Tank ONO: Preis nicht gefunden");
  LOG.printf("[ono] Natural 95 %.3f, Diesel %.3f\n", o.natural95, o.diesel);
  return true;
}

void geocode(const String &query, GeoResult &r) {
  String q = query;
  q.trim();
  bool plzOnly = q.length() == 5;
  for (size_t i = 0; i < q.length() && plzOnly; i++)
    if (!isdigit((uint8_t)q[i])) plzOnly = false;
  String url = "https://nominatim.openstreetmap.org/search?format=jsonv2&limit=1&addressdetails=1&countrycodes=de"
               "&accept-language=de";
  if (plzOnly) url += "&postalcode=" + q;
  else url += "&q=" + net::urlEncode(q);
  String body;
  int code = net::httpsGet(url, body, 16 * 1024);
  LOG.printf("[geo] HTTP %d\n", code);
  if (code != 200) {
    r.error = code <= 0 ? "Keine Internetverbindung" : "Ortssuche fehlgeschlagen (HTTP " + String(code) + ")";
    return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, body) || !doc.is<JsonArray>() || doc.as<JsonArray>().size() == 0) {
    r.error = "Ort nicht gefunden. Bitte PLZ oder Adresse prüfen.";
    return;
  }
  JsonObjectConst h = doc[0];
  r.lat = atof(h["lat"] | "0");
  r.lon = atof(h["lon"] | "0");
  JsonObjectConst a = h["address"];
  String city;
  for (const char *k : {"city", "town", "village", "municipality", "suburb", "county"}) {
    if (a[k].is<const char *>()) {
      city = a[k].as<const char *>();
      break;
    }
  }
  String plz = a["postcode"] | "";
  if (plzOnly) plz = q;
  r.place = plz.length() ? plz + " " + city : city;
  r.place.trim();
  r.display = h["display_name"] | "";
  r.ok = r.lat != 0 && r.lon != 0;
  if (!r.ok) r.error = "Ort nicht gefunden";
}

// ---------------------------------------------------------------- Bus und Bahn (VVO)
// Offene Schnittstelle des Verkehrsverbunds Oberelbe (webapi.vvo-online.de), ohne Anmeldung

static const char *VVO = "https://webapi.vvo-online.de";

void vvoFindStop(const String &query, StopResult &r) {
  JsonDocument req;
  req["query"] = query;
  req["limit"] = 1;
  req["stopsOnly"] = true;
  String json, body;
  serializeJson(req, json);
  int code = net::httpsPostJson(String(VVO) + "/tr/pointfinder", json, body, 16 * 1024);
  LOG.printf("[vvo] Haltestelle „%s“: HTTP %d\n", query.c_str(), code);
  JsonDocument doc;
  if (code != 200 || deserializeJson(doc, body)) {
    r.error = "Die Haltestellensuche ist gerade nicht erreichbar.";
    return;
  }
  const char *p = doc["Points"][0] | "";
  // "33000028|||Hauptbahnhof|…" bzw. "33003370||Pirna|Bahnhof|…": ID, -, Ort, Name
  String s = p;
  int b0 = s.indexOf('|'), b1 = s.indexOf('|', b0 + 1), b2 = s.indexOf('|', b1 + 1), b3 = s.indexOf('|', b2 + 1);
  if (b0 <= 0 || b3 < 0) {
    r.error = "Haltestelle „" + query + "“ nicht gefunden.";
    return;
  }
  r.id = s.substring(0, b0);
  String city = s.substring(b1 + 1, b2), name = s.substring(b2 + 1, b3);
  r.name = city.length() && city != "Dresden" ? city + " " + name : name;
  r.ok = true;
}

bool vvoLearn(transit::Conn &c, String &error) {
  JsonDocument req;
  req["origin"] = c.fromId;
  req["destination"] = c.toId;
  req["isarrivaltime"] = false;
  req["shorttermchanges"] = true;
  req["mapdata"] = false;
  String json, body;
  serializeJson(req, json);
  int code = net::httpsPostJson(String(VVO) + "/tr/trips", json, body, 256 * 1024);
  LOG.printf("[vvo] Verbindungen %s → %s: HTTP %d, %u Bytes\n", c.fromId, c.toId, code, (unsigned)body.length());
  if (code != 200) {
    error = "Die Verbindungssuche ist gerade nicht erreichbar.";
    return false;
  }
  JsonDocument filter;
  JsonObject fr = filter["Routes"][0].to<JsonObject>();
  fr["Interchanges"] = true;
  JsonObject fp = fr["PartialRoutes"][0].to<JsonObject>();
  fp["Mot"]["Type"] = true;
  fp["Mot"]["Name"] = true;
  fp["Mot"]["Direction"] = true;
  fp["RegularStops"][0]["Platform"]["Name"] = true;
  JsonDocument doc;
  body.trim();
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) {
    error = "Antwort der Verbindungssuche nicht lesbar.";
    return false;
  }
  int n = 0;
  transit::Pair pairs[transit::MAX_PAIRS];
  for (JsonObjectConst r : doc["Routes"].as<JsonArrayConst>()) {
    if ((r["Interchanges"] | 1) != 0) continue;
    // genau ein Abschnitt mit einem Verkehrsmittel (Fußwege davor/danach sind egal)
    JsonObjectConst leg;
    int legs = 0;
    for (JsonObjectConst p : r["PartialRoutes"].as<JsonArrayConst>()) {
      const char *type = p["Mot"]["Type"] | "";
      if (!type[0] || !strcmp(type, "Footpath") || !(p["Mot"]["Name"] | "")[0]) continue;
      leg = p;
      legs++;
    }
    if (legs != 1) continue;
    transit::Pair pr;
    memset(&pr, 0, sizeof pr);
    snprintf(pr.line, sizeof pr.line, "%s", leg["Mot"]["Name"] | "");
    snprintf(pr.dir, sizeof pr.dir, "%s", leg["Mot"]["Direction"] | "");
    snprintf(pr.plat, sizeof pr.plat, "%s", leg["RegularStops"][0]["Platform"]["Name"] | "");
    transit::sanitize(pr.line);
    transit::sanitize(pr.dir);
    transit::sanitize(pr.plat);
    pr.kind = transit::kindOf(leg["Mot"]["Type"] | "");
    bool dup = false;
    for (int i = 0; i < n; i++)
      if (!strcmp(pairs[i].line, pr.line) && !strcmp(pairs[i].dir, pr.dir)) dup = true;
    if (!dup && n < transit::MAX_PAIRS) pairs[n++] = pr;
  }
  if (!n) {
    error = String("Keine direkte Verbindung von „") + c.fromName + "“ nach „" + c.toName + "“ gefunden.";
    return false;
  }
  c.nPairs = n;
  memcpy(c.pairs, pairs, sizeof(transit::Pair) * n);
  return true;
}

bool vvoDepartures(const transit::Conn &c, TransitCache &out) {
  JsonDocument req;
  req["stopid"] = c.fromId;
  req["limit"] = 40;
  req["shorttermchanges"] = true;
  req["mentzonly"] = false;
  // nur die Verkehrsmittel der gelernten Linien abfragen
  JsonArray mot = req["mot"].to<JsonArray>();
  bool k[3] = {false, false, false};
  for (int i = 0; i < c.nPairs; i++)
    if (c.pairs[i].kind < 3) k[c.pairs[i].kind] = true;
  if (k[transit::KIND_BUS]) {
    mot.add("CityBus");
    mot.add("IntercityBus");
  }
  if (k[transit::KIND_TRAIN]) {
    mot.add("SuburbanRailway");
    mot.add("Train");
  }
  if (k[transit::KIND_TRAM]) mot.add("Tram");
  String json, body;
  serializeJson(req, json);
  int code = net::httpsPostJson(String(VVO) + "/dm", json, body, 64 * 1024);
  LOG.printf("[vvo] Abfahrten %s: HTTP %d, %u Bytes\n", c.fromId, code, (unsigned)body.length());
  if (code != 200) return false;
  JsonDocument filter;
  JsonObject fd = filter["Departures"][0].to<JsonObject>();
  for (const char *f : {"LineName", "Direction", "ScheduledTime", "RealTime", "State"}) fd[f] = true;
  fd["Platform"]["Name"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) return false;
  if (!doc["Departures"].is<JsonArrayConst>()) return false;
  out.nDeps = 0;
  bool multi = transit::multiLine(c);
  for (JsonObjectConst d : doc["Departures"].as<JsonArrayConst>()) {
    if (out.nDeps >= transit::MAX_DEPS) break;
    const char *line = d["LineName"] | "";
    if (!transit::matches(c, line, d["Direction"] | "", d["Platform"]["Name"] | "")) continue;
    int64_t sched, real;
    if (!transit::parseDate(d["ScheduledTime"] | "", sched)) continue;
    transit::Dep &o = out.deps[out.nDeps++];
    memset(&o, 0, sizeof o);
    o.sched = sched;
    if (transit::parseDate(d["RealTime"] | "", real) && real > sched) o.delay = (int16_t)((real - sched + 30) / 60);
    o.cancelled = !strcmp(d["State"] | "", "Cancelled");
    if (multi) snprintf(o.line, sizeof o.line, "%s", line);
  }
  // nach Abfahrtszeit sortieren (die Tafel ist nach Echtzeit sortiert)
  std::sort(out.deps, out.deps + out.nDeps, [](const transit::Dep &a, const transit::Dep &b) {
    return a.sched + a.delay * 60 < b.sched + b.delay * 60;
  });
  return true;
}

// ---------------------------------------------------------------- Fernsehprogramm (MagentaTV)
// Programmdaten der Magenta-TV-App (inoffiziell). Ablauf: als Gast anmelden („Authenticate“),
// Sitzungs-Cookies und CSRF-Token merken, dann je Sender „PlayBillList“. Eine Verbindung für alles.

namespace {
struct MgSession {
  NetworkClientSecure client;
  HTTPClient http;
  String cookies;  // "A=1; B=2"
  String csrf;
};
}  // namespace

static const char *MG = "https://api.prod.sngtv.magentatv.de/EPG/JSON/";

static void mgSetCookie(MgSession &s, const String &nameValue) {
  int eq = nameValue.indexOf('=');
  if (eq <= 0) return;
  String name = nameValue.substring(0, eq);
  // gleichnamigen Eintrag ersetzen
  String out;
  int p = 0;
  while (p < (int)s.cookies.length()) {
    int e = s.cookies.indexOf("; ", p);
    if (e < 0) e = s.cookies.length();
    String part = s.cookies.substring(p, e);
    if (!part.startsWith(name + "=")) out += (out.length() ? "; " : "") + part;
    p = e + 2;
  }
  out += (out.length() ? "; " : "") + nameValue;
  s.cookies = out;
  if (name == "CSRFSESSION") s.csrf = nameValue.substring(eq + 1);
}

static int mgPost(MgSession &s, const String &path, const String &json, String &body) {
  hw::wdtFeed();
  s.http.setReuse(true);
  s.http.setTimeout(12000);
  s.http.setConnectTimeout(8000);
  if (!s.http.begin(s.client, String(MG) + path)) return -100;
  s.http.setUserAgent(API_USER_AGENT);
  s.http.addHeader("Content-Type", "application/json");
  s.http.addHeader("Accept", "application/json");
  if (s.cookies.length()) s.http.addHeader("Cookie", s.cookies);
  if (s.csrf.length()) s.http.addHeader("X_CSRFToken", s.csrf);
  s.http.collectAllHeaders();
  int code = s.http.POST(json);
  if (code > 0) {
    for (int i = 0; i < s.http.headers(); i++) {
      if (!s.http.headerName(i).equalsIgnoreCase("Set-Cookie")) continue;
      String v = s.http.header(i);
      int semi = v.indexOf(';');
      mgSetCookie(s, semi > 0 ? v.substring(0, semi) : v);
    }
    body = s.http.getString();
  }
  s.http.end();
  return code;
}

static bool mgAuth(MgSession &s) {
  s.cookies = "";
  s.csrf = "";
  String body;
  int code = mgPost(s, "Authenticate?SID=firstup&T=PC_firefox_75",
                    "{\"terminalid\":\"00:00:00:00:00:00\",\"mac\":\"00:00:00:00:00:00\",\"terminaltype\":\"WEBTV\","
                    "\"utcEnable\":1,\"timezone\":\"Etc/GMT0\",\"userType\":3,\"terminalvendor\":\"Unknown\"}",
                    body);
  bool ok = code == 200 && body.indexOf("\"retcode\":\"0\"") >= 0 && s.csrf.length();
  LOG.printf("[tv] Anmeldung: HTTP %d, %s\n", code, ok ? "ok" : "fehlgeschlagen");
  return ok;
}

int tvLoad(const tv::Channel *ch, int n, int64_t from, int64_t to, tv::Item (*items)[tv::MAX_ITEMS], int *counts) {
  static MgSession s;  // groß (TLS), deshalb nicht auf dem Stack
  s.client.useBuiltinCACertBundle();
  for (int i = 0; i < n; i++) counts[i] = 0;
  if (!mgAuth(s)) {
    s.client.stop();
    return 0;
  }
  char a[16], b[16];
  tv::fmtRequestTime(from, a, sizeof a);
  tv::fmtRequestTime(to, b, sizeof b);
  JsonDocument filter;
  JsonObject fp = filter["playbilllist"][0].to<JsonObject>();
  for (const char *f : {"name", "starttime", "endtime", "genres"}) fp[f] = true;
  filter["retcode"] = true;
  int okCount = 0;
  bool reauth = false;
  for (int i = 0; i < n; i++) {
    String json = String("{\"count\":-1,\"isFillProgram\":1,\"offset\":0,\"properties\":[{\"include\":"
                         "\"endtime,genres,name,starttime\",\"name\":\"playbill\"}],\"type\":2,\"begintime\":\"") +
                  a + "\",\"channelid\":\"" + ch[i].id + "\",\"endtime\":\"" + b + "\"}";
    String body;
    int code = mgPost(s, "PlayBillList?SID=ottall&T=PC_firefox_75", json, body);
    JsonDocument doc;
    bool parsed = code == 200 && !deserializeJson(doc, body, DeserializationOption::Filter(filter));
    if (parsed && !doc["playbilllist"].is<JsonArrayConst>() && !reauth && (doc["retcode"] | "")[0] == '-') {
      // Sitzung abgelaufen: einmal neu anmelden und diesen Sender wiederholen
      reauth = true;
      if (mgAuth(s)) {
        i--;
        continue;
      }
      break;
    }
    if (!parsed) {
      LOG.printf("[tv] %s: HTTP %d\n", ch[i].name, code);
      continue;
    }
    int k = 0;
    for (JsonObjectConst p : doc["playbilllist"].as<JsonArrayConst>()) {
      if (k >= tv::MAX_ITEMS) break;
      tv::Item &it = items[i][k];
      if (!tv::parseTime(p["starttime"] | "", it.start) || !tv::parseTime(p["endtime"] | "", it.end)) continue;
      snprintf(it.title, sizeof it.title, "%s", p["name"] | "");
      tv::firstGenre(p["genres"] | "", it.genre, sizeof it.genre);
      k++;
    }
    counts[i] = k;
    okCount++;
  }
  s.client.stop();
  LOG.printf("[tv] Programm für %d von %d Sendern geladen\n", okCount, n);
  return okCount;
}

bool tvChannelList(String &out) {
  static MgSession s;
  s.client.useBuiltinCACertBundle();
  if (!mgAuth(s)) {
    s.client.stop();
    return false;
  }
  String body;
  int code = mgPost(s, "AllChannel?SID=first&T=PC_firefox_75",
                    "{\"properties\":[{\"name\":\"logicalChannel\",\"include\":\"/channellist/logicalChannel/contentId,"
                    "/channellist/logicalChannel/name,/channellist/logicalChannel/chanNo\"}],\"metaDataVer\":\"Channel/1.1\","
                    "\"channelNamespace\":\"2\",\"filterlist\":[{\"key\":\"IsHide\",\"value\":\"-1\"}],\"returnSatChannel\":0}",
                    body);
  s.client.stop();
  LOG.printf("[tv] Senderliste: HTTP %d, %u Bytes\n", code, (unsigned)body.length());
  if (code != 200) return false;
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  struct E {
    int no;
    const char *id, *name;
  };
  std::vector<E> list;
  for (JsonObjectConst c : doc["channellist"].as<JsonArrayConst>()) {
    int no = atoi(c["chanNo"] | "0");
    if (no <= 0 || no >= 900) continue;  // Test- und Sonderkanäle
    list.push_back({no, c["contentId"] | "", c["name"] | ""});
  }
  if (list.empty()) return false;
  std::sort(list.begin(), list.end(), [](const E &a, const E &b) { return a.no < b.no; });
  JsonDocument o;
  JsonArray a = o.to<JsonArray>();
  for (const E &e : list) {
    JsonObject x = a.add<JsonObject>();
    x["id"] = e.id;
    x["name"] = e.name;
    x["no"] = e.no;
  }
  out = "";
  serializeJson(o, out);
  return true;
}

// ---------------------------------------------------------------- Regenradar
static void *radarTinfl = nullptr;  // Dekompressor (ca. 11 KB) im PSRAM, nicht auf dem Stack
static bool radarInflate(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen) {
  return radar::tinflInflate(radarTinfl, in, inLen, out, outLen);
}

bool radarLoad(int64_t now, bool snow, radar::View &v, void (*stage)(uint8_t)) {
  // Puffer einmal im PSRAM anlegen (Antwort bis 600 KB, Rohdaten ca. 650 KB)
  static char *json = nullptr;
  static uint16_t *pool = nullptr;
  static uint8_t *tmp = nullptr;
  const size_t JSON_CAP = 600 * 1024;
  if (!json) json = (char *)ps_malloc(JSON_CAP);
  if (!pool) pool = (uint16_t *)ps_malloc(sizeof(uint16_t) * radar::MAX_FRAMES * radar::MAXC * radar::MAXC);
  if (!tmp) tmp = (uint8_t *)ps_malloc(radar::TMP_BYTES);
  if (!radarTinfl) radarTinfl = ps_malloc(radar::tinflMemSize());
  memset(&v, 0, sizeof v);
  v.error = true;
  if (!json || !pool || !tmp || !radarTinfl) {
    LOG.println("[radar] kein Speicher");
    snprintf(v.errorText, sizeof v.errorText, "kein Speicher");
    return false;
  }
  char from[40], to[40], url[320];
  radar::fmtIso(now - 20 * 60, from, sizeof from);
  radar::fmtIso(now + 2 * 3600 + 10 * 60, to, sizeof to);
  snprintf(url, sizeof url,
           "https://api.brightsky.dev/radar?lat=%.5f&lon=%.5f&distance=50000&format=compressed&date=%s&last_date=%s",
           radar::HOME_LAT, radar::HOME_LON, from, to);
  size_t len = 0;
  uint32_t t0 = millis();
  if (stage) stage(1);
  int code = net::httpsGetBuf(url, json, JSON_CAP, len);
  LOG.printf("[radar] HTTP %d, %u Bytes, %lu ms\n", code, (unsigned)len, (unsigned long)(millis() - t0));
  if (code != 200) {
    if (code == -101) snprintf(v.errorText, sizeof v.errorText, "Antwort zu groß");
    else if (code == -102) snprintf(v.errorText, sizeof v.errorText, "Verbindung abgebrochen (%u Bytes)", (unsigned)len);
    else if (code < 0) snprintf(v.errorText, sizeof v.errorText, "keine Verbindung zum Server (%d)", code);
    else snprintf(v.errorText, sizeof v.errorText, "Server antwortet mit HTTP %d", code);
    return false;
  }
  static radar::Raw raw;
  const char *err;
  if (stage) stage(2);
  hw::wdtFeed();
  if (!radar::parse(json, len, pool, tmp, radarInflate, raw, err)) {
    LOG.printf("[radar] Antwort unbrauchbar: %s\n", err);
    snprintf(v.errorText, sizeof v.errorText, "Antwort unbrauchbar: %s (%u Bytes)", err, (unsigned)len);
    return false;
  }
  if (stage) stage(3);
  hw::wdtFeed();
  bool ok = radar::build(v, raw.t, raw.measured, raw.data, raw.nFrames, raw.size, raw.hx, raw.hy, snow);
  LOG.printf("[radar] %d Bilder, %d Karten: %s\n", raw.nFrames, v.nMaps, v.summary);
  if (!ok || v.nMaps == 0) {
    v.error = true;
    snprintf(v.errorText, sizeof v.errorText, "keine Messung in den Daten (%d Bilder)", raw.nFrames);
    return false;
  }
  return true;
}

}  // namespace svc
