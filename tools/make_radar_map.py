#!/usr/bin/env python3
"""Erzeugt die fest eingebaute Grundkarte der Seite „Regenradar“ (src/ui/radar_map.cpp).

- Flüsse/Seen und Kreisgrenzen: DWD-Kartendienst (WMS, Ebenen Gewaesser und Warngebiete_Kreise)
- Ortsnamen: OpenStreetMap (Overpass): Städte, Ortsteile/Dörfer, Stadtbezirke (Verwaltungsstufe 9)
Ausschnitt ±RADIUS_KM um den Standort, Norden oben, MAP_PX × MAP_PX Punkte (wie in src/ui/radar.h).

Aufruf: tools/make_radar_map.py   (braucht Pillow; nur bei einem neuen Standort nötig)
"""
import csv, io, math, os, subprocess, time
from PIL import Image

HOME_LAT, HOME_LON, HOME_PLACE = 50.9998213, 13.8282437, "Dresden"  # Mittelpunkt: Bahnhof Dresden-Niedersedlitz, OpenStreetMap, Halt Dresden-Niedersedlitz
RADIUS_KM, MAP_PX = 20, 352
MAX_LABELS = 120
UA = "HomeDisplay/1.0"
OUT = os.path.join(os.path.dirname(__file__), "..", "src", "ui", "radar_map.cpp")


def get(url, data=None):
    cmd = ["curl", "-sf", "-m", "90", "-A", UA, url]
    if data is not None:
        cmd[1:1] = ["--data-urlencode", "data=" + data]
    for _ in range(4):
        r = subprocess.run(cmd, capture_output=True)
        if r.returncode == 0 and r.stdout:
            return r.stdout
        time.sleep(10)
    raise SystemExit("Abruf fehlgeschlagen: " + url)


dlat = RADIUS_KM / 110.574
dlon = RADIUS_KM / (111.320 * math.cos(math.radians(HOME_LAT)))
bbox = f"{HOME_LON - dlon},{HOME_LAT - dlat},{HOME_LON + dlon},{HOME_LAT + dlat}"


def wms(layer):
    b = get("https://maps.dwd.de/geoserver/dwd/wms?service=WMS&version=1.1.1&request=GetMap"
            f"&layers=dwd:{layer}&bbox={bbox}&srs=EPSG:4326&width={MAP_PX}&height={MAP_PX}"
            "&format=image/png&transparent=true")
    return Image.open(io.BytesIO(b)).convert("RGBA")


def bits(pred, img):
    px = img.load()
    return [[1 if pred(px[x, y]) else 0 for x in range(MAP_PX)] for y in range(MAP_PX)]


def outline(g):
    """Flächen (Seen) nur als Umriss: Punkte entfernen, deren 5×5-Umgebung ganz gesetzt ist."""
    on = lambda x, y: 0 <= x < MAP_PX and 0 <= y < MAP_PX and g[y][x]
    return [[1 if g[y][x] and not all(on(x + dx, y + dy) for dx in range(-2, 3) for dy in range(-2, 3)) else 0
             for x in range(MAP_PX)] for y in range(MAP_PX)]


def pack(g):
    out = bytearray(MAP_PX * MAP_PX // 8)
    for y in range(MAP_PX):
        for x in range(MAP_PX):
            if g[y][x]:
                i = y * MAP_PX + x
                out[i >> 3] |= 0x80 >> (i & 7)
    return out


river = pack(outline(bits(lambda p: p[3] > 100, wms("Gewaesser"))))
border = pack(bits(lambda p: p[3] > 100 and sum(p[:3]) < 400, wms("Warngebiete_Kreise")))

# Orte
CITY, TOWN, DISTRICT, PART = 0, 1, 2, 3
r = RADIUS_KM * 1000
qry = (f'[out:csv(name,place,population,::lat,::lon;false;"|")][timeout:25];'
       f'(node(around:{int(r * 1.45)},{HOME_LAT},{HOME_LON})[place~"^(city|town)$"][name];'
       f'node(around:13000,{HOME_LAT},{HOME_LON})[place~"^(suburb|quarter|village)$"][name];);out;')
rows = [(n, p, pop, la, lo) for n, p, pop, la, lo in csv.reader(io.StringIO(get(
    "https://overpass-api.de/api/interpreter", qry).decode()), delimiter="|")]
time.sleep(3)
qry = (f'[out:csv(name,::lat,::lon;false;"|")][timeout:25];'
       f'rel(around:13000,{HOME_LAT},{HOME_LON})[boundary=administrative][admin_level=9][name];out center;')
rows += [(n, "district", "", la, lo) for n, la, lo in csv.reader(io.StringIO(get(
    "https://overpass-api.de/api/interpreter", qry).decode()), delimiter="|")]


def importance(kind, pop, d2):  # wie radar::importance
    if kind == CITY: return 6e9 + pop
    if kind == TOWN and pop >= 20000: return 5e9 + pop
    if kind == DISTRICT and d2 < 144: return 4e9 - d2
    if kind == PART and d2 < 16: return 3e9 - d2
    if kind == TOWN: return 2e9 + pop
    return 1e9 - d2


labels = {}
for n, p, pop, la, lo in rows:
    if not n or not la:
        continue
    n = n.split(" - ")[0].split(" / ")[0]
    kind = {"city": CITY, "town": TOWN, "district": DISTRICT}.get(p, PART)
    try:
        pop = int(float(pop.replace(".", "").replace(" ", ""))) if pop else 0
    except ValueError:
        pop = 0
    ex = (float(lo) - HOME_LON) * 111.320 * math.cos(math.radians(HOME_LAT))
    ny = (float(la) - HOME_LAT) * 110.574
    if abs(ex) > RADIUS_KM or abs(ny) > RADIUS_KM:
        continue
    d2 = ex * ex + ny * ny
    if kind >= DISTRICT and d2 > 144:
        continue
    imp = importance(kind, pop, d2)
    if n not in labels or imp > labels[n][0]:
        labels[n] = (imp, n, ex, ny, kind, pop)
sel = sorted(labels.values(), reverse=True)[:MAX_LABELS]


def carr(name, b):
    lines = [", ".join(f"0x{x:02x}" for x in b[i:i + 24]) for i in range(0, len(b), 24)]
    return f"static const uint8_t {name}[{len(b)}] = {{\n  " + ",\n  ".join(lines) + "};\n"


esc = lambda s: s.replace("\\", "\\\\").replace('"', '\\"')
with open(OUT, "w", encoding="utf-8") as f:
    f.write("// Erzeugt mit tools/make_radar_map.py – nicht von Hand ändern.\n"
            "// Flüsse und Kreisgrenzen: Deutscher Wetterdienst (GeoNutzV); Ortsnamen: © OpenStreetMap-Mitwirkende (ODbL)\n"
            '#include "radar.h"\n\nnamespace radar {\n\n')
    f.write(f"const double HOME_LAT = {HOME_LAT}, HOME_LON = {HOME_LON};\n")
    f.write(f'const char *const HOME_PLACE = "{esc(HOME_PLACE)}";\n\n')
    f.write("static const Label LABELS[] = {\n")
    for imp, n, ex, ny, kind, pop in sel:
        f.write(f'  {{"{esc(n)}", {ex:.2f}f, {ny:.2f}f, {kind}, {pop}}},\n')
    f.write("};\n\n")
    f.write(carr("RIVER", river) + "\n" + carr("BORDER", border) + "\n")
    f.write("const Base MAP = {(int)(sizeof LABELS / sizeof LABELS[0]), LABELS, RIVER, BORDER};\n\n}  // namespace radar\n")
print(f"{OUT}: {len(sel)} Orte")
