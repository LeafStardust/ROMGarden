"""Rebuild the checked-in Windows icons with Python 3 (no build dependency)."""
from pathlib import Path
from struct import pack
from zlib import compress, crc32

COLORS = dict(n="10151f", m="85e0b2", g="197554", y="ffca40")
SPROUT = """
................
....y...........
...yyy..........
....y.......mm..
..........mmmm..
.........mmmmm..
........mmmmmg..
..mmm...mmggg...
..mmmmm.mgg.....
...gmmmm........
....gggm........
.......m........
.......m........
....mmmmmmm.....
................
................
"""
CARTRIDGE = """
................
................
...mmmmmmmmmm...
..mmggggggggmm..
..mmmmmmmmmmmm..
..mmnnnnnnnnmm..
...mnmmnnmmnm...
..mmnnmmmmnnmm..
..mmnnnmnnnnmm..
...mnnnnnnnnm...
..mmmmmmmmmmmm..
..mmnnnnnnnnmm..
..mmnynynynymm..
...mnynynynym...
................
................
"""


def chunk(tag, data):
    return pack(">I", len(data)) + tag + data + pack(">I", crc32(tag + data))


def raster(pattern, size):
    rows = pattern.strip().splitlines()
    assert len(rows) == 16 and all(len(row) == 16 for row in rows)
    pixels = bytearray()
    for y in range(size):
        pixels.append(0)  # PNG filter
        for x in range(size):
            u, v = (x + .5) * 16 / size, (y + .5) * 16 / size
            key = rows[int(v)][int(u)]
            # Only the rounded tile edge is antialiased. Keep the mark sharp.
            alpha = 255
            if key == ".":
                key = "n"
                dx, dy = max(0, abs(u - 8) - 5), max(0, abs(v - 8) - 5)
                alpha = round(255 * min(1, max(0, .5 + (3 - (dx*dx + dy*dy)**.5) * size / 16)))
            pixels.extend(bytes.fromhex(COLORS[key]))
            pixels.append(alpha)
    header = pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", compress(pixels, 9)) + chunk(b"IEND", b""))


def write_icon(name, pattern):
    sizes = (16, 24, 32, 48, 64, 128, 256)
    directory = pack("<HHH", 0, 1, len(sizes))
    data = bytearray()
    for size in sizes:
        png = raster(pattern, size)
        offset = 6 + 16 * len(sizes) + len(data)
        directory += pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(png), offset)
        data.extend(png)
    Path(__file__).with_name(name).write_bytes(directory + data)


if __name__ == "__main__":
    write_icon("library.ico", SPROUT)
    write_icon("player.ico", CARTRIDGE)
