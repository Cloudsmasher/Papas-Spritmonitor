#!/usr/bin/env python3
"""Speichert eine echte Antwort von Bright Sky /radar (DWD) für die Vorschau der Seite „Regenradar“.

Aufruf: radar_sample.py <Ausgabedatei.json> [<lat> <lon>]
Ohne lat/lon: der feste Standort (Bahnhof Dresden-Niedersedlitz). Mit lat/lon (z. B. ein Ort, an dem es
gerade regnet) wird dessen Regen über die feste Karte gelegt – nur zum Testen des Aussehens.
Danach: RADAR_FILES=<Datei>[,<Datei>…] tools/preview/run.sh
Die Anfrage ist dieselbe wie auf dem Gerät (svc::radarLoad).
"""
import datetime as dt, subprocess, sys

lat, lon = (float(sys.argv[2]), float(sys.argv[3])) if len(sys.argv) > 3 else (50.9998213, 13.8282437)
now = dt.datetime.now(dt.timezone.utc)
q = lambda t: t.strftime("%Y-%m-%dT%H:%M:00%%2B00:00")
url = (f"https://api.brightsky.dev/radar?lat={lat:.5f}&lon={lon:.5f}&distance=50000&format=compressed"
       f"&date={q(now - dt.timedelta(minutes=20))}&last_date={q(now + dt.timedelta(hours=2, minutes=10))}")
raw = subprocess.run(["curl", "-sf", "-A", "HomeDisplay/1.0", url], capture_output=True, check=True).stdout
open(sys.argv[1], "wb").write(raw)
print(f"{sys.argv[1]}: {len(raw)} Bytes")
