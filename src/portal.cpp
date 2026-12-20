#include "portal.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ArduinoOTA.h>

#include "app.h"
#include "config.h"
#include "hw.h"
#include "net.h"
#include "ota.h"
#include "portal_html.h"
#include "services.h"
#include "store.h"
#include "ui/calendar.h"
#include "ui/insights.h"
#include "ui/tv.h"
#include "version.h"

namespace portal {

static const uint32_t AP_TIMEOUT_MS = 10 * 60 * 1000;     // Hotspot: 10 min ohne Verbindung
static const uint32_t MAINT_TIMEOUT_MS = 15 * 60 * 1000;  // Wartungsmodus: 15 min
static const IPAddress AP_IP(192, 168, 4, 1);

static WebServer server(80);
static DNSServer dns;
static Mode mode;
static bool apOn = false;
static volatile uint32_t lastActivity = 0;
static String adminToken;

// ------------------------------------------------------------ Jobs (laufen in der Haupt-Task)

enum Job { JOB_NONE, JOB_APPLY, JOB_FINISH, JOB_OTA, JOB_RESTART, JOB_GIFT };
static volatile Job job = JOB_NONE;
static bool jobNeedGeo = false, jobNeedConnect = false, jobNeedTransit = false;
static String ovQuery[transit::MAX_CONN][2];  // Bus und Bahn: eingegebene Start-/Ziel-Haltestellen

// Kurzbeschreibung der gelernten Linien, z. B. "Bus 62 Richtung Johannstadt"
static String transitLines(const transit::Conn &c) {
  static const char *kindName[] = {"Bus", "Zug", "Straßenbahn"};
  String s;
  for (int i = 0; i < c.nPairs; i++) {
    const transit::Pair &p = c.pairs[i];
    bool dupLine = false;
    for (int j = 0; j < i; j++)
      if (!strcmp(c.pairs[j].line, p.line)) dupLine = true;
    if (dupLine) continue;
    if (s.length()) s += ", ";
    // S-Bahnen heißen schon "S1", "S2" …, sonst die Art davor ("Bus 65")
    if (p.kind < 3 && p.line[0] != 'S') s += String(kindName[p.kind]) + " ";
    s += String(p.line) + " Richtung " + p.dir;
  }
  return s;
}
static ota::Manifest manifest;

// Status für die Webseite; geschützt, weil Server- und Haupt-Task darauf zugreifen
static SemaphoreHandle_t lock;
static char stState[8] = "idle";
static char stMsg[200] = "";
static char stPlace[64] = "";
static char stDisplay[200] = "";

static void setStatus(const char *state, const String &msg, const String &place = "", const String &display = "") {
  xSemaphoreTake(lock, portMAX_DELAY);
  snprintf(stState, sizeof stState, "%s", state);
  snprintf(stMsg, sizeof stMsg, "%s", msg.c_str());
  snprintf(stPlace, sizeof stPlace, "%s", place.c_str());
  snprintf(stDisplay, sizeof stDisplay, "%s", display.c_str());
  xSemaphoreGive(lock);
  LOG.printf("[portal] %s: %s\n", state, msg.c_str());
}

static bool isBusy() {
  xSemaphoreTake(lock, portMAX_DELAY);
  bool b = strcmp(stState, "busy") == 0;
  xSemaphoreGive(lock);
  return b || job != JOB_NONE;
}

// ------------------------------------------------------------ HTTP-Helfer

static void touch() { lastActivity = millis(); }

static void sendJson(JsonDocument &d, int code = 200) {
  String out;
  serializeJson(d, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", out);
}

static void sendErr(const String &e) {
  JsonDocument d;
  d["ok"] = false;
  d["error"] = e;
  sendJson(d);
}

static void sendOk() {
  JsonDocument d;
  d["ok"] = true;
  sendJson(d);
}

static void handleRoot() {
  touch();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", PORTAL_HTML);
}

static void handleNotFound() {
  touch();
  if (apOn) {
    // Captive Portal: alle fremden Adressen auf die Einrichtungsseite umleiten
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  } else {
    server.send(404, "text/plain", "Nicht gefunden");
  }
}

static void handleConfig() {
  touch();
  JsonDocument d;
  d["version"] = FW_VERSION;
  d["mode"] = mode == MODE_GIFT ? "gift" : (mode == MODE_MAINT ? "maint" : "setup");
  d["ssid"] = cfg.wifiSsid;
  d["hasPass"] = cfg.wifiPass.length() > 0;
  d["hasKey"] = cfg.apiKey.length() > 0;
  d["location"] = cfg.location;
  d["place"] = cfg.place;
  d["geoOk"] = cfg.geoOk;
  d["radius"] = cfg.radiusKm;
  d["fuel"] = (int)cfg.fuel;
  d["fuelMask"] = cfg.fuelMask;
  d["interval"] = cfg.intervalMin;
  d["night"] = cfg.nightEnabled;
  d["nightFrom"] = cfg.nightFrom;
  d["nightTo"] = cfg.nightTo;
  d["hasAdmin"] = cfg.adminHash.length() > 0;
  d["repo"] = cfg.repo;
  d["cz"] = cfg.czEnabled;
  d["layout"] = cfg.layout;
  d["tank"] = cfg.tankLiters;
  d["fav"] = cfg.favId;
  d["favName"] = cfg.favName;
  d["tv"] = cfg.tvEnabled;
  d["rd"] = cfg.radarEnabled;
  {
    static tv::Channel ch[tv::MAX_CHANNELS];
    int n = tv::parseChannels(cfg.tvChannels.c_str(), ch, tv::MAX_CHANNELS);
    JsonArray a = d["tvc"].to<JsonArray>();
    for (int i = 0; i < n; i++) {
      JsonObject o = a.add<JsonObject>();
      o["id"] = ch[i].id;
      o["name"] = ch[i].name;
    }
  }
  d["ov"] = cfg.ovEnabled;
  d["ovi"] = cfg.ovInterval;
  d["ovb"] = cfg.ovBig;
  {
    static transit::Conn conns[transit::MAX_CONN];
    int nc = transit::parseConns(cfg.ovConn.c_str(), conns, transit::MAX_CONN);
    JsonArray a = d["ovConn"].to<JsonArray>();
    for (int c = 0; c < nc; c++) {
      JsonObject o = a.add<JsonObject>();
      o["from"] = conns[c].fromName;
      o["to"] = conns[c].toName;
      o["lines"] = transitLines(conns[c]);
    }
    d["ovStatus"] = store.ovError ? "Der letzte Abruf der Abfahrten ist fehlgeschlagen." : "";
  }
  {
    const OnoCache &o = store.ono;
    auto eur = [](float p) {
      String s = String(p, 3);
      s.replace(".", ",");
      return s + " €";
    };
    String st;
    if (o.status[0]) st = o.status;
    else if (o.fetched) {
      struct tm t;
      time_t f = (time_t)o.fetched;
      localtime_r(&f, &t);
      char when[24];
      snprintf(when, sizeof when, "%02d.%02d. %02d:%02d", t.tm_mday, t.tm_mon + 1, t.tm_hour, t.tm_min);
      st = String("Zuletzt ") + when + ": Natural 95 " + eur(o.natural95) + ", Diesel " + eur(o.diesel);
    } else st = "Noch nicht abgerufen";
    d["onoStatus"] = st;
  }
  sendJson(d);
}

static void handleScan() {
  touch();
  if (server.hasArg("refresh") && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
    WiFi.scanDelete();
    WiFi.scanNetworks(true);
  }
  int n = WiFi.scanComplete();
  JsonDocument d;
  if (n == WIFI_SCAN_FAILED) {
    WiFi.scanNetworks(true);
    d["scanning"] = true;
  } else if (n == WIFI_SCAN_RUNNING) {
    d["scanning"] = true;
  }
  JsonArray list = d["list"].to<JsonArray>();
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;
    for (JsonObject o : list)
      if (s == o["ssid"].as<const char *>()) dup = true;
    if (dup) continue;
    JsonObject o = list.add<JsonObject>();
    o["ssid"] = s;
    o["rssi"] = WiFi.RSSI(i);
  }
  sendJson(d);
}

static void handleSave() {
  touch();
  if (isBusy()) return sendErr("Bitte warten, das Display ist noch beschäftigt.");
  String ssid = server.arg("ssid");
  ssid.trim();
  String pass = server.arg("pass");
  if (!ssid.length()) return sendErr("Bitte ein WLAN auswählen.");
  bool wifiChanged = ssid != cfg.wifiSsid || pass.length();
  if (ssid != cfg.wifiSsid || pass.length()) {
    cfg.wifiPass = pass;  // leeres Passwort bei neuem WLAN = offenes WLAN
  }
  cfg.wifiSsid = ssid;
  jobNeedGeo = false;

  if (!server.hasArg("simple")) {
    String key = server.arg("key");
    key.trim();
    if (key.length()) {
      if (key.length() != 36) return sendErr("Der API-Key hat nicht das richtige Format (36 Zeichen).");
      cfg.apiKey = key;
    }
    String loc = server.arg("loc");
    loc.trim();
    if (!loc.length()) return sendErr("Bitte Postleitzahl oder Adresse eintragen.");
    if (loc != cfg.location || !cfg.geoOk) {
      cfg.location = loc;
      cfg.geoOk = false;
      jobNeedGeo = true;
    }
    int rad = server.arg("rad").toInt();
    if (rad < 1 || rad > 25) return sendErr("Der Umkreis muss zwischen 1 und 25 km liegen.");
    cfg.radiusKm = rad;
    int mask = server.arg("fmask").toInt() & 0x07;
    if (!mask) return sendErr("Bitte mindestens eine Spritsorte auswählen.");
    cfg.fuelMask = mask;
    cfg.fuel = firstFuel();  // Super E5 zuerst, sofern ausgewählt
    int intv = server.arg("intv").toInt();
    cfg.intervalMin = (intv == 15 || intv == 60) ? intv : 30;
    cfg.nightEnabled = server.arg("night") == "1";
    cfg.czEnabled = server.arg("cz") == "1";
    cfg.layout = server.arg("lay") == "1" ? 1 : 0;
    int tank = server.arg("tank").toInt();
    if (tank < 0 || tank > 150) return sendErr("Der Tankinhalt muss zwischen 0 und 150 Litern liegen.");
    cfg.tankLiters = tank;
    cfg.favId = server.arg("fav");
    cfg.favName = cfg.favId.length() ? server.arg("favn") : String();
    int nf = server.arg("nfrom").toInt(), nt = server.arg("nto").toInt();
    if (nf >= 0 && nf < 1440) cfg.nightFrom = nf;
    if (nt >= 0 && nt < 1440) cfg.nightTo = nt;
    String repo = server.arg("repo");
    repo.trim();
    if (repo.length() && repo.indexOf('/') <= 0) return sendErr("GitHub-Repo bitte als benutzer/repo angeben.");
    cfg.repo = repo;
    // Fernsehprogramm: Sender als "id|Name" je Zeile, Reihenfolge wie im Portal
    cfg.tvEnabled = server.arg("tv") == "1";
    if (server.hasArg("tvc")) {
      String in = server.arg("tvc"), out;
      int n = 0, p = 0;
      while (p < (int)in.length() && n < tv::MAX_CHANNELS) {
        int e = in.indexOf('\n', p);
        if (e < 0) e = in.length();
        String line = in.substring(p, e);
        p = e + 1;
        int bar = line.indexOf('|');
        if (bar <= 0) continue;
        String id = line.substring(0, bar), name = line.substring(bar + 1);
        bool digits = id.length() < 12;
        for (size_t i = 0; i < id.length(); i++)
          if (!isdigit((unsigned char)id[i])) digits = false;
        name.replace("|", " ");
        name.replace("\r", "");
        name.trim();
        if (!digits || !name.length()) continue;
        if (name.length() > 30) name = name.substring(0, 30);
        out += id + "|" + name + "\n";
        n++;
      }
      cfg.tvChannels = out;
    }
    if (!cfg.tvEnabled && cfg.page && cfg.page <= 2) cfg.page = 0;
    // Regenradar (fester Standort)
    cfg.radarEnabled = server.arg("rd") == "1";
    if (!cfg.radarEnabled && cfg.page == PAGE_RADAR) cfg.page = 0;

    // Bus und Bahn
    cfg.ovEnabled = server.arg("ov") == "1";
    int ovi = server.arg("ovi").toInt();
    cfg.ovInterval = (ovi == 5 || ovi == 15 || ovi == 20 || ovi == 30) ? ovi : 10;
    cfg.ovBig = server.arg("ovb") == "1";
    {
      static transit::Conn conns[transit::MAX_CONN];
      int nc = transit::parseConns(cfg.ovConn.c_str(), conns, transit::MAX_CONN);
      int filled = 0;
      jobNeedTransit = false;
      for (int c = 0; c < transit::MAX_CONN; c++) {
        String f = server.arg("ov" + String(c + 1) + "f"), t = server.arg("ov" + String(c + 1) + "t");
        f.trim();
        t.trim();
        if (f.length() != 0 && t.length() == 0) return sendErr("Bus & Bahn: Bitte zu „" + f + "“ auch ein Ziel eintragen.");
        if (t.length() != 0 && f.length() == 0) return sendErr("Bus & Bahn: Bitte zu „" + t + "“ auch einen Start eintragen.");
        ovQuery[c][0] = f;
        ovQuery[c][1] = t;
        if (f.length()) filled++;
        // neu suchen, wenn sich etwas geändert hat oder noch keine Linie gelernt ist
        bool same = c < nc && f.equalsIgnoreCase(conns[c].fromName) && t.equalsIgnoreCase(conns[c].toName) &&
                    conns[c].nPairs > 0;
        if (!same && (f.length() || c < nc)) jobNeedTransit = true;
      }
      if (cfg.ovEnabled && !filled) return sendErr("Bus & Bahn: Bitte mindestens eine Verbindung eintragen.");
    }
    String adm = server.arg("adm");
    if (!cfg.adminHash.length() && adm.length()) {
      if (adm.length() < 6) return sendErr("Das Admin-Passwort braucht mindestens 6 Zeichen.");
      setAdminPassword(adm);
    }
  }
  configSave();
  jobNeedConnect = mode != MODE_MAINT || wifiChanged || WiFi.status() != WL_CONNECTED;
  setStatus("busy", "Gespeichert. Verbinde mit „" + ssid + "“ …");
  job = JOB_APPLY;
  sendOk();
}

// Stationen im Umkreis aus der letzten Preisabfrage (für die Lieblingstankstelle)
// Alle Sender von MagentaTV für die Auswahl im Portal (braucht das Heim-WLAN)
static void handleTvChannels() {
  touch();
  static String cache;
  if (!cache.length()) {
    if (WiFi.status() != WL_CONNECTED) return sendErr("Die Senderliste gibt es erst, wenn das Display mit dem WLAN verbunden ist.");
    if (!svc::tvChannelList(cache)) {
      cache = "";
      return sendErr("Die Senderliste konnte nicht geladen werden.");
    }
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", cache);
}

static void handleStations() {
  touch();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", app::stationList());
}

// Eigene Termine: Ninos Geburtstag ist fest eingebaut und steht nicht in der Liste
static void handleEventsGet() {
  touch();
  JsonDocument d;
  JsonArray a = d["events"].to<JsonArray>();
  static insights::Event ev[insights::MAX_EVENTS];
  int n = insights::parseEvents(cfg.events.c_str(), ev, insights::MAX_EVENTS);
  for (int i = 0; i < n; i++) {
    JsonObject o = a.add<JsonObject>();
    char date[24];
    snprintf(date, sizeof date, "%04u-%02u-%02u", ev[i].year, ev[i].month, ev[i].day);
    o["date"] = date;
    o["yearly"] = ev[i].yearly;
    o["name"] = ev[i].name;
  }
  d["max"] = insights::MAX_EVENTS;
  sendJson(d);
}

// Schichtplan: regelmäßige Schichten + einzelne Tage (Schicht oder frei)
static void handleShiftsGet() {
  touch();
  JsonDocument d;
  JsonArray r = d["rules"].to<JsonArray>();
  JsonArray a = d["dates"].to<JsonArray>();
  static insights::ShiftPlan plan;
  insights::parseShifts(cfg.shifts.c_str(), plan);
  for (int i = 0; i < plan.nRules; i++) {
    JsonObject o = r.add<JsonObject>();
    o["mask"] = plan.rules[i].mask;
    o["start"] = plan.rules[i].start;
    o["end"] = plan.rules[i].end;
  }
  for (int i = 0; i < plan.nDates; i++) {
    JsonObject o = a.add<JsonObject>();
    int y, m, dd;
    cal::civilFromDays(plan.dates[i].day, y, m, dd);
    char date[24];
    snprintf(date, sizeof date, "%04d-%02d-%02d", y, m, dd);
    o["date"] = date;
    o["start"] = plan.dates[i].start;
    o["end"] = plan.dates[i].end;
    o["off"] = plan.dates[i].off;
  }
  sendJson(d);
}

static void handleShiftsSave() {
  touch();
  JsonDocument in;
  if (deserializeJson(in, server.arg("shifts")) || !in.is<JsonObject>()) return sendErr("Ungültige Daten.");
  JsonArrayConst rules = in["rules"], dates = in["dates"];
  if (rules.size() > (size_t)insights::MAX_SHIFT_RULES)
    return sendErr("Höchstens " + String(insights::MAX_SHIFT_RULES) + " regelmäßige Schichten.");
  if (dates.size() > (size_t)insights::MAX_SHIFT_DATES)
    return sendErr("Höchstens " + String(insights::MAX_SHIFT_DATES) + " einzelne Tage.");
  String out;
  for (JsonObjectConst o : rules) {
    int mask = o["mask"] | 0, st = o["start"] | -1, en = o["end"] | -1;
    if (mask < 1 || mask > 127) return sendErr("Bitte mindestens einen Tag wählen.");
    if (st < 0 || st >= 1440 || en < 0 || en >= 1440 || st == en) return sendErr("Ungültige Uhrzeit.");
    out += "W|" + String(mask) + "|" + String(st) + "|" + String(en) + "\n";
  }
  for (JsonObjectConst o : dates) {
    String date = o["date"] | "";
    bool off = o["off"] | false;
    int st = o["start"] | 0, en = o["end"] | 0;
    if (date.length() != 10 || date[4] != '-' || date[7] != '-') return sendErr("Ungültiges Datum.");
    int m = date.substring(5, 7).toInt(), dd = date.substring(8, 10).toInt();
    if (m < 1 || m > 12 || dd < 1 || dd > 31) return sendErr("Ungültiges Datum.");
    if (!off && (st < 0 || st >= 1440 || en < 0 || en >= 1440 || st == en)) return sendErr("Ungültige Uhrzeit.");
    out += "D|" + date + "|" + String(off ? 0 : st) + "|" + String(off ? 0 : en) + "|" + (off ? "1" : "0") + "\n";
  }
  cfg.shifts = out;
  configSave();
  sendOk();
}

static void handleEventsSave() {
  touch();
  JsonDocument in;
  if (deserializeJson(in, server.arg("events")) || !in.is<JsonArray>()) return sendErr("Ungültige Daten.");
  String out;
  int n = 0;
  for (JsonObjectConst o : in.as<JsonArrayConst>()) {
    if (n >= insights::MAX_EVENTS) return sendErr("Höchstens " + String(insights::MAX_EVENTS) + " Termine.");
    String date = o["date"] | "", name = o["name"] | "";
    name.replace("|", "/");
    name.replace("\n", " ");
    name.replace("\r", " ");
    name.trim();
    if (!name.length()) return sendErr("Bitte jedem Termin einen Namen geben.");
    if (name.length() > 38) return sendErr("Der Name „" + name + "“ ist zu lang, bitte etwas kürzer.");
    if (date.length() != 10 || date[4] != '-' || date[7] != '-') return sendErr("Bitte ein Datum für „" + name + "“ wählen.");
    int m = date.substring(5, 7).toInt(), dd = date.substring(8, 10).toInt();
    if (m < 1 || m > 12 || dd < 1 || dd > 31) return sendErr("Ungültiges Datum bei „" + name + "“.");
    out += date + "|" + ((o["yearly"] | true) ? "1" : "0") + "|" + name + "\n";
    n++;
  }
  cfg.events = out;
  configSave();
  sendOk();
}

static void handleStatus() {
  touch();
  JsonDocument d;
  xSemaphoreTake(lock, portMAX_DELAY);
  d["state"] = stState;
  d["message"] = stMsg;
  d["place"] = stPlace;
  d["display"] = stDisplay;
  xSemaphoreGive(lock);
  sendJson(d);
}

static void handleFinish() {
  touch();
  if (isBusy()) return sendErr("Bitte warten.");
  if (!cfg.isConfigured()) return sendErr("Bitte zuerst alle Einstellungen speichern.");
  job = JOB_FINISH;
  sendOk();
}

static void handleOtaCheck() {
  touch();
  if (isBusy()) return sendErr("Bitte warten.");
  if (WiFi.status() != WL_CONNECTED)
    return sendErr("Keine Internetverbindung. Bitte zuerst das Heim-WLAN einrichten oder die Datei hochladen.");
  manifest = ota::Manifest();
  ota::checkManifest(cfg.effectiveRepo(), manifest);
  if (!manifest.ok) return sendErr(manifest.error);
  JsonDocument d;
  d["ok"] = true;
  d["version"] = manifest.version;
  d["notes"] = manifest.notes;
  d["newer"] = ota::compareVersions(manifest.version, FW_VERSION) > 0;
  sendJson(d);
}

static void handleOtaInstall() {
  touch();
  if (isBusy()) return sendErr("Bitte warten.");
  if (!manifest.ok) return sendErr("Bitte zuerst nach Updates suchen.");
  String why;
  if (!ota::powerOk(why)) return sendErr(why);
  ota::progress = 0;
  snprintf(ota::status, sizeof ota::status, "Starte …");
  job = JOB_OTA;
  sendOk();
}

static volatile bool otaDone = false, otaFailed = false;

static void handleOtaProgress() {
  touch();
  JsonDocument d;
  d["progress"] = (int)ota::progress;
  d["status"] = (const char *)ota::status;
  d["done"] = (bool)otaDone;
  d["failed"] = (bool)otaFailed;
  sendJson(d);
}

// Upload einer firmware.bin
static String uploadError;
static size_t uploadBytes = 0;

static void handleUploadData() {
  HTTPUpload &up = server.upload();
  touch();
  if (up.status == UPLOAD_FILE_START) {
    uploadError = "";
    uploadBytes = 0;
    String why;
    if (isBusy()) uploadError = "Bitte warten, das Display ist beschäftigt.";
    else if (!ota::powerOk(why)) uploadError = why;
    else {
      size_t size = server.hasArg("size") ? (size_t)server.arg("size").toInt() : UPDATE_SIZE_UNKNOWN;
      if (!Update.begin(size ? size : UPDATE_SIZE_UNKNOWN))
        uploadError = "Die Datei ist zu groß für den Update-Speicher.";
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (uploadError.length()) return;
    if (uploadBytes == 0) {
      // ESP-Image-Header: Magic 0xE9, Chip-ID an Offset 12 (ESP32-S3 = 9)
      if (up.currentSize < 16 || up.buf[0] != 0xE9) {
        uploadError = "Das ist keine gültige Firmware-Datei.";
        Update.abort();
        return;
      }
      uint16_t chip = up.buf[12] | (up.buf[13] << 8);
      if (chip != 9) {
        uploadError = "Die Firmware ist nicht für dieses Gerät (ESP32-S3).";
        Update.abort();
        return;
      }
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      uploadError = String("Schreibfehler: ") + Update.errorString();
      Update.abort();
      return;
    }
    uploadBytes += up.currentSize;
  } else if (up.status == UPLOAD_FILE_END) {
    if (uploadError.length()) return;
    if (!Update.end(true)) uploadError = String("Installation fehlgeschlagen: ") + Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    uploadError = "Hochladen abgebrochen.";
  }
}

static void handleUploadDone() {
  touch();
  if (uploadError.length() || uploadBytes == 0) return sendErr(uploadError.length() ? uploadError : "Keine Datei empfangen.");
  sendOk();
  job = JOB_RESTART;
}

static uint32_t loginFails = 0, loginBlockedUntil = 0;

static void handleLogin() {
  touch();
  if (millis() < loginBlockedUntil) return sendErr("Zu viele Fehlversuche. Bitte 5 Minuten warten.");
  if (!checkAdminPassword(server.arg("pw"))) {
    delay(800);
    if (++loginFails >= 5) {
      loginBlockedUntil = millis() + 5 * 60 * 1000;
      loginFails = 0;
    }
    return sendErr("Falsches Passwort.");
  }
  loginFails = 0;
  char tok[33];
  for (int i = 0; i < 32; i++) tok[i] = "0123456789abcdef"[esp_random() & 15];
  tok[32] = 0;
  adminToken = tok;
  JsonDocument d;
  d["ok"] = true;
  d["token"] = adminToken;
  d["g1"] = cfg.giftLine1;
  d["g2"] = cfg.giftLine2;
  d["apSsid"] = cfg.apSsid;
  d["apPass"] = cfg.apPass;
  sendJson(d);
}

static bool tokenOk() { return adminToken.length() && server.arg("token") == adminToken; }

static String saveGiftTexts() {
  String g1 = server.arg("g1"), g2 = server.arg("g2"), ap = server.arg("apssid"), pw = server.arg("appass");
  g1.trim();
  g2.trim();
  ap.trim();
  if (!ap.length() || ap.length() > 32) return "Der WLAN-Name muss 1 bis 32 Zeichen haben.";
  if (pw.length() < 8 || pw.length() > 63) return "Das WLAN-Passwort braucht 8 bis 63 Zeichen (WPA2).";
  cfg.giftLine1 = g1.length() ? g1 : DEFAULT_GIFT_LINE1;
  cfg.giftLine2 = g2.length() ? g2 : DEFAULT_GIFT_LINE2;
  cfg.apSsid = ap;
  cfg.apPass = pw;
  configSave();
  return "";
}

static void handleGiftTexts() {
  touch();
  if (!tokenOk()) return sendErr("Bitte zuerst entsperren.");
  String e = saveGiftTexts();
  if (e.length()) return sendErr(e);
  sendOk();
}

static void handleGiftActivate() {
  touch();
  if (!tokenOk()) return sendErr("Bitte zuerst entsperren.");
  if (isBusy()) return sendErr("Bitte warten.");
  String w = server.arg("word");
  w.trim();
  if (w != "GESCHENK") return sendErr("Bitte das Wort GESCHENK in Großbuchstaben eintippen.");
  if (server.arg("chk") != "1") return sendErr("Bitte das Kästchen anhaken.");
  if (!cfg.geoOk) return sendErr("Bitte zuerst den Ort einrichten und speichern.");
  String e = saveGiftTexts();
  if (e.length()) return sendErr(e);
  setStatus("busy", "Warte auf die grüne Taste …");
  job = JOB_GIFT;
  sendOk();
}

// ------------------------------------------------------------ Server-Task

static void serverTask(void *) {
  for (;;) {
    if (apOn) dns.processNextRequest();
    server.handleClient();
    if (mode == MODE_MAINT) ArduinoOTA.handle();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

static void startServer() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/config", HTTP_GET, handleConfig);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/save", HTTP_POST, handleSave);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/stations", HTTP_GET, handleStations);
  server.on("/api/tvchannels", HTTP_GET, handleTvChannels);
  server.on("/api/events", HTTP_GET, handleEventsGet);
  server.on("/api/events", HTTP_POST, handleEventsSave);
  server.on("/api/shifts", HTTP_GET, handleShiftsGet);
  server.on("/api/shifts", HTTP_POST, handleShiftsSave);
  server.on("/api/finish", HTTP_POST, handleFinish);
  server.on("/api/ota/check", HTTP_POST, handleOtaCheck);
  server.on("/api/ota/install", HTTP_POST, handleOtaInstall);
  server.on("/api/ota/progress", HTTP_GET, handleOtaProgress);
  server.on("/api/ota/upload", HTTP_POST, handleUploadDone, handleUploadData);
  server.on("/api/admin/login", HTTP_POST, handleLogin);
  server.on("/api/gift/texts", HTTP_POST, handleGiftTexts);
  server.on("/api/gift/activate", HTTP_POST, handleGiftActivate);
  server.onNotFound(handleNotFound);
  server.begin();
  xTaskCreatePinnedToCore(serverTask, "portal", 8192, nullptr, 2, nullptr, 0);
}

static void startAp() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_IP, AP_IP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(cfg.apSsid.c_str(), cfg.apPass.c_str());
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", AP_IP);
  apOn = true;
  WiFi.scanNetworks(true);
  LOG.printf("[portal] Hotspot „%s“ aktiv\n", cfg.apSsid.c_str());
}

// ------------------------------------------------------------ Jobs

static void doApply() {
  if (jobNeedConnect) {
    setStatus("busy", "Verbinde mit „" + cfg.wifiSsid + "“ …");
    if (!net::connect(cfg.wifiSsid, cfg.wifiPass, 20000, apOn)) {
      setStatus("fail", "Verbindung zu „" + cfg.wifiSsid +
                            "“ fehlgeschlagen. Passwort falsch? Bitte noch einmal versuchen.");
      return;
    }
  }
  net::syncTime(true);
  if (cfg.deviceOffset < 0) {
    cfg.deviceOffset = esp_random() % 60;
    configSave();
  }
  svc::GeoResult geo;
  if (jobNeedGeo || !cfg.geoOk) {
    setStatus("busy", "Suche den Ort „" + cfg.location + "“ …");
    svc::geocode(cfg.location, geo);
    if (!geo.ok) {
      setStatus("fail", geo.error);
      return;
    }
    cfg.lat = geo.lat;
    cfg.lon = geo.lon;
    cfg.place = geo.place;
    cfg.geoOk = true;
    configSave();
  }
  String msg;
  if (cfg.apiKey.length()) {
    setStatus("busy", "Prüfe den API-Key und lade Preise …");
    static svc::PriceResult r;
    r = svc::PriceResult();
    time_t now = time(nullptr);
    store.lastAttempt = now;
    svc::fetchPrices(cfg.lat, cfg.lon, cfg.radiusKm, cfg.apiKey, cfg.favId, r);
    if (r.err == ERR_KEY) {
      setStatus("fail", "Der Tankerkönig-API-Key wurde abgelehnt. Bitte prüfen (oder das Feld leer lassen).");
      storeSave();
      return;
    }
    if (r.err != ERR_NONE) {
      setStatus("fail", "Preise konnten nicht geladen werden: " + r.message);
      storeSave();
      return;
    }
    // Ergebnis übernehmen, damit der erste Zyklus nicht sofort erneut abfragt
    app::applyPrices(r, now);
    store.lastError = ERR_NONE;
    store.errorMsg[0] = 0;
    storeSave();
    msg = "Verbunden mit „" + cfg.wifiSsid + "“. " + String(r.stats[cfg.fuel].nOpen) +
          " geöffnete Tankstellen im Umkreis gefunden.";
  } else {
    msg = "Verbunden mit „" + cfg.wifiSsid +
          "“. Ohne Tankerkönig-API-Key werden keine Preise angezeigt. Er lässt sich jederzeit nachtragen.";
  }
  if (cfg.czEnabled) {
    setStatus("busy", "Lade Vergleichspreis aus Tschechien …");
    app::maybeFetchOno(time(nullptr), true);
    storeSave();
  }
  if (jobNeedTransit) {
    // Haltestellen suchen und die direkten Linien lernen
    jobNeedTransit = false;
    static transit::Conn conns[transit::MAX_CONN];
    static char buf[1400];
    buf[0] = 0;
    String info;
    for (int c = 0; c < transit::MAX_CONN; c++) {
      if (!ovQuery[c][0].length()) continue;
      setStatus("busy", "Suche die Haltestellen „" + ovQuery[c][0] + "“ und „" + ovQuery[c][1] + "“ …");
      transit::Conn &cn = conns[c];
      memset(&cn, 0, sizeof cn);
      svc::StopResult a, b;
      svc::vvoFindStop(ovQuery[c][0], a);
      if (a.ok) svc::vvoFindStop(ovQuery[c][1], b);
      if (!a.ok || !b.ok) {
        setStatus("fail", "Bus & Bahn: " + (a.ok ? b.error : a.error) + " Bitte den Namen prüfen.");
        return;
      }
      strlcpy(cn.fromId, a.id.c_str(), sizeof cn.fromId);
      strlcpy(cn.fromName, a.name.c_str(), sizeof cn.fromName);
      strlcpy(cn.toId, b.id.c_str(), sizeof cn.toId);
      strlcpy(cn.toName, b.name.c_str(), sizeof cn.toName);
      transit::sanitize(cn.fromName);
      transit::sanitize(cn.toName);
      setStatus("busy", "Suche direkte Verbindungen von „" + a.name + "“ nach „" + b.name + "“ …");
      String err;
      if (!svc::vvoLearn(cn, err)) {
        setStatus("fail", "Bus & Bahn: " + err);
        return;
      }
      transit::appendConn(cn, buf, sizeof buf);
      info += " " + String(cn.fromName) + " → " + cn.toName + ": " + transitLines(cn) + ".";
    }
    cfg.ovConn = buf;
    configSave();
    memset(store.ov, 0, sizeof store.ov);
    store.ovLearnedAt = time(nullptr);
    store.ovError = false;
    storeSave();
    if (info.length()) msg += " Bus & Bahn:" + info;
  }
  String display = geo.ok ? geo.display : "";
  if (mode == MODE_GIFT) {
    cfg.giftMode = false;
    configSave();
    setStatus("done", "Verbunden! Das Display aktualisiert sich jetzt, das dauert ca. 30 Sekunden. "
                      "Das Handy kann sich wieder mit dem eigenen WLAN verbinden.");
    delay(4000);  // Webseite noch die Antwort abholen lassen
    server.stop();
    dns.stop();
    WiFi.softAPdisconnect(true);
    apOn = false;
    app::drawMessage("Verbunden!", "Die ersten Preise werden geladen …", "");
    app::runCycle(true);
  }
  setStatus("ok", msg, cfg.place, display);
}

static void doGiftConfirm() {
  app::drawGiftConfirm();
  uint32_t t0 = millis();
  bool pressed = false;
  while (millis() - t0 < 30000) {
    hw::led(((millis() - t0) / 250) % 2 == 0);
    if (hw::key0Pressed()) {
      delay(30);
      if (hw::key0Pressed()) {
        pressed = true;
        break;
      }
    }
    delay(10);
  }
  hw::led(false);
  if (!pressed) {
    setStatus("fail", "Abgebrochen – die grüne Taste wurde nicht gedrückt. Es wurde nichts gelöscht.");
    if (mode == MODE_MAINT) app::drawMaintenanceScreen(WiFi.localIP().toString(), 15);
    else app::drawSetupScreen("Einrichtung", "Geschenkmodus abgebrochen.");
    return;
  }
  setStatus("done", "Geschenkmodus aktiviert. Das Display zeigt jetzt den Weihnachtsbildschirm und schläft.");
  delay(3000);
  server.stop();
  dns.stop();
  app::activateGiftMode();
}

[[noreturn]] static void leave() {
  server.stop();
  dns.stop();
  if (apOn) WiFi.softAPdisconnect(true);
  apOn = false;
  bool online = WiFi.status() == WL_CONNECTED;
  app::runCycle(online);
}

void run(Mode m, const char *reason) {
  lock = xSemaphoreCreateMutex();
  mode = m;
  net::setTimezone();

  if (mode == MODE_MAINT) {
    if (!net::connect(cfg.wifiSsid, cfg.wifiPass, 15000, false)) {
      LOG.println("[portal] Heim-WLAN nicht erreichbar, starte Hotspot");
      mode = MODE_SETUP;
      reason = "Das Heim-WLAN ist nicht erreichbar. Bitte WLAN-Daten prüfen.";
    }
  }
  if (mode == MODE_MAINT) {
    net::syncTime(true);
    MDNS.begin(MDNS_NAME);
    MDNS.addService("http", "tcp", 80);
    // Update per PlatformIO im Heim-WLAN (ohne Passwort, nur im Wartungsmodus)
    ArduinoOTA.setHostname(MDNS_NAME);
    ArduinoOTA.setMdnsEnabled(false);
    ArduinoOTA.begin();
  } else {
    startAp();
  }
  WiFi.setSleep(false);  // volle WLAN-Leistung für Webseite und Downloads
  startServer();
  touch();

  // Bildschirm erst nach dem Start von Hotspot/Server zeichnen (dauert ~30 s)
  if (mode == MODE_MAINT) {
    app::drawMaintenanceScreen(WiFi.localIP().toString(), MAINT_TIMEOUT_MS / 60000);
  } else if (mode == MODE_GIFT) {
    static char r[96];
    snprintf(r, sizeof r, "QR-Code scannen oder WLAN „%s“ wählen.", cfg.apSsid.c_str());
    app::drawSetupScreen("Einrichtungs-WLAN ist an", r, true);
  } else {
    app::drawSetupScreen("Einrichtung", reason ? reason : "");
  }
  touch();

  for (;;) {
    Job j = job;
    if (j != JOB_NONE) {
      touch();
      switch (j) {
        case JOB_APPLY: doApply(); break;
        case JOB_FINISH: leave();
        case JOB_OTA: {
          otaDone = false;
          otaFailed = false;
          ota::idleHook = touch;  // Wartungsmodus bleibt während des Downloads aktiv
          bool ok = ota::installFromUrl(manifest.url, manifest.sha256);
          ota::idleHook = nullptr;
          touch();  // nach einem Fehler wieder volle Zeit für einen neuen Versuch
          if (ok) {
            otaDone = true;
            delay(3000);
            ESP.restart();
          }
          otaFailed = true;
          break;
        }
        case JOB_RESTART:
          delay(1500);
          ESP.restart();
          break;
        case JOB_GIFT: doGiftConfirm(); break;
        default: break;
      }
      job = JOB_NONE;
    }

    uint32_t idle = millis() - lastActivity;
    if (apOn && WiFi.softAPgetStationNum() > 0) {
      // Handy ist mit dem Hotspot verbunden
      if (idle > 60000) touch();
    }
    uint32_t limit = mode == MODE_MAINT ? MAINT_TIMEOUT_MS : AP_TIMEOUT_MS;
    if (idle > limit) {
      LOG.println("[portal] Zeit abgelaufen");
      server.stop();
      dns.stop();
      if (mode == MODE_GIFT) {
        WiFi.mode(WIFI_OFF);
        app::showGiftAndSleep();
      }
      if (cfg.isConfigured()) leave();
      WiFi.mode(WIFI_OFF);
      hw::deepSleep(0, hw::WAKE_KEY0);
    }
    delay(20);
  }
}

}  // namespace portal
