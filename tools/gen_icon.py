#!/usr/bin/env python3
"""Draw the Mytools icon and write src/app.ico.

The mark is a teal rounded square with a white pair of braces. Each size is
drawn on its own pixel grid: the 16px master is scaled by an integer when that
lands on a whole number of pixels, and the in-between DPI sizes are hinted by
hand. Edges of the braces stay solid instead of being resampled. The tile
corners are the only anti-aliased part. Every size Windows asks for on a
typical DPI step is included, so the shell does not have to scale a jagged
bitmap.
"""

import math
import struct
import zlib
from pathlib import Path

TEAL = (13, 122, 114)
TEAL_DARK = (10, 90, 86)

# 16px master. Vertically symmetric around the icon center, 2px stroke.
MASK_16 = (
    "................",
    "................",
    "................",
    "....##....##....",
    "...##......##...",
    "...##......##...",
    "..##........##..",
    ".##..........##.",
    ".##..........##.",
    "..##........##..",
    "...##......##...",
    "...##......##...",
    "....##....##....",
    "................",
    "................",
    "................",
)

# Upper half of sizes that are not an integer multiple of 16.
# (row, left edge, stroke). The lower half and the right brace are mirrored.
HAND = {
    20: (
        (4, 6, 2),
        (5, 5, 2),
        (6, 5, 2),
        (7, 4, 2),
        (8, 3, 2),
        (9, 3, 2),
    ),
    24: (
        (5, 6, 3),
        (6, 5, 3),
        (7, 4, 3),
        (8, 4, 3),
        (9, 4, 3),
        (10, 3, 3),
        (11, 2, 3),
    ),
    28: (
        (6, 8, 3),
        (7, 6, 3),
        (8, 6, 3),
        (9, 5, 3),
        (10, 5, 3),
        (11, 4, 3),
        (12, 3, 3),
        (13, 3, 3),
    ),
    30: (
        (6, 8, 3),
        (7, 7, 3),
        (8, 6, 3),
        (9, 6, 3),
        (10, 6, 3),
        (11, 5, 3),
        (12, 4, 3),
        (13, 3, 3),
        (14, 3, 3),
    ),
    36: (
        (7, 10, 4),
        (8, 8, 4),
        (9, 8, 4),
        (10, 7, 4),
        (11, 7, 4),
        (12, 7, 4),
        (13, 6, 4),
        (14, 5, 4),
        (15, 4, 4),
        (16, 3, 4),
        (17, 3, 4),
    ),
    40: (
        (8, 11, 4),
        (9, 9, 4),
        (10, 9, 4),
        (11, 8, 4),
        (12, 8, 4),
        (13, 8, 4),
        (14, 7, 4),
        (15, 6, 4),
        (16, 5, 4),
        (17, 4, 4),
        (18, 4, 4),
        (19, 4, 4),
    ),
    42: (
        (8, 12, 5),
        (9, 10, 5),
        (10, 9, 5),
        (11, 9, 5),
        (12, 8, 5),
        (13, 8, 5),
        (14, 8, 5),
        (15, 7, 5),
        (16, 6, 5),
        (17, 5, 5),
        (18, 4, 5),
        (19, 4, 5),
        (20, 4, 5),
    ),
}

# Sizes the shell actually requests: caption, taskbar, shortcuts, and the
# same targets at 125%, 150%, 175%, and 200% DPI, plus the 256 master.
SIZES = (16, 20, 24, 28, 30, 32, 36, 40, 42, 48, 64, 96, 128, 256)


def lin(channel):
    x = channel / 255.0
    if x <= 0.04045:
        return x / 12.92
    return ((x + 0.055) / 1.055) ** 2.4


def srgb(channel):
    if channel <= 0.0031308:
        x = 12.92 * channel
    else:
        x = 1.055 * (channel ** (1.0 / 2.4)) - 0.055
    return max(0, min(255, int(round(x * 255))))


TEAL_L = tuple(lin(c) for c in TEAL)
DARK_L = tuple(lin(c) for c in TEAL_DARK)


def mask_from_rows(rows):
    return [[1 if ch == "#" else 0 for ch in row] for row in rows]


def expand_upper(size, spans):
    mask = [[0] * size for _ in range(size)]

    def paint(y, x, width):
        if y < 0 or y >= size:
            return
        for i in range(width):
            left = x + i
            right = size - 1 - left
            if 0 <= left < size:
                mask[y][left] = 1
            if 0 <= right < size:
                mask[y][right] = 1

    for y, x, width in spans:
        paint(y, x, width)
        paint(size - 1 - y, x, width)
    return mask


def scale_mask(mask, factor):
    height = len(mask)
    width = len(mask[0])
    out = [[0] * (width * factor) for _ in range(height * factor)]
    for y in range(height):
        for x in range(width):
            if not mask[y][x]:
                continue
            for dy in range(factor):
                for dx in range(factor):
                    out[y * factor + dy][x * factor + dx] = 1
    return out


def glyph_mask(size):
    if size == 16:
        return mask_from_rows(MASK_16)
    if size in HAND:
        return expand_upper(size, HAND[size])
    if size % 16 == 0:
        return scale_mask(mask_from_rows(MASK_16), size // 16)
    raise ValueError("no hinted glyph for size %s" % size)


def sd_round_rect(px, py, size, radius, bleed):
    # bleed extends the flat edges past the bitmap so those pixels stay solid.
    # Only the corner curve falls inside the image and gets anti-aliased.
    half = size / 2.0 + bleed
    radius = min(radius, size * 0.5)
    qx = abs(px - size / 2.0) - (half - radius)
    qy = abs(py - size / 2.0) - (half - radius)
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    inside = min(max(qx, qy), 0.0)
    return outside + inside - radius


def coverage(sd, edge):
    return max(0.0, min(1.0, 0.5 - sd / edge))


def render(size):
    """Crisp brace pixels over a softly rounded teal tile."""
    mask = glyph_mask(size)
    radius = size * 0.22
    bleed = 0.6
    edge = 0.7
    samples = 4
    pix = []
    for y in range(size):
        row = []
        for x in range(size):
            cover = 0.0
            red = green = blue = 0.0
            n = samples * samples
            for sy in range(samples):
                for sx in range(samples):
                    px = x + (sx + 0.5) / samples
                    py = y + (sy + 0.5) / samples
                    tile = coverage(sd_round_rect(px, py, size, radius, bleed), edge)
                    # Gentle shade toward the bottom. No hard band through the glyph.
                    t = (py / size) ** 2 * 0.9
                    cr = TEAL_L[0] * (1 - t) + DARK_L[0] * t
                    cg = TEAL_L[1] * (1 - t) + DARK_L[1] * t
                    cb = TEAL_L[2] * (1 - t) + DARK_L[2] * t
                    cover += tile
                    red += cr * tile
                    green += cg * tile
                    blue += cb * tile
            cover /= n
            if cover < 1.0 / 255.0:
                row.append((0, 0, 0, 0))
                continue
            if mask[y][x]:
                # Solid white. Alpha follows the tile so a corner never sticks out.
                row.append((255, 255, 255, max(0, min(255, int(round(cover * 255))))))
                continue
            row.append((
                srgb(red / n / cover),
                srgb(green / n / cover),
                srgb(blue / n / cover),
                max(0, min(255, int(round(cover * 255)))),
            ))
        pix.append(row)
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
        entries += struct.pack(
            "<BBBBHHII",
            size if size < 256 else 0,
            size if size < 256 else 0,
            0,
            0,
            1,
            32,
            len(blob),
            offset,
        )
        offset += len(blob)
        blobs.append(blob)
    path.write_bytes(header + entries + b"".join(blobs))


def main():
    root = Path(__file__).resolve().parents[1]
    preview = root / "tools"
    preview.mkdir(exist_ok=True)
    images = []
    for size in SIZES:
        pix = render(size)
        images.append((size, dib_image(pix)))
        if size in (16, 24, 32, 48):
            (preview / ("icon-%d.png" % size)).write_bytes(png_bytes(pix))
    write_ico(root / "src" / "app.ico", images)
    print("wrote %s (%d sizes)" % (root / "src" / "app.ico", len(images)))


if __name__ == "__main__":
    main()
