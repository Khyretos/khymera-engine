#!/usr/bin/env python3
"""Ships a game's fitted collision shapes (G813, Kontact NET-7, docs/NETWORKING.md "Same shapes everywhere").

    tools/packaging/ship_shapes.py --game demos/dungeon_demo [--cache FILE] [--models DIR ...] [--out FILE]
    tools/packaging/ship_shapes.py --number FILE

The engine fits simple shapes to a model the first time a game asks (shapes.fit, khy/ShapeFit.h) and keeps them in the
PC's fit cache (shape-fits.bin next to the model cache). Two machines that fit the same model can end up a hair apart
(another compiler, another CPU), and online that means things rest or collide a little differently on each screen.
This copies the fits of the PC that packs the game into <game>/shapes/shape-fits.bin. The engine reads that file at
start (FitCache::readShipped): every machine then uses the same shapes and never fits them, and host and joiner
compare one number for them at join (NetConfig::shapes; a different number is logged, or turned away with
KHY_NET_SAME_SHAPES=1).

--cache   the fit cache to copy from (default: $KHY_MODEL_CACHE/../shape-fits.bin, else ~/.cache/khymera/shape-fits.bin)
--models  keep only fits of model files found under these folders (same name, size and contents as the fit's key);
          without it every fit in the cache ships
--out     default <game>/shapes/shape-fits.bin
--number  print the shapes number of a fit file and stop

Prints "shapes <8 hex digits>: N fit(s) -> FILE", the same number the engine logs ("shapes: ... shipped (shapes ...)").
"""

import argparse
import math
import os
import struct
import sys
from pathlib import Path

MAGIC = b"KHYFITS1"
PLACE = 1e-4  # 0.1 mm, as shapesNumber in engine/src/ShapeFit.cpp
TURN = 1e-4


class Torn(Exception):
    pass


def _take(data, at, n):
    if at + n > len(data):
        raise Torn()
    return data[at:at + n], at + n


def read_records(path):
    """[(key, record bytes, parts)] in file order; a later record of a key replaces an earlier one. None: not a fit file."""
    data = Path(path).read_bytes()
    if not data.startswith(MAGIC):
        return None
    at = len(MAGIC)
    out = {}
    while at < len(data):
        start = at
        try:
            raw, at = _take(data, at, 4)
            (n,) = struct.unpack("<I", raw)
            if n > 65536:
                break
            key, at = _take(data, at, n)
            _, at = _take(data, at, 12)  # coverage, spill, solidVolume
            raw, at = _take(data, at, 4)
            (count,) = struct.unpack("<I", raw)
            if count > 64:
                break
            parts = []
            for _ in range(count):
                raw, at = _take(data, at, 12 + 16 + 12 + 12)  # centre, rotation (x y z w), half, roundness taper dilation
                v = struct.unpack("<13f", raw)
                raw, at = _take(data, at, 4)
                (np_,) = struct.unpack("<I", raw)
                if np_ > 4096:
                    raise Torn()
                raw, at = _take(data, at, 12 * np_)
                points = [struct.unpack_from("<3f", raw, 12 * i) for i in range(np_)]
                raw, at = _take(data, at, 4)
                (nq,) = struct.unpack("<I", raw)
                if nq > 4096:
                    raise Torn()
                _, at = _take(data, at, 16 * nq)
                parts.append({"centre": v[0:3], "rot": v[3:7], "half": v[7:10], "round": v[10], "taper": v[11],
                              "dilation": v[12], "points": points})
        except Torn:
            break
        out[key.decode("utf-8", "surrogateescape")] = (data[start:at], parts)
    return out


def _count(x, step):
    q = math.floor(x / step + 0.5)
    return max(-2147483648, min(2147483647, int(q)))


def shapes_number(records):
    """The engine's shapesNumber: FNV-1a 32 over the keys in order and every part counted in 0.1 mm / 1e-4 turns."""
    if not records:
        return 0
    h = 2166136261

    def feed(b):
        nonlocal h
        for c in b:
            h = ((h ^ c) * 16777619) & 0xFFFFFFFF

    def num(v):
        feed(struct.pack("<i", v))

    for key in sorted(records, key=lambda k: k.encode("utf-8", "surrogateescape")):
        feed(key.encode("utf-8", "surrogateescape"))
        parts = records[key][1]
        num(len(parts))
        for p in parts:
            for c in p["centre"]:
                num(_count(c, PLACE))
            x, y, z, w = p["rot"]
            q = [_count(w, TURN), _count(x, TURN), _count(y, TURN), _count(z, TURN)]
            lead = next((v for v in q if v != 0), 0)
            for v in q:
                num(-v if lead < 0 else v)
            for c in p["half"]:
                num(_count(c, PLACE))
            num(_count(p["round"], TURN))
            num(_count(p["taper"], TURN))
            num(_count(p["dilation"], PLACE))
            num(len(p["points"]))
            for pt in p["points"]:
                for c in pt:
                    num(_count(c, PLACE))
    return h or 1


def model_key_head(path):
    """name|size|fnv64 as FitCache::keyFor starts a key."""
    h, size = 0xCBF29CE484222325, 0
    with open(path, "rb") as f:
        while True:
            chunk = f.read(1 << 16)
            if not chunk:
                break
            size += len(chunk)
            for c in chunk:
                h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return "%s|%d|%016x|" % (Path(path).name, size, h)


def default_cache():
    models = os.environ.get("KHY_MODEL_CACHE")
    if models:
        return Path(models).parent / "shape-fits.bin"
    return Path.home() / ".cache" / "khymera" / "shape-fits.bin"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--game", help="the game's folder (gets shapes/shape-fits.bin)")
    ap.add_argument("--cache", help="the fit cache to copy from")
    ap.add_argument("--models", action="append", default=[], help="keep only fits of model files under this folder")
    ap.add_argument("--out", help="where to write (default <game>/shapes/shape-fits.bin)")
    ap.add_argument("--number", help="print the shapes number of this fit file and stop")
    a = ap.parse_args(argv)

    if a.number:
        records = read_records(a.number)
        if records is None:
            print("not a fit file: %s" % a.number, file=sys.stderr)
            return 1
        print("shapes %08x: %d fit(s) in %s" % (shapes_number(records), len(records), a.number))
        return 0
    if not a.game and not a.out:
        ap.error("--game or --out is needed")
    cache = Path(a.cache) if a.cache else default_cache()
    if not cache.is_file():
        print("no fit cache at %s: run the game once on this PC (it fits its shapes), or give --cache" % cache, file=sys.stderr)
        return 1
    records = read_records(cache)
    if records is None:
        print("not a fit file: %s" % cache, file=sys.stderr)
        return 1
    if a.models:
        heads = set()
        names = {k.split("|", 1)[0] for k in records}
        for folder in a.models:
            for root, _, files in os.walk(folder):
                for f in files:
                    if f in names:
                        heads.add(model_key_head(os.path.join(root, f)))
        records = {k: r for k, r in records.items() if any(k.startswith(h) for h in heads)}
    out = Path(a.out) if a.out else Path(a.game) / "shapes" / "shape-fits.bin"
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(MAGIC)
        for key in sorted(records):
            f.write(records[key][0])
    print("shapes %08x: %d fit(s) -> %s" % (shapes_number(records), len(records), out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
