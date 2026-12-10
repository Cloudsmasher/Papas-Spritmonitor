// Ablaufsteuerung: Aktualisierungszyklus, Bildschirme, Geschenkmodus
#pragma once
#include <Arduino.h>

namespace app {
// Normaler Zyklus: WLAN → Zeit → Preise/Wetter → Bild → Deep Sleep. Kehrt nicht zurück.
// alreadyOnline: WLAN ist schon verbunden (z. B. direkt nach der Einrichtung).
[[noreturn]] void runCycle(bool alreadyOnline = false);

// Zeigt den Geschenkbildschirm und schläft, bis KEY0 gedrückt wird.
[[noreturn]] void showGiftAndSleep();

// Geschenkmodus aktivieren (nach allen Bestätigungen)
[[noreturn]] void activateGiftMode();

// Hilfen für das Portal
void drawSetupScreen(const char *title, const char *reason, bool gift = false);
void drawMaintenanceScreen(const String &ip, int minutes);
void drawMessage(const char *title, const char *l1, const char *l2);
void drawGiftConfirm();

// Nächste Weckzeit (UTC) für Anzeige/Schlaf
time_t computeNextWake(time_t now);
}  // namespace app
