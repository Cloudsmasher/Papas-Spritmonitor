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
  Fuel fuel = FUEL_E5;      // aktuell angezeigte Sorte
  uint8_t fuelMask = 0x07;  // auswählbare Sorten: Bit0 E5, Bit1 E10, Bit2 Diesel
  uint16_t intervalMin = 30;
  bool nightEnabled = true;
  uint16_t nightFrom = 22 * 60, nightTo = 6 * 60;

  String adminHash, adminSalt;
  bool giftMode = false;
  String giftLine1, giftLine2;
  String apSsid, apPass;
  String repo;  // leer = GITHUB_REPO_DEFAULT
  bool czEnabled = true;  // Tschechien-Vergleich (Tank ONO)
  uint8_t layout = 0;     // Ansicht: 0 = klassisch, 1 = modern
  uint8_t tankLiters = 50;  // für die Ersparnis-Anzeige, 0 = aus
  String favId, favName;    // Lieblingstankstelle (Tankerkönig-ID), leer = keine
  String events;            // eigene Termine, Format siehe insights::parseEvents
  String shifts;            // Schichtplan, Format siehe insights::parseShifts
  bool ovEnabled = false;   // Bus und Bahn anzeigen (ersetzt Platz 4)
  uint8_t ovInterval = 10;  // Abfahrten aktualisieren alle … Minuten
  String ovConn;            // Verbindungen, Format siehe transit::parseConns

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
// erste ausgewählte Sorte (Reihenfolge E5, E10, Diesel – E5 also immer zuerst)
Fuel firstFuel();
// nächste/vorherige ausgewählte Sorte (dir = +1 / -1)
Fuel stepFuel(Fuel f, int dir);

String hashPassword(const String &salt, const String &pw);
bool checkAdminPassword(const String &pw);
void setAdminPassword(const String &pw);
