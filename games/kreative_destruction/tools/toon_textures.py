#!/usr/bin/env python3
"""Cartoony copies of the game's photo textures (Kees 2026-11-29: "a little bit cel-shaded or cartoony, flatter").

For every assets/textures/<name>/color.(jpg|png) it writes color_toon.png next to it:
  1. the fine detail smoothed away (a median filter, then a small blur), keeping the big shapes (plank lines, bricks);
  2. the colours cut down to a few flat bands (`--colors`, median-cut), the way a cel-shaded surface has a few tones;
  3. the contrast lowered toward the texture's own mean (`--contrast`) and the colour made a little stronger
     (`--saturation`) and lighter (`--brightness`), so it sits next to the flat Synty props.
The originals stay as they are (Kees: keep originals). Run again after changing a setting; B.look in
scripts/00_balance.lua picks color_toon.png when `toon = true`. Until the engine's stylise material option (ENGINE),
this is the game-side bake.

  python3 games/kreative_destruction/tools/toon_textures.py [--colors 5] [--smooth 7] [--contrast 0.85] [--saturation 1.6] [--brightness 1.15]
"""
import argparse
import pathlib

from PIL import Image, ImageEnhance, ImageFilter


def toon(src: pathlib.Path, colors: int, smooth: int, contrast: float, saturation: float, brightness: float, size: int) -> Image.Image:
    im = Image.open(src).convert("RGB")
    if size and im.width > size:
        im = im.resize((size, size * im.height // im.width), Image.LANCZOS)
    im = im.filter(ImageFilter.MedianFilter(smooth)).filter(ImageFilter.GaussianBlur(1))
    im = ImageEnhance.Contrast(im).enhance(contrast)
    im = ImageEnhance.Color(im).enhance(saturation)
    im = ImageEnhance.Brightness(im).enhance(brightness)
    # a few flat tones; no dithering (dither would put the grain back)
    im = im.quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
    return im


def main() -> None:
    here = pathlib.Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--textures", type=pathlib.Path, default=here / "assets" / "textures")
    ap.add_argument("--colors", type=int, default=5, help="flat colour bands per texture")
    ap.add_argument("--smooth", type=int, default=7, help="median filter size (odd): bigger = flatter")
    ap.add_argument("--contrast", type=float, default=0.85, help="1 = as the photo, lower = flatter")
    ap.add_argument("--saturation", type=float, default=1.6, help="1 = as the photo")
    ap.add_argument("--brightness", type=float, default=1.15, help="1 = as the photo; cartoons are lighter")
    ap.add_argument("--size", type=int, default=512, help="pixels across (0 = as the photo)")
    a = ap.parse_args()
    done = 0
    for d in sorted(p for p in a.textures.iterdir() if p.is_dir()):
        src = next((d / f for f in ("color.jpg", "color.png") if (d / f).is_file()), None)
        if not src:
            continue
        toon(src, a.colors, a.smooth, a.contrast, a.saturation, a.brightness, a.size).save(d / "color_toon.png")
        done += 1
        print(f"{d.name}: color_toon.png")
    print(f"{done} textures")
    mud(a.textures, a.colors, a.smooth)


def mud(textures: pathlib.Path, colors: int, smooth: int) -> None:
    """assets/decals/mud.png for site_life.lua's mud patches: the dirt's cartoony colours made darker and wetter, in a
    soft round blob with a ragged edge (the alpha), so a patch reads as mud on the dirt, not a puddle of water."""
    import math
    import random
    src = textures / "dirt_aerial_02" / "color_toon.png"
    if not src.is_file():
        return
    size = 256
    im = Image.open(src).convert("RGB").resize((size, size), Image.LANCZOS)
    im = ImageEnhance.Brightness(im).enhance(0.55)
    im = ImageEnhance.Color(im).enhance(1.1)
    rnd = random.Random(7)
    bumps = [(rnd.uniform(0, 2 * math.pi), rnd.uniform(0.05, 0.13), rnd.randint(3, 9)) for _ in range(5)]
    alpha = Image.new("L", (size, size))
    px = alpha.load()
    for y in range(size):
        for x in range(size):
            dx, dy = (x - size / 2) / (size / 2), (y - size / 2) / (size / 2)
            r = math.hypot(dx, dy)
            a = math.atan2(dy, dx)
            edge = 0.78 + sum(h * math.sin(k * a + p) for p, h, k in bumps)
            px[x, y] = max(0, min(255, int(255 * (edge - r) / 0.12)))
    alpha = alpha.filter(ImageFilter.GaussianBlur(3))
    out = im.convert("RGBA")
    out.putalpha(alpha)
    dst = textures.parent / "decals"
    dst.mkdir(exist_ok=True)
    out.save(dst / "mud.png")
    print("decals/mud.png")


if __name__ == "__main__":
    main()
