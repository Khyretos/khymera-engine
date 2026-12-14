#!/usr/bin/env python3
"""The model names a game's levels, layouts, prefabs and scripts mention (G478).

A far impostor card is only worth its megabytes for a model the game really places. The game's assets/ and models/ folders
hold every model of the packs it opens (thousands); the levels and scripts name the ones it puts in the world. This prints,
one per line, the stem (the file name without its extension) of every model under assets/ and models/ whose stem appears,
whole, in a text file of the game's levels/, prefabs/, scripts/ or in its top-level *.json (case does not matter). A name a
script builds from pieces ("SM_House_" + n) is not found: its model then keeps its meshes at any distance (no card), which
is a loss of speed and never a wrong picture. Feed the list to khy_impostor --only.

  used_models.py games/kreative_destruction > build-docker/bake/used-kreative_destruction.txt
"""
import os
import re
import sys

MODEL_EXTS = (".fbx", ".obj", ".gltf", ".glb")
TEXT_EXTS = (".json", ".lua", ".yaml", ".yml", ".txt", ".rml", ".md")
TEXT_DIRS = ("levels", "prefabs", "scripts", "ui", "interactions", "animation")
TOKEN = re.compile(r"[A-Za-z0-9_]+")


def model_stems(game):
    """Every model's stem under assets/ and models/ (lower case)."""
    stems = set()
    for sub in ("assets", "models"):
        for root, _dirs, files in os.walk(os.path.join(game, sub)):
            for f in files:
                base, ext = os.path.splitext(f)
                if ext.lower() in MODEL_EXTS:
                    stems.add(base.lower())
    return stems


def text_files(game):
    for name in sorted(os.listdir(game)):
        path = os.path.join(game, name)
        if os.path.isfile(path) and name.lower().endswith(".json"):
            yield path
    for sub in TEXT_DIRS:
        for root, _dirs, files in os.walk(os.path.join(game, sub)):
            for f in files:
                if f.lower().endswith(TEXT_EXTS):
                    yield os.path.join(root, f)


def used_models(game):
    """Sorted stems of the game's models that its levels, prefabs or scripts name."""
    stems = model_stems(game)
    found = set()
    for path in text_files(game):
        try:
            with open(path, "r", encoding="utf-8", errors="replace") as fh:
                text = fh.read()
        except OSError:
            continue
        for token in TOKEN.findall(text):
            t = token.lower()
            if t in stems:
                found.add(t)
    return sorted(found)


def main(argv):
    if len(argv) != 2 or argv[1] in ("-h", "--help"):
        print(__doc__)
        return 2
    for stem in used_models(argv[1]):
        print(stem)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
