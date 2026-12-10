// Firmware-Updates: von GitHub (manifest.json) oder per Datei-Upload. Mit Rollback.
#pragma once
#include <Arduino.h>

namespace ota {

struct Manifest {
  bool ok = false;
  String version, url, sha256, notes, error;
};

void checkManifest(const String &repo, Manifest &m);
// <0: a älter als b, 0 gleich, >0 neuer
int compareVersions(const String &a, const String &b);

// Fortschritt 0–100, Status für die Webseite
extern volatile int progress;
extern char status[96];  // Klartext (fester Puffer, wird aus zwei Tasks gelesen)
// wird während des Downloads regelmäßig aufgerufen (optional)
extern void (*idleHook)();

// Lädt die Firmware herunter und installiert sie (blockiert). true = Neustart nötig.
bool installFromUrl(const String &url, const String &sha256);

// Akku > 30 % oder (vermutlich) USB-Stromversorgung
bool powerOk(String &why);

// Rollback-Schutz: nach erfolgreichem Start mit Daten aufrufen
void markValidIfPending();
bool isPendingVerify();

}  // namespace ota
