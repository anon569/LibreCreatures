"""Writes strip.bmp: 32 made-up button pictures of 16 x 16 in the 16 colours."""
import struct

COLOURS = [(0, 0, 0), (128, 0, 0), (0, 128, 0), (128, 128, 0), (0, 0, 128),
           (128, 0, 128), (0, 128, 128), (192, 192, 192), (128, 128, 128),
           (255, 0, 0), (0, 255, 0), (255, 255, 0), (0, 0, 255),
           (255, 0, 255), (0, 255, 255), (255, 255, 255)]
BLACK, SILVER, GREY, RED, WHITE = 0, 7, 8, 9, 15
WIDTH, HEIGHT = 32 * 16, 16


def pixel(picture, x, y):
    colour = 1 + picture % 14
    if y == 15:
        return RED  # below the part a button shows
    if x in (0, 15) or y in (0, 14):
        return BLACK
    if x == y or x == 14 - y:
        return BLACK if picture % 2 else colour
    if 5 <= x <= 9 and 5 <= y <= 9:
        return colour
    if y == 2:
        return GREY
    if picture % 3 == 0 and x < 7:
        return WHITE
    return SILVER


rows = b"".join(
    bytes(pixel(x // 16, x % 16, y) << 4 | pixel((x + 1) // 16, (x + 1) % 16, y)
          for x in range(0, WIDTH, 2))
    for y in reversed(range(HEIGHT)))
palette = b"".join(bytes((b, g, r, 0)) for r, g, b in COLOURS)
offset = 14 + 40 + len(palette)
with open("strip.bmp", "wb") as file:
    file.write(b"BM" + struct.pack("<IHHI", offset + len(rows), 0, 0, offset))
    file.write(struct.pack("<IiiHHIIiiII", 40, WIDTH, HEIGHT, 1, 4, 0,
                           len(rows), 2835, 2835, 16, 0))
    file.write(palette + rows)
