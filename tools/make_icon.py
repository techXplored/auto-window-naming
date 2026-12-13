"""Generate the original window icon without graphics packages."""
from pathlib import Path
import struct

images = []
for size in (16, 32, 48):
    pixels = bytearray(size * size * 4)
    def rectangle(left, top, right, bottom, color):
        for y in range(top * size // 32, bottom * size // 32):
            for x in range(left * size // 32, right * size // 32):
                position = ((size - 1 - y) * size + x) * 4
                r, g, b = color
                pixels[position:position + 4] = bytes((b, g, r, 255))
    rectangle(2, 3, 25, 24, (28, 48, 66))
    rectangle(3, 4, 24, 8, (24, 163, 155))
    rectangle(8, 10, 31, 30, (28, 48, 66))
    rectangle(9, 11, 30, 15, (255, 178, 71))
    rectangle(12, 19, 26, 21, (228, 241, 245))
    rectangle(12, 24, 22, 26, (24, 163, 155))
    mask = bytes(((size + 31) // 32) * 4 * size)
    header = struct.pack('<IiiHHIIiiII', 40, size, size * 2, 1, 32, 0, len(pixels), 0, 0, 0, 0)
    images.append((size, header + pixels + mask))
out = bytearray(struct.pack('<HHH', 0, 1, len(images)))
offset = 6 + 16 * len(images)
for size, image in images:
    out.extend(struct.pack('<BBBBHHII', size, size, 0, 0, 1, 32, len(image), offset))
    offset += len(image)
for _, image in images:
    out.extend(image)
destination = Path(__file__).resolve().parents[1] / 'resources/app.ico'
destination.write_bytes(out)
print('Generated resources/app.ico')
