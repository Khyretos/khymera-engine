#!/usr/bin/env python3
"""Draws the 2D demo's art and its normal maps (original, CC0): run it to
remake scripts/*.png. Heights are drawn first; the normal maps are their
slopes (tangent space, green up, as Laigter and most tools write them)."""
import math
import pathlib
import random

from PIL import Image

T = 32  # pixels per tile
OUT = pathlib.Path(__file__).resolve().parent / "scripts"


def normals_from(height, w, h, strength=2.0, mask=None):
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        for x in range(w):
            def hh(i, j):
                i = min(max(i, 0), w - 1)
                j = min(max(j, 0), h - 1)
                return height[j][i]
            dx = (hh(x + 1, y) - hh(x - 1, y)) * strength
            dy = (hh(x, y - 1) - hh(x, y + 1)) * strength  # image y is down, the normal's y up
            n = (-dx, -dy, 1.0)
            l = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2)
            a = 255 if mask is None or mask[y][x] else 0
            px[x, y] = (int((n[0] / l * 0.5 + 0.5) * 255), int((n[1] / l * 0.5 + 0.5) * 255), int((n[2] / l * 0.5 + 0.5) * 255), a)
    return img


def tiles():
    """Cells: 0 brick, 1 ramp up to the right, 2 ramp up to the left, 3 plank, 4 crate, 5 ball, 6 hero, 7 hero walking."""
    cols, rows = 4, 2
    w, h = cols * T, rows * T
    rnd = random.Random(7)
    color = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    cp = color.load()
    height = [[0.0] * w for _ in range(h)]
    mask = [[False] * w for _ in range(h)]

    def put(x, y, rgb, hgt):
        cp[x, y] = rgb + (255,)
        height[y][x] = hgt
        mask[y][x] = True

    def brick(ox, oy, inside):
        for y in range(T):
            for x in range(T):
                if not inside(x, y):
                    continue
                row = y // 8
                bx = (x + (8 if row % 2 else 0)) % 16
                mortar = y % 8 == 0 or bx == 0
                edge = min(y % 8, 8 - y % 8, bx, 16 - bx)
                hgt = 0.0 if mortar else min(edge, 2) / 2.0 + rnd.random() * 0.06
                base = 70 + (row * 13 + (x + (8 if row % 2 else 0)) // 16 * 29) % 30
                c = (40, 38, 44) if mortar else (base + 40, base + 10, base - 10)
                put(ox + x, oy + y, c, hgt)

    brick(0, 0, lambda x, y: True)
    brick(T, 0, lambda x, y: x >= T - 1 - y)          # solid below the line from bottom-left to top-right
    brick(2 * T, 0, lambda x, y: x <= y)              # up to the left
    for y in range(T // 2 - 3, T // 2 + 3):             # a plank across the cell's top half
        for x in range(T):
            grain = 0.3 * math.sin(x * 0.7 + y * 2.1) + (0.0 if y in (T // 2 - 3, T // 2 + 2) else 0.6)
            put(3 * T + x, y - (T // 2 - 3), (150, 105, 60), grain)
    # Crate: planks with a frame and a cross brace.
    for y in range(T):
        for x in range(T):
            frame = x < 4 or x >= T - 4 or y < 4 or y >= T - 4
            brace = abs(x - y) < 3 or abs(x - (T - 1 - y)) < 3
            hgt = 1.0 if frame else 0.7 if brace else 0.3 + 0.1 * math.sin(y * 1.3)
            c = (170, 120, 70) if frame or brace else (130, 90, 50)
            put(x, T + y, c, hgt)
    # Ball: a dome.
    for y in range(T):
        for x in range(T):
            dx, dy = (x - T / 2 + 0.5) / (T / 2), (y - T / 2 + 0.5) / (T / 2)
            r = dx * dx + dy * dy
            if r <= 1.0:
                stripe = (int((dx + 1) * 3) % 2) == 0
                put(T + x, T + y, (200, 60, 60) if stripe else (230, 220, 200), math.sqrt(1.0 - r) * 6.0)
    # Hero: a little round-headed figure, standing and mid-step.
    for cell, step in ((2, 0), (3, 1)):
        ox = cell * T
        for y in range(T):
            for x in range(T):
                hx, hy = (x - 16) / 7.0, (y - 9) / 7.0
                head = hx * hx + hy * hy <= 1.0
                body = 12 <= x <= 20 and 15 <= y <= 25
                legL = 12 <= x <= 15 + (2 if step else 0) and 25 < y < T
                legR = 17 - (2 if step else 0) <= x <= 20 and 25 < y < T
                if head:
                    put(ox + x, T + y, (240, 200, 160), math.sqrt(max(0.0, 1.0 - hx * hx - hy * hy)) * 4)
                elif body:
                    put(ox + x, T + y, (50, 110, 190), 1.5 - abs(x - 16) / 6.0)
                elif legL or legR:
                    put(ox + x, T + y, (40, 40, 60), 0.8)
    color.save(OUT / "tiles.png")
    normals_from(height, w, h, strength=1.5, mask=mask).save(OUT / "tiles_n.png")
    # The ramps' surfaces lean: tilt their normals the way the slope faces.
    n = Image.open(OUT / "tiles_n.png")
    np_ = n.load()
    for cell, sign in ((1, -1), (2, 1)):
        for y in range(T):
            for x in range(T):
                if not mask[y][cell * T + x]:
                    continue
                on_line = (cell == 1 and x - (T - 1 - y) < 3) or (cell == 2 and y - x < 3)
                if on_line:
                    s = math.sqrt(0.5)
                    np_[cell * T + x, y] = (int((sign * s * 0.5 + 0.5) * 255), int((s * 0.5 + 0.5) * 255), int((s * 0.5 + 0.5) * 255), 255)
    n.save(OUT / "tiles_n.png")


def backdrop():
    w, h = 64, 64
    img = Image.new("RGBA", (w, h))
    px = img.load()
    rnd = random.Random(3)
    for y in range(h):
        for x in range(w):
            v = 30 + int(12 * math.sin(x * 0.3) * math.sin(y * 0.21)) + rnd.randint(0, 6)
            px[x, y] = (v, v - 4, v + 6, 255)
    img.save(OUT / "backdrop.png")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    tiles()
    backdrop()
