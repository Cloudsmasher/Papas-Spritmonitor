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
  bool ovBig = true;        // Bus und Bahn groß (Standard an): nur 2 Tankstellen, 3 Abfahrten in großer Schrift
  String ovConn;            // Verbindungen, Format siehe transit::parseConns
  bool tvEnabled = true;    // Seite „Jetzt im TV“ (mit den Pfeiltasten erreichbar)
  String tvChannels;        // Sender, Format siehe tv::parseChannels
  bool radarEnabled = true; // Seite „Regenradar“ (fester Standort, mit den Pfeiltasten erreichbar)
  uint8_t page = 0;         // angezeigte Seite: 0 = Spritpreise, 1… = TV-Seite, PAGE_RADAR = Regenradar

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
// Pfeiltasten: durch alle Seiten blättern (ausgewählte Sorten, dann die TV-Seiten)
void stepPage(int dir);
static const uint8_t PAGE_RADAR = 9;
static const uint8_t PAGE_SPECIAL = 10;  // Sonderseite Weihnachten/Neujahr (nur im jeweiligen Zeitraum, ui/special.h)
// true, wenn gerade die Seite „Regenradar“ angezeigt wird
bool radarPageShown();
// Sonderseite (Weihnachten/Neujahr): Art im Moment (special::Kind, 0 = keine), im Zeitraum bzw. gerade angezeigt
uint8_t specialKind();
bool specialActive();
bool specialPageShown();
// Anzahl der TV-Seiten (0 = TV-Seite aus oder keine Sender)
int tvPages();

String hashPassword(const String &salt, const String &pw);
bool checkAdminPassword(const String &pw);
void setAdminPassword(const String &pw);
