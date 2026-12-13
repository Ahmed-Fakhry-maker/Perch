"""Generate the app's geometric ring and check; no image or package dependencies."""
from pathlib import Path
import math
import struct


def distance_to_segment(x, y, ax, ay, bx, by):
    t = max(0, min(1, ((x-ax)*(bx-ax)+(y-ay)*(by-ay))/((bx-ax)**2+(by-ay)**2)))
    return math.hypot(x-ax-t*(bx-ax), y-ay-t*(by-ay))


def icon_image(size):
    pixels = bytearray()
    for y in reversed(range(size)):
        for x in range(size):
            channels = [0, 0, 0, 0]
            samples = 4
            for sy in range(samples):
                for sx in range(samples):
                    xx, yy = (x+(sx+.5)/samples)/size, (y+(sy+.5)/samples)/size
                    dx, dy = max(abs(xx-.5)-.28, 0), max(abs(yy-.5)-.28, 0)
                    inside = dx*dx+dy*dy <= .19*.19
                    stroke = .045 if size > 24 else .06
                    check = min(distance_to_segment(xx, yy, .37, .49, .48, .60),
                                distance_to_segment(xx, yy, .48, .60, .77, .28)) < stroke
                    angle = math.degrees(math.atan2(yy-.52, xx-.48)) % 360
                    ring = abs(math.hypot(xx-.48, yy-.52)-.28) < stroke and not (angle > 292 or angle < 8)
                    c = (128, 229, 197, 255) if (check or ring) and inside else (16, 23, 25, 255) if inside else (0, 0, 0, 0)
                    for i in range(4):
                        channels[i] += c[i]
            red, green, blue, alpha = (round(c/(samples*samples)) for c in channels)
            if alpha:
                red, green, blue = (min(255, round(c*255/alpha)) for c in (red, green, blue))
            pixels.extend((blue, green, red, alpha))
    mask = bytes(((size+31)//32)*4*size)
    header = struct.pack('<IiiHHIIiiII', 40, size, size*2, 1, 32, 0, len(pixels)+len(mask), 0, 0, 0, 0)
    return header+pixels+mask


sizes = (16, 24, 32, 48, 64, 128)
images = [icon_image(s) for s in sizes]
offset = 6+len(images)*16
directory = bytearray(struct.pack('<HHH', 0, 1, len(images)))
for size, image in zip(sizes, images):
    directory.extend(struct.pack('<BBBBHHII', size, size, 0, 0, 1, 32, len(image), offset))
    offset += len(image)
output = Path(__file__).resolve().parents[1]/'resources'/'app.ico'
output.write_bytes(bytes(directory)+b''.join(images))
print(output)
