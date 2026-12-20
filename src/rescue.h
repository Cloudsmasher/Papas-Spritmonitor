// Rettungsmodus (v1.2.3): hilft ohne PC, wenn eine Firmware abstürzt oder hängt.
//
// A) Automatisch: Abstürze in Folge (Panic/Watchdog) werden gezählt, ein erfolgreicher Durchlauf
//    setzt den Zähler zurück. Ab 2 in Folge 24 h abgesicherter Betrieb (nur Spritseite, kein
//    Radar/TV/Bus & Bahn), ab 4 in Folge zurück zur vorherigen Firmware (zweiter OTA-Bereich).
// B) Tasten: linke + mittlere Taste gleichzeitig halten (beim Einschalten, beim Aufwecken oder
//    während einer Absturzschleife). 3 s (LED an) = Wartungsmodus mit Update-Seite,
//    10 s (LED blinkt) = vorherige Firmware.
//
// WICHTIG: Diese Datei und den Aufruf ganz am Anfang von setup() bei späteren Releases nicht
// verändern oder verschieben. Sie dürfen nichts brauchen, was abstürzen könnte (Display, WLAN).
#pragma once
#include <Arduino.h>

namespace rescue {

// Ganz am Anfang von setup() (nach hw::begin). Kehrt nicht zurück, wenn zur vorherigen
// Firmware gewechselt wird. Rückgabe true: Wartungsmodus per Tasten angefordert.
bool early();

// Nach der Zeitsynchronisation im Zyklus: Ende des abgesicherten Betriebs speichern bzw. prüfen
void update(time_t now, bool timeOk);

// Abgesicherter Betrieb: nur die Spritseite
bool safe();
// Ende des abgesicherten Betriebs (0 = unbekannt)
time_t safeUntil();

// Zyklus mit Bild erfolgreich: Absturzzähler zurücksetzen
void cycleOk();

// Zur Firmware im anderen OTA-Bereich wechseln und neu starten. false, wenn dort keine gültige liegt.
bool rollback();

}  // namespace rescue
