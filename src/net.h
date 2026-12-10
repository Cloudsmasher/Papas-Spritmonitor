// WLAN, Uhrzeit, HTTPS
#pragma once
#include <Arduino.h>

namespace net {
// Verbindet mit dem Heim-WLAN. Nutzt beim Aufwachen Kanal/BSSID aus dem RTC-Speicher.
bool connect(const String &ssid, const String &pass, uint32_t timeoutMs = 15000, bool keepAp = false);
void off();

// Zeitzone setzen und Zeit beschaffen (NTP, sonst RTC-Chip). true = Uhrzeit gültig.
void setTimezone();
bool syncTime(bool online);
bool timeValid();

// HTTPS-GET mit Zertifikatsprüfung (eingebautes CA-Bundle), folgt Weiterleitungen.
// Gibt den HTTP-Status zurück (negativ bei Verbindungsfehlern).
int httpsGet(const String &url, String &body, size_t maxLen = 64 * 1024, bool asBrowser = false);

String urlEncode(const String &s);
}  // namespace net
