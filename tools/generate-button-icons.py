"""Turn resources/icons/*.svg into src/presentation/icon_paths.h.

The icons are drawn in VectorCraft (https://github.com/storytold/vectorcraft) on a
24 x 24 artboard. Edit an SVG there, export it over the old file and run this again.
Each path is one of three kinds: a 2-unit stroke, a solid fill, or a soft tint
(a fill with opacity). Colors in the file are ignored, because Perch supplies them.
"""
import re
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SVG = "{http://www.w3.org/2000/svg}"
POINTS = {"M": 1, "L": 1, "C": 3, "Z": 0}


def shapes(file):
    root = ET.parse(file).getroot()
    if root.get("viewBox") != "0 0 24 24":
        raise SystemExit(f"{file.name}: the artboard must be 24 x 24")
    for item in root.iter():
        if item.tag in (SVG + "svg", SVG + "g", SVG + "title"):
            if item.get("transform"):
                raise SystemExit(f"{file.name}: expand transforms before exporting")
            continue
        if item.tag != SVG + "path" or item.get("transform"):
            raise SystemExit(f"{file.name}: only plain paths are supported, found {item.tag}")
        if item.get("stroke", "none") != "none":
            if item.get("stroke-width") != "2":
                raise SystemExit(f"{file.name}: strokes must be 2 units wide")
            kind = "Line"
        else:
            kind = "Tint" if float(item.get("opacity", 1)) < 1 else "Solid"
        yield kind, item.get("d")


def encode(name, d):
    tokens = re.findall(r"[A-Za-z]|-?\d*\.?\d+", d)
    out, i = [], 0
    while i < len(tokens):
        op = tokens[i]
        if op not in POINTS:
            raise SystemExit(f"{name}: unsupported path command {op}")
        count = POINTS[op] * 2
        values = [round(float(v) * 100) for v in tokens[i + 1:i + 1 + count]]
        if len(values) != count or any(not 0 <= v <= 2400 for v in values):
            raise SystemExit(f"{name}: a point is missing or outside the artboard")
        out += [op, *map(str, values)]
        i += 1 + count
    return out


def main():
    files = sorted((ROOT / "resources/icons").glob("*.svg"))
    lines = [
        "// Made by tools/generate-button-icons.py from resources/icons/*.svg. Do not edit by hand.",
        "#pragma once",
        '#include "theme.h"',
        "",
        "namespace dayapp { namespace ui { namespace paths {",
        "// Commands are negative and coordinates are hundredths of a unit on a 24 x 24 grid.",
        "enum : short { End = -1, Tint = -2, Solid = -3, Line = -4, M = -5, L = -6, C = -7, Z = -8 };",
    ]
    cases = []
    for file in files:
        kind_name = "".join(part.title() for part in file.stem.split("-"))
        data = []
        for kind, d in shapes(file):
            data += [kind, *encode(file.name, d)]
        lines.append(f"const short {kind_name}Path[] = {{{','.join(data + ['End'])}}};")
        cases.append(f"    case Icon::{kind_name}: return {kind_name}Path;")
    lines += ["inline const short* find(Icon kind) {", "    switch (kind) {", *cases, "    }", "    return nullptr;", "}", "} } }", ""]
    (ROOT / "src/presentation/icon_paths.h").write_text("\n".join(lines), encoding="utf-8", newline="\n")
    print(f"{len(files)} icons")


if __name__ == "__main__":
    main()
