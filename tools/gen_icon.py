#!/usr/bin/env python3
"""Draw the app icon and write src/app.ico plus a preview PNG."""

import struct
import zlib
from pathlib import Path

TEAL = (13, 122, 114, 255)
TEAL_DARK = (10, 90, 86, 255)
WHITE = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)


def new(size):
    return [[CLEAR for _ in range(size)] for _ in range(size)]


def inside_round(x, y, size, radius, margin):
    left = margin
    top = margin
    right = size - margin - 1
    bottom = size - margin - 1
    if x < left or y < top or x > right or y > bottom:
        return False
    cx = left + radius if x < left + radius else right - radius if x > right - radius else x
    cy = top + radius if y < top + radius else bottom - radius if y > bottom - radius else y
    dx = x - cx
    dy = y - cy
    return dx * dx + dy * dy <= radius * radius + 0.2


def stamp(pix, x, y, color):
    size = len(pix)
    ix = int(round(x))
    iy = int(round(y))
    if 0 <= ix < size and 0 <= iy < size and pix[iy][ix][3] > 0:
        pix[iy][ix] = color


def disk(pix, x, y, rad, color):
    r = int(rad) + 1
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if dx * dx + dy * dy <= rad * rad:
                stamp(pix, x + dx, y + dy, color)


def stroke(pix, x0, y0, x1, y1, rad, color):
    steps = int(max(abs(x1 - x0), abs(y1 - y0), 1) * 2)
    for i in range(steps + 1):
        t = i / steps
        disk(pix, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, rad, color)


def draw(size):
    pix = new(size)
    margin = max(0, size // 32)
    radius = max(2, size // 5)
    for y in range(size):
        for x in range(size):
            if inside_round(x, y, size, radius, margin):
                # Slightly darker along the bottom so the tile is not flat.
                shade = TEAL if y < size * 0.72 else TEAL_DARK
                pix[y][x] = shade
    thick = max(1.15, size / 14.5)
    s = float(size)

    def brace(cx, direction):
        # direction -1 draws "{", +1 draws "}".
        top = s * 0.26
        bot = s * 0.74
        mid = s * 0.50
        arm = s * 0.11 * direction
        nose = s * 0.07 * direction
        stroke(pix, cx + arm, top, cx, top + s * 0.07, thick, WHITE)
        stroke(pix, cx, top + s * 0.07, cx, mid - s * 0.05, thick, WHITE)
        stroke(pix, cx, mid - s * 0.05, cx - nose, mid, thick, WHITE)
        stroke(pix, cx - nose, mid, cx, mid + s * 0.05, thick, WHITE)
        stroke(pix, cx, mid + s * 0.05, cx, bot - s * 0.07, thick, WHITE)
        stroke(pix, cx, bot - s * 0.07, cx + arm, bot, thick, WHITE)

    brace(s * 0.36, -1)
    brace(s * 0.64, 1)
    return pix


def png_bytes(pix):
    size = len(pix)
    raw = bytearray()
    for row in pix:
        raw.append(0)
        for r, g, b, a in row:
            raw.extend((r, g, b, a))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")


def dib_image(pix):
    size = len(pix)
    xor_rows = []
    for y in range(size - 1, -1, -1):
        row = bytearray()
        for r, g, b, a in pix[y]:
            row.extend((b, g, r, a))
        xor_rows.append(bytes(row))
    xor_bmp = b"".join(xor_rows)
    stride = ((size + 31) // 32) * 4
    mask = bytearray()
    for y in range(size - 1, -1, -1):
        row = bytearray(stride)
        for x in range(size):
            if pix[y][x][3] < 128:
                row[x // 8] |= 0x80 >> (x % 8)
        mask.extend(row)
    header = struct.pack("<IIIHHIIIIII", 40, size, size * 2, 1, 32, 0, len(xor_bmp) + len(mask), 0, 0, 0, 0)
    return header + xor_bmp + bytes(mask)


def write_ico(path, images):
    count = len(images)
    header = struct.pack("<HHH", 0, 1, count)
    offset = 6 + 16 * count
    entries = b""
    blobs = []
    for size, blob in images:
        entries += struct.pack("<BBBBHHII", size if size < 256 else 0, size if size < 256 else 0, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
        blobs.append(blob)
    path.write_bytes(header + entries + b"".join(blobs))


def main():
    root = Path(__file__).resolve().parents[1]
    sizes = [16, 24, 32, 48, 64, 256]
    images = []
    preview = root / "tools"
    preview.mkdir(exist_ok=True)
    for size in sizes:
        pix = draw(size)
        images.append((size, dib_image(pix)))
        if size in (16, 32, 48):
            (preview / f"icon-{size}.png").write_bytes(png_bytes(pix))
    write_ico(root / "src" / "app.ico", images)
    print(f"wrote {root / 'src' / 'app.ico'}")


if __name__ == "__main__":
    main()
