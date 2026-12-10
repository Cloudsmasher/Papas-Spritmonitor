# Papas Spritmonitor

Ein Schreibtisch-Display für den **Seeed reTerminal E1002** (ESP32-S3, 7,3" E-Ink Spectra 6, 800×480), das die Spritpreise der Tankstellen in der Umgebung über die [Tankerkönig-API](https://creativecommons.tankerkoenig.de/) anzeigt.

Geplant: Standalone mit Akku und Deep Sleep, Einrichtung über WLAN-Hotspot mit Captive Portal (WLAN, API-Key, Sprit-Art, Adresse, Umkreis).

## Stand
- PlatformIO-Projekt mit Hello World / Farbtest auf dem Display – funktioniert.

## Bauen und flashen
Voraussetzung: [PlatformIO](https://platformio.org/) (z. B. als VS-Code-Erweiterung).

```sh
pio run -t upload     # kompilieren und flashen
pio device monitor    # Debug-Ausgabe (Serial1, 115200 Baud)
```

Vor dem Flashen das Gerät einschalten; schläft es, die grüne Taste drücken.

Display-Bibliothek: [Seeed_GFX](https://github.com/Seeed-Studio/Seeed_GFX) (fester Commit vom master-Zweig, siehe `platformio.ini`), Display-Typ über `-DBOARD_SCREEN_COMBO=521` in `platformio.ini`.
