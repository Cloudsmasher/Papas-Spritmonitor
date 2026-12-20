# Papas Spritmonitor

Ein Schreibtisch-Display für den **Seeed reTerminal E1002** (ESP32-S3, 7,3" E-Ink Spectra 6, 800×480). Es zeigt die günstigsten Tankstellen im Umkreis ([Tankerkönig](https://creativecommons.tankerkoenig.de/)), dazu Wetter ([Open-Meteo](https://open-meteo.com/)), Datum, Feiertage (Sachsen) und Raumklima.

- Läuft eigenständig mit Akku und Deep Sleep, ohne Home Assistant und ohne Server
- Einrichtung über einen WLAN-Hotspot mit Captive Portal (QR-Code auf dem Display)
- Updates per Webseite: von GitHub-Releases oder als Datei-Upload, mit Rollback
- Zwei Ansichten (klassisch/modern), Tank-Tipp aus gelernten Tageszeiten, Ersparnis beim Volltanken, Lieblingstankstelle, Wochenvergleich, Glättewarnung, eigene Termine mit Countdown und Schichtplan (Tank-Tipp vor der Schicht, Wetter für Hin- und Heimweg)
- Optional Bus & Bahn (Verkehrsverbund Oberelbe): nächste Abfahrten für bis zu zwei Verbindungen, häufiger aktualisiert als die Preise
- Seite „Jetzt im TV“ (mit den Pfeiltasten): laufende und nächste Sendung für bis zu 20 frei wählbare Sender
- Seite „Regenradar“ (mit den Pfeiltasten): Radarkarte rund um Dresden mit Ortsnamen, Vorhersage für 30/60/90 Minuten und Regen am Standort für die nächsten 2 Stunden

## Bedienung

| Taste | Funktion |
|---|---|
| Grün (rechts) kurz | sofort aktualisieren |
| Grün lang (3 s) | Wartungsmodus: Webseite im Heim-WLAN (`http://spritmonitor.local`), 15 Minuten |
| Mitte / Links | nächste / vorherige Seite: Spritsorten (Auswahl im Webportal), danach „Jetzt im TV“ und „Regenradar“ |

Ohne Einrichtung öffnet das Gerät den Hotspot `Spritmonitor-Setup` (Passwort steht auf dem Display).

## Bauen und flashen

Voraussetzung: [PlatformIO](https://platformio.org/) (z. B. als VS-Code-Erweiterung).

```sh
pio run -e reterminal_e1002 -t upload   # per USB
pio run -e ota -t upload                # übers WLAN (Gerät im Wartungsmodus)
pio device monitor                      # Debug-Ausgabe (Serial1, 115200 Baud)
```

Vor dem Flashen das Gerät einschalten; schläft es, die grüne Taste drücken.

## Layout-Vorschau am PC

`tools/preview/run.sh` rendert alle Bildschirme mit Beispieldaten als PNG nach `tools/preview/out/` und prüft Feiertage und Zeitplan.

## Release

1. `FW_VERSION` in `src/version.h` erhöhen
2. `pio run -e reterminal_e1002`
3. `python3 tools/make_release.py --repo benutzer/repo --notes "Was ist neu"`
4. GitHub-Release mit Tag `vX.Y.Z` anlegen, `release/firmware.bin` und `release/manifest.json` anhängen

## Aufbau

- `src/ui/` – Layout und Logik ohne Hardware (läuft auch am PC): Zeichnen, Schriften, Feiertage, Zeitplan, Auswertungen (`insights`)
- `src/` – Geräte-Code: Hardware, WLAN, Datenquellen, Webportal, Updates
- `tools/gen_fonts.py` – erzeugt die 1-Bit-Schriften aus Inter (`pip install pillow`)

## Lizenzen

- Schrift [Inter](https://rsms.me/inter/) – SIL Open Font License 1.1 (`tools/fonts/Inter-LICENSE.txt`)
- [QR-Code-Generator](https://www.nayuki.io/page/qr-code-generator-library) von Project Nayuki – MIT
- Preisdaten: Tankerkönig (MTS-K), CC BY 4.0 · Wetter: Open-Meteo.com, CC BY 4.0 · Fahrplandaten: VVO · TV-Programm: MagentaTV · Radar: Deutscher Wetterdienst (über Bright Sky) · Kartengrundlage: DWD, © OpenStreetMap-Mitwirkende (ODbL)
