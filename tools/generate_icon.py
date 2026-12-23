"""Make every copy of the Perch logo from resources/logo.svg, which is drawn in VectorCraft.

Writes resources/app.ico, src/presentation/logo_path.h, website/images/bird.svg and the
large bird on both website pages. No image or package dependencies.
"""
from functools import lru_cache
from pathlib import Path
import re
import struct
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
SHAPES = {item.get('id'): item for item in ET.parse(ROOT/'resources/logo.svg').getroot().iter() if item.get('d')}
MINT, CHARCOAL = (128, 229, 197), (16, 23, 25)


def curve(name):
    """Points on a 100 x 100 square: a start, then control, control, end for each curve."""
    points = []
    for op, body in re.findall(r'([MLCZ])([^MLCZ]*)', SHAPES[name].get('d')):
        values = [float(v) for v in re.findall(r'-?[\d.]+', body)]
        pairs = list(zip(values[::2], values[1::2]))
        points += [points[-1], *pairs, *pairs] if op == 'L' else pairs
    return points


BIRD, NOTCH, WING = curve('bird'), curve('notch'), curve('wing')
_eye = curve('eye')
EYE = (sum(p[0] for p in _eye[:-1:6])/2, _eye[0][1], abs(_eye[0][0]-_eye[6][0])/2)
WING_WIDTH = float(SHAPES['wing'].get('stroke-width'))


def flatten(points, steps=24):
    out = [points[0]]
    for i in range(0, len(points)-1, 3):
        (x, y), a, b, c = points[i:i+4]
        for k in range(1, steps+1):
            t, u = k/steps, 1-k/steps
            out.append(tuple(u**3*p+3*u*u*t*q+3*u*t*t*r+t**3*s for p, q, r, s in zip((x, y), a, b, c)))
    return tuple(out)


BIRD_POINTS, NOTCH_POINTS, WING_POINTS = flatten(BIRD), flatten(NOTCH), flatten(WING)


@lru_cache(maxsize=None)
def crossings(points, y):
    """Where the shape's edge crosses this height, so a row of samples works it out once."""
    return [(bx-ax)*(y-ay)/(by-ay)+ax for (ax, ay), (bx, by) in zip(points, points[1:]+points[:1]) if (ay > y) != (by > y)]


WING_BOX = (min(p[0] for p in WING_POINTS)-WING_WIDTH, max(p[0] for p in WING_POINTS)+WING_WIDTH,
            min(p[1] for p in WING_POINTS)-WING_WIDTH, max(p[1] for p in WING_POINTS)+WING_WIDTH)


def inside(points, x, y):
    return sum(x < at for at in crossings(points, y)) % 2 == 1


def distance(x, y, ax, ay, bx, by):
    length = (bx-ax)**2+(by-ay)**2
    t = max(0, min(1, ((x-ax)*(bx-ax)+(y-ay)*(by-ay))/length)) if length else 0
    return ((x-ax-t*(bx-ax))**2+(y-ay-t*(by-ay))**2)**.5


def marked(x, y, size):
    """True where the logo is drawn. Small sizes drop the wing and enlarge the eye."""
    if inside(NOTCH_POINTS, x, y):
        return True
    if not inside(BIRD_POINTS, x, y):
        return False
    if (x-EYE[0])**2+(y-EYE[1])**2 < (EYE[2] if size > 24 else 7)**2:
        return False
    if size < 40 or not WING_BOX[0] < x < WING_BOX[1] or not WING_BOX[2] < y < WING_BOX[3]:
        return True
    return min(distance(x, y, *a, *b) for a, b in zip(WING_POINTS, WING_POINTS[1:])) > WING_WIDTH/2


def pixels(size, samples=5):
    """RGBA rows from the top."""
    margin = .14 if size > 24 else .1
    rows = []
    for y in range(size):
        row = []
        for x in range(size):
            total = [0, 0, 0, 0]
            for sy in range(samples):
                for sx in range(samples):
                    xx, yy = (x+(sx+.5)/samples)/size, (y+(sy+.5)/samples)/size
                    dx, dy = max(abs(xx-.5)-.28, 0), max(abs(yy-.5)-.28, 0)
                    if dx*dx+dy*dy > .22*.22:
                        continue
                    scale = 1-2*margin
                    c = MINT if marked(100*(xx-margin)/scale, 100*(yy-margin+.02)/scale, size) else CHARCOAL
                    for i in range(3):
                        total[i] += c[i]
                    total[3] += 1
            count = total[3]
            row.append(tuple(round(v/count) for v in total[:3])+(round(255*count/samples**2),) if count else (0, 0, 0, 0))
        rows.append(row)
    return rows


def icon_image(size):
    data = b''.join(bytes((b, g, r, a)) for row in reversed(pixels(size)) for r, g, b, a in row)
    mask = bytes(((size+31)//32)*4*size)
    return struct.pack('<IiiHHIIiiII', 40, size, size*2, 1, 32, 0, len(data)+len(mask), 0, 0, 0, 0)+data+mask


def write_icon():
    sizes = (16, 20, 24, 32, 40, 48, 64, 128)
    images = [icon_image(s) for s in sizes]
    offset = 6+len(images)*16
    directory = bytearray(struct.pack('<HHH', 0, 1, len(images)))
    for size, image in zip(sizes, images):
        directory.extend(struct.pack('<BBBBHHII', size, size, 0, 0, 1, 32, len(image), offset))
        offset += len(image)
    (ROOT/'resources/app.ico').write_bytes(bytes(directory)+b''.join(images))


def write_header():
    def floats(values):
        return ', '.join(f'{v:.5g}f' if '.' in f'{v:.5g}' else f'{v:.5g}.f' for v in values)
    lines = ['// Made by tools/generate_icon.py from resources/logo.svg. Do not edit by hand.', '#pragma once', '',
             'namespace dayapp { namespace ui { namespace logo {', '// Curves on a 100 x 100 square: a start, then control, control, end.']
    for name, points in (('Bird', BIRD), ('Notch', NOTCH), ('Wing', WING)):
        lines.append(f"const float {name}[][2] = {{{', '.join('{'+floats(p)+'}' for p in points)}}};")
    lines += [f'const float Eye[] = {{{floats(EYE)}}}; // center and radius', f'const float WingWidth = {floats([WING_WIDTH])};', '} } }', '']
    (ROOT/'src/presentation/logo_path.h').write_text('\n'.join(lines), encoding='utf-8', newline='\n')


def drawing(foreground, behind):
    d = {name: SHAPES[name].get('d') for name in SHAPES}
    return (f'<path fill="{foreground}" d="{d["bird"]}"/><path fill="{foreground}" d="{d["notch"]}"/>'
            f'<circle cx="{EYE[0]:g}" cy="{EYE[1]:g}" r="{EYE[2]:g}" fill="{behind}"/>'
            f'<path d="{d["wing"]}" fill="none" stroke="{behind}" stroke-width="{WING_WIDTH:g}" stroke-linecap="round"/>')


def write_website():
    (ROOT/'website/images/bird.svg').write_text(
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><rect width="100" height="100" rx="22" fill="#101719"/>'
        f'<g transform="translate(14 12) scale(.72)">{drawing("#80e5c5", "#101719")}</g></svg>\n', encoding='utf-8', newline='\n')
    for name in ('index.html', 'ar/index.html'):
        page = ROOT/'website'/name
        text, count = re.subn(rb'(<svg class="perched" viewBox=")[^"]*("[^>]*>).*?(</svg>)',
                              lambda m: m[1]+b'0 5 100 92'+m[2]+drawing('currentColor', '#9fc6cc').encode()+m[3], page.read_bytes())
        if count != 1:
            raise SystemExit(f'{name}: the large bird was not found')
        page.write_bytes(text)


if __name__ == '__main__':
    write_icon()
    write_header()
    write_website()
    print('Logo written to the app icon, the app and the website.')
