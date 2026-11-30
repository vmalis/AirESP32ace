# AirESP32ace
# Created by VM, November 2026

"""Generate the Mac-only timezone index from a pinned mwgg/Airports snapshot.

Usage: python3 scripts/generate_airport_time_zones.py /path/to/airports.json
No network calls; ambiguous codes, country mismatches and relocated airports
are excluded, never resolved by nearest time-zone centroid.
"""
import argparse
from collections import defaultdict
import hashlib
import json
import math
from pathlib import Path
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

resources = Path(__file__).resolve().parents[1] / "companion/AirspaceCompanion/Sources/AirspaceCompanion/Resources"
parser = argparse.ArgumentParser()
parser.add_argument("source", type=Path)
args = parser.parse_args()
raw = args.source.read_bytes()
if hashlib.sha256(raw).hexdigest() != "a7754cbe722ea21f0f9ab1ef07f4f07ee1e85b9cc99191ebde0b49fabb3c149a":
    raise SystemExit("Input differs from pinned source in AirportTimeZones-NOTICE.txt")
rows = defaultdict(list)
for airport in json.loads(raw).values():
    for code in {airport["icao"], airport["iata"]} - {""}:
        rows[code].append(airport)
result = {}
for code, city in json.loads((resources / "AirportCities.json").read_text())["airports"].items():
    if len(rows[code]) != 1:
        continue
    airport = rows[code][0]
    zone = airport.get("tz")
    if not zone or airport["country"] != city["country"]:
        continue
    try:
        ZoneInfo(zone)
    except ZoneInfoNotFoundError:
        continue
    lat1, lat2 = map(math.radians, (airport["lat"], city["latitude"]))
    dlon = math.radians(airport["lon"] - city["longitude"])
    h = math.sin((lat2-lat1)/2)**2 + math.cos(lat1)*math.cos(lat2)*math.sin(dlon/2)**2
    if 2*6371*math.asin(min(1, math.sqrt(h))) < 10:
        result[code] = zone
(resources / "AirportTimeZones.json").write_text(json.dumps(result, sort_keys=True, separators=(",", ":")) + "\n")
print(f"{len(result)} verified airport codes with a time zone")
