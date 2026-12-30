"""Regenerate the embedded offline city list. No downloads during normal builds.

Place cities15000.zip, countryInfo.txt and admin1CodesASCII.txt from
https://download.geonames.org/export/dump/ in build/, plus windowsZones.xml
from https://github.com/unicode-org/cldr/tree/release-48/common/supplemental.
See resources/THIRD_PARTY_NOTICES.txt for attribution.
"""
from collections import Counter
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
inputs = root / "build"


def fields(filename):
    for line in (inputs / filename).read_text(encoding="utf-8").splitlines():
        if line and not line.startswith("#"):
            yield line.split("\t")


countries = {row[0]: row[4] for row in fields("countryInfo.txt")}
regions = {row[0]: row[2] for row in fields("admin1CodesASCII.txt")}
zones = {zone: entry.attrib["other"]
         for entry in ElementTree.parse(inputs / "windowsZones.xml").iter("mapZone")
         for zone in entry.attrib["type"].split()}
# CLDR uses the older IANA names for some zones.
aliases = {
    "Africa/Asmara": "Africa/Asmera", "America/Nuuk": "America/Godthab",
    "America/Indiana/Indianapolis": "America/Indianapolis",
    "America/Kentucky/Louisville": "America/Louisville",
    "Asia/Ho_Chi_Minh": "Asia/Saigon", "Asia/Kathmandu": "Asia/Katmandu",
    "Asia/Kolkata": "Asia/Calcutta", "Asia/Yangon": "Asia/Rangoon",
    "Atlantic/Faroe": "Atlantic/Faeroe", "Europe/Kyiv": "Europe/Kiev",
    "Pacific/Pohnpei": "Pacific/Ponape",
}
for city in ("Buenos_Aires", "Catamarca", "Cordoba", "Jujuy", "Mendoza"):
    aliases["America/Argentina/" + city] = "America/" + city

with ZipFile(inputs / "cities15000.zip") as archive:
    cities = [line.split("\t") for line in archive.read("cities15000.txt").decode().splitlines()]
names = {"12451089": "Obour (El Obour)", "104515": "Makkah (Mecca)",
         "109223": "Madinah (Medina)", "1277333": "Bengaluru (Bangalore)"}
counts = Counter((row[2], row[8]) for row in cities)
regional_counts = Counter((row[2], row[8], row[10]) for row in cities)
# The first line names each Windows time zone once; a city row ends with its zone's number on that line.
rows, zone_numbers = [], {}
for row in sorted(cities, key=lambda r: (-int(r[14]), int(r[0]))):
    code = row[8]
    label = names.get(row[0], row[2])
    if counts[row[2], code] > 1 or code in ("US", "CA", "AU"):
        region = regions.get(code + "." + row[10])
        if region and region != label:
            label += ", " + region
    label += ", " + countries[code]
    if regional_counts[row[2], code, row[10]] > 1:
        label += f" ({float(row[4]):.3f}, {float(row[5]):.3f})"
    zone = zone_numbers.setdefault(zones[aliases.get(row[17], row[17])], len(zone_numbers))
    rows.append("\t".join([row[0], label, code, row[4], row[5], str(zone)]) + "\n")
with (root / "resources" / "prayer-cities.tsv").open("w", encoding="utf-8", newline="\n") as output:
    output.write("\t".join(zone_numbers) + "\n")
    output.writelines(rows)
print(f"Generated {len(cities)} cities")
