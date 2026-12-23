"""Make every copy of the Perch logo from resources/logo.svg, which is drawn in VectorCraft.

Writes resources/app.ico, src/presentation/logo_path.h and the website's animated bird.
No image or package dependencies.
"""
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
from pathlib import Path
import re
import struct
import xml.etree.ElementTree as ET
import zlib

ROOT = Path(__file__).resolve().parents[1]
SVG = '{http://www.w3.org/2000/svg}'
DRAWING = ET.parse(ROOT/'resources/logo.svg').getroot()
SHAPES = {item.get('id'): item for item in DRAWING.iter() if item.get('id') in ('tile', 'farwing', 'perch', 'body', 'wing', 'eye')}
PATHS = ('tile', 'farwing', 'perch', 'body', 'wing')  # back to front; the eye is a circle on top
# The square around the bird and its perch, used where there is no tile: center x, center y, side.
MARK = (49.2, 47.4, 72)
# Up to 24 pixels the bird fills more of the tile and has a larger eye.
SMALL, SMALL_ZOOM, SMALL_EYE = 24, 1.18, 4.4


def rgb(text):
    return tuple(int(text[i:i+2], 16) for i in (1, 3, 5))


def curve(name):
    """Points on a 100 x 100 square: a start, then control, control, end for each curve."""
    points = []
    for op, body in re.findall(r'([MLCZ])([^MLCZ]*)', SHAPES[name].get('d')):
        values = [float(v) for v in re.findall(r'-?[\d.]+', body)]
        pairs = list(zip(values[::2], values[1::2]))
        points += [points[-1], *pairs, *pairs] if op == 'L' else pairs
    return points


def gradient(name):
    """Start x, y, end x, y, first color, last color."""
    at = re.fullmatch(r'url\(#(.+)\)', SHAPES[name].get('fill'))[1]
    item = next(g for g in DRAWING.iter(SVG+'linearGradient') if g.get('id') == at)
    first, last = (rgb(stop.get('stop-color')) for stop in item)
    return (*(float(item.get(k)) for k in ('x1', 'y1', 'x2', 'y2')), first, last)


CURVES = {name: curve(name) for name in PATHS}
PAINTS = {name: gradient(name) for name in PATHS}
EYE = tuple(float(SHAPES['eye'].get(k)) for k in ('cx', 'cy', 'r'))
EYE_COLOR = rgb(SHAPES['eye'].get('fill'))


def flatten(points, steps=24):
    out = [points[0]]
    for i in range(0, len(points)-1, 3):
        (x, y), a, b, c = points[i:i+4]
        for k in range(1, steps+1):
            t, u = k/steps, 1-k/steps
            out.append(tuple(u**3*p+3*u*u*t*q+3*u*t*t*r+t**3*s for p, q, r, s in zip((x, y), a, b, c)))
    return tuple(out)


FLAT = {name: flatten(CURVES[name]) for name in PATHS}


@lru_cache(maxsize=None)
def crossings(name, y):
    """Where the shape's edge crosses this height, so a row of samples works it out once."""
    points = FLAT[name]
    return [(bx-ax)*(y-ay)/(by-ay)+ax for (ax, ay), (bx, by) in zip(points, points[1:]+points[:1]) if (ay > y) != (by > y)]


def inside(name, x, y):
    return sum(x < at for at in crossings(name, y)) % 2 == 1


def shade(name, x, y):
    ax, ay, bx, by, first, last = PAINTS[name]
    t = max(0, min(1, ((x-ax)*(bx-ax)+(y-ay)*(by-ay))/((bx-ax)**2+(by-ay)**2)))
    return tuple(a+(b-a)*t for a, b in zip(first, last))


def sample(x, y, small):
    """The color at a point of the tile, or None outside it."""
    if not inside('tile', x, y):
        return None
    zoom = SMALL_ZOOM if small else 1
    mx, my = MARK[0]+(x-MARK[0])/zoom, MARK[1]+(y-MARK[1])/zoom
    if (mx-EYE[0])**2+(my-EYE[1])**2 < (SMALL_EYE if small else EYE[2])**2:
        return EYE_COLOR
    for name in reversed(PATHS[1:]):
        if inside(name, mx, my):
            return shade(name, mx, my)
    return shade('tile', x, y)


def pixels(size):
    """RGBA rows from the top."""
    samples = 8 if size <= 48 else 4
    rows = []
    for y in range(size):
        row = []
        for x in range(size):
            found = [sample(100*(x+(sx+.5)/samples)/size, 100*(y+(sy+.5)/samples)/size, size <= SMALL)
                     for sy in range(samples) for sx in range(samples)]
            found = [c for c in found if c]
            row.append((*(round(sum(c[i] for c in found)/len(found)) for i in range(3)), round(255*len(found)/samples**2)) if found else (0, 0, 0, 0))
        crossings.cache_clear()
        rows.append(row)
    return rows


def icon_image(size):
    rows = pixels(size)
    if size == 256:  # Windows expects the largest size as a PNG
        def chunk(kind, body):
            return struct.pack('>I', len(body))+kind+body+struct.pack('>I', zlib.crc32(kind+body))
        raw = b''.join(b'\0'+b''.join(bytes(p) for p in row) for row in rows)
        return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', struct.pack('>IIBBBBB', size, size, 8, 6, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 9))+chunk(b'IEND', b''))
    data = b''.join(bytes((b, g, r, a)) for row in reversed(rows) for r, g, b, a in row)
    mask = bytes(((size+31)//32)*4*size)
    return struct.pack('<IiiHHIIiiII', 40, size, size*2, 1, 32, 0, len(data)+len(mask), 0, 0, 0, 0)+data+mask


def write_icon():
    sizes = (16, 20, 24, 32, 40, 48, 64, 128, 256)
    with ProcessPoolExecutor(4) as pool:
        images = list(pool.map(icon_image, reversed(sizes)))[::-1]  # the largest takes longest
    offset = 6+len(images)*16
    directory = bytearray(struct.pack('<HHH', 0, 1, len(images)))
    for size, image in zip(sizes, images):
        directory.extend(struct.pack('<BBBBHHII', size % 256, size % 256, 0, 0, 1, 32, len(image), offset))
        offset += len(image)
    (ROOT/'resources/app.ico').write_bytes(bytes(directory)+b''.join(images))


def write_header():
    def floats(values):
        return ', '.join(f'{v:.5g}f' if '.' in f'{v:.5g}' else f'{v:.5g}.f' for v in values)
    lines = ['// Made by tools/generate_icon.py from resources/logo.svg. Do not edit by hand.', '#pragma once', '',
             'namespace dayapp { namespace ui { namespace logo {', '// Curves on a 100 x 100 square: a start, then control, control, end.']
    for name in PATHS:
        lines.append(f"const float {name.capitalize()}[][2] = {{{', '.join('{'+floats(p)+'}' for p in CURVES[name])}}};")
    lines.append('// A gradient from one point to another.')
    lines.append('struct Paint { float x1, y1, x2, y2; COLORREF first, last; };')
    for name in PATHS:
        *at, first, last = PAINTS[name]
        colors = ', '.join(f'RGB({", ".join(map(str, c))})' for c in (first, last))
        lines.append(f'const Paint {name.capitalize()}Paint = {{{floats(at)}, {colors}}};')
    lines += [f'const float Eye[] = {{{floats(EYE)}}}; // center and radius', f'const COLORREF EyeColor = RGB({", ".join(map(str, EYE_COLOR))});',
              f'const float Mark[] = {{{floats(MARK)}}}; // the square around the bird: center and side',
              f'const int Small = {SMALL}; // pixels', f'const float SmallZoom = {floats([SMALL_ZOOM])}, SmallEye = {floats([SMALL_EYE])};', '} } }', '']
    (ROOT/'src/presentation/logo_path.h').write_text('\n'.join(lines), encoding='utf-8', newline='\n')


# The same flight as src/presentation/logo.cpp: two wing beats, a hop, a light along the perch, a blink, then rest.
MOTION = '''<style>
.bird,.wing,.farwing,.light,.eye{animation:4.2s infinite}
.bird{animation-name:hop}.wing,.farwing{transform-origin:56px 54px;animation-name:beat}.farwing{animation-name:farbeat}
.light{opacity:0;animation-name:light}.eye{transform-origin:64.2px 34.8px;animation-name:blink}
@keyframes hop{0%,21.4%,to{transform:none;animation-timing-function:ease-in-out}10.7%{transform:translateY(-4px);animation-timing-function:ease-in-out}}
@keyframes beat{0%,10.7%,21.4%,to{transform:none;animation-timing-function:ease-in-out}5.4%,16.1%{transform:rotate(-34deg) scale(.65);animation-timing-function:ease-in-out}}
@keyframes farbeat{0%,10.7%,21.4%,to{transform:none;animation-timing-function:ease-in-out}5.4%,16.1%{transform:rotate(-20deg) scale(.7);animation-timing-function:ease-in-out}}
@keyframes light{0%,17.8%{transform:none;opacity:0}23%,31%{opacity:.9}35.7%,to{transform:translateX(44px);opacity:0}}
@keyframes blink{0%,28%,31.6%,to{transform:none}29.8%{transform:scaleY(.1)}}
@media(prefers-reduced-motion:reduce){.bird,.wing,.farwing,.light,.eye{animation:none}}
</style>'''


def write_website():
    def fill(name):
        *at, first, last = PAINTS[name]
        stops = ''.join(f'<stop offset="{i}" stop-color="#{bytes(c).hex()}"/>' for i, c in enumerate((first, last)))
        return f'<linearGradient id="{name}" gradientUnits="userSpaceOnUse" ' + ' '.join(f'{k}="{v:g}"' for k, v in zip(('x1', 'y1', 'x2', 'y2'), at)) + f'>{stops}</linearGradient>'
    def path(name):
        return f'<path class="{name}" fill="url(#{name})" d="{SHAPES[name].get("d")}"/>'
    paints = '<defs>'+''.join(map(fill, PATHS))+f'<clipPath id="rail"><path d="{SHAPES["perch"].get("d")}"/></clipPath></defs>'
    mark = (path('perch')+'<g clip-path="url(#rail)"><rect class="light" x="20" y="76" width="16" height="6" rx="3" fill="#fff"/></g>'
            f'<g class="bird">{path("farwing")}{path("body")}{path("wing")}'
            f'<circle class="eye" cx="{EYE[0]:g}" cy="{EYE[1]:g}" r="{EYE[2]:g}" fill="#{bytes(EYE_COLOR).hex()}"/></g>')
    (ROOT/'website/images/bird.svg').write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100">{MOTION}{paints}{path("tile")}{mark}</svg>\n', encoding='utf-8', newline='\n')


if __name__ == '__main__':
    write_icon()
    write_header()
    write_website()
    print('Logo written to the app icon, the app and the website.')
