#include "config.h"

#include <Preferences.h>
#include <SHA2Builder.h>

#include "version.h"

Settings cfg;

static Preferences prefs;

String Settings::effectiveRepo() const { return repo.length() ? repo : String(GITHUB_REPO_DEFAULT); }

void configLoad() {
  prefs.begin("cfg", true);
  cfg.wifiSsid = prefs.getString("ssid", "");
  cfg.wifiPass = prefs.getString("pass", "");
  cfg.apiKey = prefs.getString("key", "");
  cfg.location = prefs.getString("loc", "");
  cfg.lat = prefs.getFloat("lat", 0);
  cfg.lon = prefs.getFloat("lon", 0);
  cfg.place = prefs.getString("place", "");
  cfg.geoOk = prefs.getBool("geo", false);
  cfg.radiusKm = prefs.getUChar("rad", 5);
  cfg.fuel = (Fuel)prefs.getUChar("fuel", FUEL_E5);
  cfg.fuelMask = prefs.getUChar("fmask", 0x07);
  cfg.intervalMin = prefs.getUShort("intv", 30);
  cfg.nightEnabled = prefs.getBool("night", true);
  cfg.nightFrom = prefs.getUShort("nfrom", 22 * 60);
  cfg.nightTo = prefs.getUShort("nto", 6 * 60);
  cfg.adminHash = prefs.getString("ahash", "");
  cfg.adminSalt = prefs.getString("asalt", "");
  cfg.giftMode = prefs.getBool("gift", false);
  cfg.giftLine1 = prefs.getString("g1", DEFAULT_GIFT_LINE1);
  cfg.giftLine2 = prefs.getString("g2", DEFAULT_GIFT_LINE2);
  cfg.apSsid = prefs.getString("apssid", DEFAULT_AP_SSID);
  cfg.apPass = prefs.getString("appass", DEFAULT_AP_PASS);
  cfg.repo = prefs.getString("repo", "");
  cfg.czEnabled = prefs.getBool("cz", true);
  cfg.layout = prefs.getUChar("lay", 0) == 1 ? 1 : 0;
  cfg.tankLiters = prefs.getUChar("tank", 50);
  cfg.favId = prefs.getString("fav", "");
  cfg.favName = prefs.getString("favn", "");
  cfg.events = prefs.getString("ev", "");
  cfg.shifts = prefs.getString("sh", "");
  cfg.ovEnabled = prefs.getBool("ov", false);
  cfg.ovInterval = prefs.getUChar("ovi", 10);
  cfg.ovConn = prefs.getString("ovc", "");
  cfg.deviceOffset = prefs.getShort("doff", -1);
  cfg.lastVersion = prefs.getString("lastver", "");
  prefs.end();
  if ((cfg.fuelMask & 0x07) == 0) cfg.fuelMask = 0x07;
  if (cfg.fuel > FUEL_DIESEL || !(cfg.fuelMask & (1 << cfg.fuel))) cfg.fuel = firstFuel();
  if (cfg.radiusKm < 1 || cfg.radiusKm > 25) cfg.radiusKm = 5;
  if (cfg.intervalMin < 15) cfg.intervalMin = 30;
  if (cfg.ovInterval < 5 || cfg.ovInterval > 60) cfg.ovInterval = 10;
  if (cfg.apPass.length() < 8) cfg.apPass = DEFAULT_AP_PASS;
  if (!cfg.apSsid.length()) cfg.apSsid = DEFAULT_AP_SSID;
}

void configSave() {
  prefs.begin("cfg", false);
  prefs.putString("ssid", cfg.wifiSsid);
  prefs.putString("pass", cfg.wifiPass);
  prefs.putString("key", cfg.apiKey);
  prefs.putString("loc", cfg.location);
  prefs.putFloat("lat", cfg.lat);
  prefs.putFloat("lon", cfg.lon);
  prefs.putString("place", cfg.place);
  prefs.putBool("geo", cfg.geoOk);
  prefs.putUChar("rad", cfg.radiusKm);
  prefs.putUChar("fuel", (uint8_t)cfg.fuel);
  prefs.putUChar("fmask", cfg.fuelMask);
  prefs.putUShort("intv", cfg.intervalMin);
  prefs.putBool("night", cfg.nightEnabled);
  prefs.putUShort("nfrom", cfg.nightFrom);
  prefs.putUShort("nto", cfg.nightTo);
  prefs.putString("ahash", cfg.adminHash);
  prefs.putString("asalt", cfg.adminSalt);
  prefs.putBool("gift", cfg.giftMode);
  prefs.putString("g1", cfg.giftLine1);
  prefs.putString("g2", cfg.giftLine2);
  prefs.putString("apssid", cfg.apSsid);
  prefs.putString("appass", cfg.apPass);
  prefs.putString("repo", cfg.repo);
  prefs.putBool("cz", cfg.czEnabled);
  prefs.putUChar("lay", cfg.layout);
  prefs.putUChar("tank", cfg.tankLiters);
  prefs.putString("fav", cfg.favId);
  prefs.putString("favn", cfg.favName);
  prefs.putString("ev", cfg.events);
  prefs.putString("sh", cfg.shifts);
  prefs.putBool("ov", cfg.ovEnabled);
  prefs.putUChar("ovi", cfg.ovInterval);
  prefs.putString("ovc", cfg.ovConn);
  prefs.putShort("doff", cfg.deviceOffset);
  prefs.putString("lastver", cfg.lastVersion);
  prefs.end();
}

void configClearWifi() {
  cfg.wifiSsid = "";
  cfg.wifiPass = "";
  configSave();
}

Fuel firstFuel() {
  for (int f = 0; f < 3; f++)
    if (cfg.fuelMask & (1 << f)) return (Fuel)f;
  return FUEL_E5;
}

Fuel stepFuel(Fuel f, int dir) {
  for (int i = 1; i <= 3; i++) {
    int n = ((int)f + dir * i + 3) % 3;
    if (cfg.fuelMask & (1 << n)) return (Fuel)n;
  }
  return f;
}

String hashPassword(const String &salt, const String &pw) {
  SHA256Builder sha;
  sha.begin();
  String s = salt + ":" + pw;
  sha.add((const uint8_t *)s.c_str(), s.length());
  sha.calculate();
  return sha.toString();
}

bool checkAdminPassword(const String &pw) {
  if (!cfg.adminHash.length()) return false;
  return hashPassword(cfg.adminSalt, pw) == cfg.adminHash;
}

void setAdminPassword(const String &pw) {
  char salt[17];
  for (int i = 0; i < 16; i++) salt[i] = "0123456789abcdef"[esp_random() & 15];
  salt[16] = 0;
  cfg.adminSalt = salt;
  cfg.adminHash = hashPassword(cfg.adminSalt, pw);
  configSave();
}
