#!/usr/bin/env python3
"""Makes textures/block_wall.png: a concrete block wall (running bond), light so a material's texture_tint colours it
(grey for the outer walls, the team's colour for the house). Our own picture, so it lives in git.

One picture is 1.6 x 1.6 m of wall: blocks 0.4 x 0.2 m (a standard block's face), mortar 1 cm. Flat and quiet, a few
shades per block and a little grain, to sit with the Synty props. Seeded: the same file every run.

    python3 games/chaos_buddies/tools/make_block_texture.py
"""
from pathlib import Path

import numpy as np
from PIL import Image

SIZE = 1024             # px for 1.6 m
BLOCK_W, BLOCK_H = 256, 128
MORTAR = 12             # px (about 2 cm: 1 cm faded to nothing on small broken faces, PC test 2026-11-30)
rng = np.random.default_rng(7)

img = np.zeros((SIZE, SIZE), np.float32)
rows = SIZE // BLOCK_H
for r in range(rows):
    shift = (BLOCK_W // 2) * (r % 2)
    y0 = r * BLOCK_H
    for c in range(-1, SIZE // BLOCK_W + 1):
        x0 = c * BLOCK_W + shift
        shade = 0.86 + rng.uniform(-0.05, 0.05)
        xs, xe = max(x0, 0), min(x0 + BLOCK_W, SIZE)
        if xe <= xs:
            continue
        img[y0:y0 + BLOCK_H, xs:xe] = shade
        # a soft darker rim inside each block: reads as a bevel at a distance
        img[y0:y0 + BLOCK_H, xs:min(xs + 3, xe)] *= 0.95
        img[y0 + BLOCK_H - 4:y0 + BLOCK_H, xs:xe] *= 0.93
    # mortar: the bed joint under the row and the head joints between blocks
    img[y0:y0 + MORTAR // 2, :] = 0.5
    img[y0 + BLOCK_H - MORTAR // 2:y0 + BLOCK_H, :] = 0.5
    for c in range(-1, SIZE // BLOCK_W + 2):
        x = c * BLOCK_W + shift
        img[y0:y0 + BLOCK_H, max(x - MORTAR // 2, 0):max(min(x + MORTAR // 2, SIZE), 0)] = 0.5

# grain: fine noise, blurred a little (box blur), kept small so the picture stays flat
grain = rng.normal(0.0, 1.0, (SIZE, SIZE)).astype(np.float32)
for axis in (0, 1):
    grain = (np.roll(grain, 1, axis) + grain + np.roll(grain, -1, axis)) / 3.0
img = np.clip(img + grain * 0.025, 0.0, 1.0)

out = Path(__file__).resolve().parent.parent / "textures" / "block_wall.png"
out.parent.mkdir(parents=True, exist_ok=True)
Image.fromarray((img * 255).astype(np.uint8), "L").convert("RGB").save(out, optimize=True)
print(f"wrote {out} ({out.stat().st_size // 1024} KB)")
