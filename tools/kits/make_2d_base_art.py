#!/usr/bin/env python3
"""Copies the Kenney Scribble pieces the 2D base kit uses into kits/2d_base/scripts/kenney/ and lays its two tiles in one sheet.

    python3 tools/kits/make_2d_base_art.py [KENNEY_SCRIBBLE_FOLDER]

KENNEY_SCRIBBLE_FOLDER defaults to assets/sprites/kenney_scribble (the packs unzipped: kenney_scribble-platformer, ...).
Every picture is Kenney's own, copied byte for byte; the sheet puts two of the 64 px tiles side by side, nothing is drawn
or changed. Kenney Scribble is CC0 (public domain); the licence file is copied beside the pictures and the kit credits
Kenney ("Art: Kenney (kenney.nl), CC0") in the game and in docs/CREDITS.md.
"""
import pathlib
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "assets" / "sprites" / "kenney_scribble"
PACK = SRC / "kenney_scribble-platformer"
DEFAULT = PACK / "PNG" / "Default"
OUT = ROOT / "kits" / "2d_base" / "scripts" / "kenney"
PIECES = [
    "character_roundGreen", "character_handGreen", "character_roundRed",  # the bean hero, his hand, an enemy bean
    "item_sword", "item_bow", "item_spear", "item_arrow",                  # the three weapons and the bow's arrow
    "tile_coin", "tile_door", "tile_heart",
]
TILES = ["tile_brick", "tile_stone"]  # the sheet: cell 0 brick, cell 1 stone

def main():
    if not DEFAULT.is_dir():
        sys.exit(f"no Kenney Scribble Platformer pictures in {DEFAULT}")
    OUT.mkdir(parents=True, exist_ok=True)
    for name in PIECES + TILES:
        shutil.copyfile(DEFAULT / f"{name}.png", OUT / f"{name}.png")
    shutil.copyfile(PACK / "License.txt", OUT / "License.txt")
    # the sheet: the two tiles side by side (PIL; pixels are copied as they are)
    from PIL import Image
    tiles = [Image.open(DEFAULT / f"{t}.png").convert("RGBA") for t in TILES]
    sheet = Image.new("RGBA", (sum(t.width for t in tiles), max(t.height for t in tiles)))
    x = 0
    for t in tiles:
        sheet.paste(t, (x, 0))
        x += t.width
    sheet.save(OUT / "kenney_tiles.png")
    for t in TILES:
        (OUT / f"{t}.png").unlink()  # only the sheet is kept
    print("kit art:", OUT, sorted(p.name for p in OUT.iterdir()))

if __name__ == "__main__":
    main()
