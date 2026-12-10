// Webportal: Einrichtung (Hotspot mit Captive Portal), Wartungsmodus im Heim-WLAN,
// Updates und Geschenkmodus.
#pragma once
#include <Arduino.h>

namespace portal {
enum Mode { MODE_SETUP, MODE_GIFT, MODE_MAINT };
// Läuft, bis die Einrichtung fertig ist oder die Zeit abläuft. Kehrt nicht zurück.
[[noreturn]] void run(Mode mode, const char *reason);
}  // namespace portal
