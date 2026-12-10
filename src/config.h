// Einstellungen im NVS (Preferences). Nichts davon steht im Code.
#pragma once
#include <Arduino.h>

#include "ui/model.h"

struct Settings {
  String wifiSsid, wifiPass;
  String apiKey;
  String location;  // Freitext: PLZ oder Adresse
  float lat = 0, lon = 0;
  String place;     // "01067 Dresden"
  bool geoOk = false;
  uint8_t radiusKm = 5;
  Fuel fuel = FUEL_E5;
  uint16_t intervalMin = 30;
  bool nightEnabled = true;
  uint16_t nightFrom = 22 * 60, nightTo = 6 * 60;

  String adminHash, adminSalt;
  bool giftMode = false;
  String giftLine1, giftLine2;
  String apSsid, apPass;
  String repo;  // leer = GITHUB_REPO_DEFAULT
  bool czEnabled = true;  // Tschechien-Vergleich (Tank ONO)

  int16_t deviceOffset = -1;  // -1 = noch nicht erzeugt
  String lastVersion;         // für "Aktualisiert auf vX.Y.Z"

  // Der API-Key ist optional: ohne ihn läuft das Gerät, zeigt aber keine Preise
  bool isConfigured() const { return wifiSsid.length() && geoOk; }
  String effectiveRepo() const;
};

extern Settings cfg;

void configLoad();
void configSave();
// Geschenkmodus: WLAN-Daten löschen, Rest behalten
void configClearWifi();

String hashPassword(const String &salt, const String &pw);
bool checkAdminPassword(const String &pw);
void setAdminPassword(const String &pw);
