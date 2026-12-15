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

}  // namespace svc
