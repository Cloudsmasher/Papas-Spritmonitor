// Datenquellen: Tankerkönig (Preise), Open-Meteo (Wetter), Nominatim (Geocoding)
#pragma once
#include <Arduino.h>

#include "store.h"

namespace svc {

struct PriceResult {
  ErrorKind err = ERR_NONE;
  String message;
  int n = 0;
  StationRec st[MAX_STATIONS];
  FuelStats stats[3];
  String stationList;  // alle Stationen im Umkreis als JSON (für die Auswahl der Lieblingstankstelle)
};

// Holt alle Stationen im Umkreis (type=all, damit KEY1 die Sorte ohne neue Abfrage wechseln kann)
// favId: Lieblingstankstelle, wird immer mit übernommen (leer = keine)
void fetchPrices(float lat, float lon, int radiusKm, const String &apiKey, const String &favId, PriceResult &r);

bool fetchWeather(float lat, float lon, WeatherCache &w);

// Tank ONO (Tschechien): Preisliste abrufen und Natural 95 / Diesel in EUR lesen
bool fetchOno(OnoCache &o);

struct GeoResult {
  bool ok = false;
  float lat = 0, lon = 0;
  String place;    // "01067 Dresden"
  String display;  // ausführlicher Treffer zur Kontrolle
  String error;
};
void geocode(const String &query, GeoResult &r);

// ---------------------------------------------------------------- Bus und Bahn (VVO)
struct StopResult {
  bool ok = false;
  String id, name, error;
};
// Haltestelle suchen (bester Treffer)
void vvoFindStop(const String &query, StopResult &r);
// Linien mit Richtung und Bahnsteig lernen, die ohne Umstieg von c.fromId nach c.toId fahren
bool vvoLearn(transit::Conn &c, String &error);
// Nächste passende Abfahrten an der Start-Haltestelle
bool vvoDepartures(const transit::Conn &c, TransitCache &out);

}  // namespace svc
