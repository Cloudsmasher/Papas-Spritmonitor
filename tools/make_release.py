#!/usr/bin/env python3
"""Erzeugt release/manifest.json und release/firmware.bin für ein GitHub-Release.

Ablauf:
  1. FW_VERSION in src/version.h erhöhen
  2. pio run -e reterminal_e1002
  3. python3 tools/make_release.py --repo benutzer/repo --notes "Was ist neu"
  4. Auf GitHub ein Release mit Tag vX.Y.Z anlegen und beide Dateien aus release/ anhängen
     (z. B. gh release create vX.Y.Z release/firmware.bin release/manifest.json --notes "...")
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", required=True, help="GitHub-Repo als benutzer/repo")
    ap.add_argument("--notes", default="", help="kurzer Änderungstext (deutsch)")
    ap.add_argument("--env", default="reterminal_e1002")
    a = ap.parse_args()

    ver_h = open(os.path.join(ROOT, "src", "version.h"), encoding="utf-8").read()
    m = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', ver_h)
    if not m:
        sys.exit("FW_VERSION nicht gefunden")
    version = m.group(1)

    bin_path = os.path.join(ROOT, ".pio", "build", a.env, "firmware.bin")
    if not os.path.exists(bin_path):
        sys.exit(f"{bin_path} fehlt – bitte zuerst 'pio run -e {a.env}' ausführen")
    data = open(bin_path, "rb").read()
    if data[0] != 0xE9:
        sys.exit("firmware.bin hat keinen gültigen ESP-Image-Header")

    out = os.path.join(ROOT, "release")
    os.makedirs(out, exist_ok=True)
    shutil.copyfile(bin_path, os.path.join(out, "firmware.bin"))
    manifest = {
        "version": version,
        "url": f"https://github.com/{a.repo}/releases/download/v{version}/firmware.bin",
        "sha256": hashlib.sha256(data).hexdigest(),
        "notes": a.notes,
    }
    with open(os.path.join(out, "manifest.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
    print(json.dumps(manifest, ensure_ascii=False, indent=2))
    print(f"\nTag: v{version}  ·  Dateien in {out}")


if __name__ == "__main__":
    main()
