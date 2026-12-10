#pragma once

// Firmware-Version (SemVer). Vor jedem Release erhöhen, siehe tools/make_release.py
#define FW_VERSION "1.0.0"

// GitHub-Repo für Updates ("benutzer/repo"). Leer = Update-Suche aus, bis es gesetzt ist.
// Kann im Webportal unter "Erweitert" überschrieben werden.
#define GITHUB_REPO_DEFAULT "Cloudsmasher/Papas-Spritmonitor"

#define DEFAULT_AP_SSID "Spritmonitor-Setup"
#define DEFAULT_AP_PASS "tanken2026"
#define DEFAULT_GIFT_LINE1 "Frohe Weihnachten!"
#define DEFAULT_GIFT_LINE2 "Hier kommt Papas persönlicher Spritmonitor!"
// Schritt 1 im Geschenkbildschirm (genaue Schalterposition bewusst nicht genannt)
#define GIFT_SWITCH_HINT "Schalter auf ON stellen, dann grüne Taste drücken"

#define MDNS_NAME "spritmonitor"
// User-Agents: bewusst ohne Bezug zum Spritmonitor.
// APIs (Tankerkönig, Open-Meteo, Nominatim, GitHub): neutraler, gleichbleibender Name.
// Nominatim verlangt laut Nutzungsrichtlinie eine Kennung der Anwendung und lehnt
// Standard-Bibliotheks- oder vorgetäuschte Browser-Kennungen ab.
#define API_USER_AGENT "HomeDisplay/1.0"
// Tank ONO (Webseite ohne API): üblicher Browser. Bei Bedarf aktualisieren.
#define BROWSER_USER_AGENT \
  "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/143.0.0.0 Safari/537.36"
