#!/usr/bin/env python3
"""Fills the painted underwear of the Quaternius UBC "Superhero" body texture with the skin round it (G262 r3).

The jiggle demo shows the body uncovered (the request of 14 Dec 23:32: the pack's body has no nipples or other marks), but the
pack paints a bra and briefs into T_Superhero_Female_Dark_BaseColor.png. This takes the dark grey underwear texels (red no more
than 25 over blue and red under 120: the skin is orange) in regions of at least MIN_AREA texels, widens them by 4 texels (the
painted edge is soft), and fills them by push-pull: the skin colour averaged inwards from the region's border over a pyramid,
then relaxed (Laplace) so the fill is smooth and matches the skin on every side. Nothing is drawn or made up: every filled texel is an average of
the pack's own skin texels. Deterministic; numpy + Pillow.

    python3 tools/jiggle/ubc_skin_fill.py IN.png OUT.png
"""
import sys

import numpy as np
from PIL import Image

MIN_AREA = 2000
GROW = 4
RELAX = 150


def underwear_mask(rgb):
    r, g, b = (rgb[..., i].astype(np.int32) for i in range(3))
    dark = (r - b < 25) & (r < 120)
    # Keep only big regions (the bands), not dark specks round the eyes.
    h, w = dark.shape
    labels = np.zeros((h, w), np.int32)
    keep = np.zeros((h, w), bool)
    n = 0
    for y0, x0 in zip(*np.nonzero(dark)):
        if labels[y0, x0]:
            continue
        n += 1
        stack = [(y0, x0)]
        labels[y0, x0] = n
        pixels = []
        while stack:
            y, x = stack.pop()
            pixels.append((y, x))
            for yy, xx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if 0 <= yy < h and 0 <= xx < w and dark[yy, xx] and not labels[yy, xx]:
                    labels[yy, xx] = n
                    stack.append((yy, xx))
        if len(pixels) >= MIN_AREA:
            ys, xs = zip(*pixels)
            keep[list(ys), list(xs)] = True
    for _ in range(GROW):
        g = keep.copy()
        g[1:, :] |= keep[:-1, :]
        g[:-1, :] |= keep[1:, :]
        g[:, 1:] |= keep[:, :-1]
        g[:, :-1] |= keep[:, 1:]
        keep = g
    return keep


def push_pull(color, known):
    """Fills unknown texels from the known ones: averages down a pyramid, then fills each level's holes from the coarser one."""
    if min(known.shape) <= 1 or known.all():
        return color
    h, w = known.shape
    h2, w2 = (h + 1) // 2, (w + 1) // 2
    pad_c = np.zeros((h2 * 2, w2 * 2, 3), np.float64)
    pad_k = np.zeros((h2 * 2, w2 * 2), np.float64)
    pad_c[:h, :w] = color * known[..., None]
    pad_k[:h, :w] = known
    sum_c = pad_c.reshape(h2, 2, w2, 2, 3).sum(axis=(1, 3))
    sum_k = pad_k.reshape(h2, 2, w2, 2).sum(axis=(1, 3))
    coarse_known = sum_k > 0
    coarse = np.where(coarse_known[..., None], sum_c / np.maximum(sum_k, 1)[..., None], 0.0)
    coarse = push_pull(coarse, coarse_known)
    up = np.repeat(np.repeat(coarse, 2, axis=0), 2, axis=1)[:h, :w]
    return np.where(known[..., None], color, up)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    img = Image.open(sys.argv[1]).convert("RGB")
    rgb = np.asarray(img)
    mask = underwear_mask(rgb)
    filled = push_pull(rgb.astype(np.float64), ~mask)
    # Then relaxed inside the filled region only (a Laplace fill started from the pyramid's blocks), the skin round it kept.
    out = filled.copy()
    for _ in range(RELAX):
        blur = out.copy()
        blur[1:-1, 1:-1] = (out[:-2, 1:-1] + out[2:, 1:-1] + out[1:-1, :-2] + out[1:-1, 2:] + out[1:-1, 1:-1]) / 5.0
        out = np.where(mask[..., None], blur, rgb)
    Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8)).save(sys.argv[2])
    print(f"filled {int(mask.sum())} texels ({100.0 * mask.mean():.1f}%) of {sys.argv[1]}")


if __name__ == "__main__":
    main()
