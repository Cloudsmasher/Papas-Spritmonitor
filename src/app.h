// Ablaufsteuerung: Aktualisierungszyklus, Bildschirme, Geschenkmodus
#pragma once
#include <Arduino.h>

#include "services.h"

namespace app {
// Normaler Zyklus: WLAN → Zeit → Preise/Wetter → Bild → Deep Sleep. Kehrt nicht zurück.
// alreadyOnline: WLAN ist schon verbunden (z. B. direkt nach der Einrichtung).
// timerWake: vom Timer geweckt (Preise dann nur, wenn sie laut Zeitplan fällig sind)
[[noreturn]] void runCycle(bool alreadyOnline = false, bool timerWake = false);

// Zeigt den Geschenkbildschirm und schläft, bis KEY0 gedrückt wird.
[[noreturn]] void showGiftAndSleep();

// Geschenkmodus aktivieren (nach allen Bestätigungen)
[[noreturn]] void activateGiftMode();

// Hilfen für das Portal
void drawSetupScreen(const char *title, const char *reason, bool gift = false);
void drawMaintenanceScreen(const String &ip, int minutes);
void drawMessage(const char *title, const char *l1, const char *l2);
void drawGiftConfirm();

// Tank ONO abrufen, wenn fällig (alle 2–3 h mit Zufallsanteil) oder force
void maybeFetchOno(time_t now, bool force = false);

// Ergebnis einer Preisabfrage übernehmen: Trend-Vorwerte, Tagestief, Lernen der
// Tankzeiten, Stationsliste für das Portal
void applyPrices(const svc::PriceResult &r, time_t now);

// Liste aller Stationen im Umkreis (JSON) aus der letzten Abfrage
String stationList();

// true, wenn in den nächsten 3 Stunden eine Schicht beginnt (Aktualisierung trotz Nachtpause)
bool preShiftWindow(time_t now);

// Nächste Weckzeit (UTC) für Anzeige/Schlaf
time_t computeNextWake(time_t now);

// Zusätzliche Weckzeit (UTC): Update-Suche (12/21 Uhr) oder Beginn der Sonderseite; 0 = keine
time_t nextExtraWake(time_t now);
// Update-Suche fällig (auch in der Nachtpause aufwachen)
bool extraWakeDue(time_t now);
}  // namespace app
