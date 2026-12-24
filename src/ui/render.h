// Alle Bildschirme des Spritmonitors (800×480, nur die 6 Panelfarben)
#pragma once
#include "canvas.h"
#include "model.h"

namespace ui {
void renderMain(Canvas &c, const MainView &v);        // Ansicht „klassisch“
void renderMainModern(Canvas &c, const MainView &v);  // Ansicht „modern“ (Karten)
void renderSetup(Canvas &c, const SetupView &v);
void renderGift(Canvas &c, const GiftView &v);
void renderMaintenance(Canvas &c, const MaintenanceView &v);
void renderGiftConfirm(Canvas &c);
// Einfache Meldung: großer Titel und bis zu zwei Zeilen Text
void renderMessage(Canvas &c, const char *title, const char *line1, const char *line2);
// Sonderseite Heiligabend (24.12. 16 Uhr bis 26.12.), year für die Fußleiste
void renderXmas(Canvas &c, int year);
void renderNewYear(Canvas &c, int year);

// Hilfsfunktionen (auch für Tests)
// precip: Farbe von Regen/Schnee (auf blauem Grund WHITE verwenden)
void drawWeatherIcon(Canvas &c, int cx, int cy, int s, int code, bool isDay, Color precip = BLUE);
const char *weatherText(int code, bool isDay);
// Zeichnet einen QR-Code mit Modulgröße so, dass er in size×size passt. Gibt die echte Größe zurück.
int drawQR(Canvas &c, int x, int y, int size, const char *text);
// Baut den WLAN-QR-Text "WIFI:T:WPA;S:<ssid>;P:<pw>;;" mit maskierten Sonderzeichen
void wifiQrText(const char *ssid, const char *pw, char *out, int outSize);
}  // namespace ui
