"""Generate the app icon: a small bird on a perch. No image or package dependencies.

The same shape is drawn by brandMark in src/presentation/theme.h. Change both together.
"""
from pathlib import Path
import struct

# Unit coordinates, y pointing down. Start point, then cubic curves (control, control, end).
BODY = [(.04, .60), [(.22, .55), (.31, .14), (.62, .14)], [(.74, .14), (.82, .21), (.84, .31)],
        [(.88, .34), (.92, .36), (.97, .39)], [(.92, .42), (.88, .44), (.84, .45)],
        [(.83, .66), (.67, .80), (.47, .80)], [(.29, .80), (.14, .73), (.04, .60)]]
EYE = (.665, .325, .048)
WING = [(.30, .55), [(.40, .68), (.56, .64), (.60, .50)]]
PERCH = (.14, .905, .86, .905)
MINT, CHARCOAL = (128, 229, 197), (16, 23, 25)


def flatten(shape, steps=24):
    points = [shape[0]]
    for a, b, c in shape[1:]:
        x, y = points[-1]
        for i in range(1, steps+1):
            t, u = i/steps, 1-i/steps
            points.append(tuple(u**3*p+3*u*u*t*q+3*u*t*t*r+t**3*s for p, q, r, s in zip((x, y), a, b, c)))
    return points


BODY_POINTS, WING_POINTS = flatten(BODY), flatten(WING)


def inside(points, x, y):
    result = False
    for (ax, ay), (bx, by) in zip(points, points[1:]+points[:1]):
        if (ay > y) != (by > y) and x < (bx-ax)*(y-ay)/(by-ay)+ax:
            result = not result
    return result


def distance(x, y, ax, ay, bx, by):
    length = (bx-ax)**2+(by-ay)**2
    t = max(0, min(1, ((x-ax)*(bx-ax)+(y-ay)*(by-ay))/length)) if length else 0
    return ((x-ax-t*(bx-ax))**2+(y-ay-t*(by-ay))**2)**.5


def marked(x, y, size):
    """True where the mark is drawn. Small sizes drop the wing and thicken the perch."""
    bar = .045 if size > 24 else .06
    if distance(x, y, *PERCH) < bar:
        return True
    if not inside(BODY_POINTS, x, y):
        return False
    if (x-EYE[0])**2+(y-EYE[1])**2 < (EYE[2] if size > 24 else .07)**2:
        return False
    return size < 40 or min(distance(x, y, *a, *b) for a, b in zip(WING_POINTS, WING_POINTS[1:])) > .02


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
                    c = MINT if marked((xx-margin)/scale, (yy-margin+.01)/scale, size) else CHARCOAL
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


if __name__ == '__main__':
    sizes = (16, 20, 24, 32, 40, 48, 64, 128)
    images = [icon_image(s) for s in sizes]
    offset = 6+len(images)*16
    directory = bytearray(struct.pack('<HHH', 0, 1, len(images)))
    for size, image in zip(sizes, images):
        directory.extend(struct.pack('<BBBBHHII', size, size, 0, 0, 1, 32, len(image), offset))
        offset += len(image)
    output = Path(__file__).resolve().parents[1]/'resources'/'app.ico'
    output.write_bytes(bytes(directory)+b''.join(images))
    print(output)
