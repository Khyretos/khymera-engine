#!/usr/bin/env python3
"""Fails when the destruction yard's parking lot cannot hold every vehicle at once (G327).

Reads demos/destruction_demo/levels/yard.level.json: the `vehicle` catalogue entries, the `garage` bays and the `parking`
lot (props lot "w d" metres, gap, road, spare). The same rules run in the demo (scripts/yard.lua, "parking check" in
the log), so what this says is what the game says:
  - garages >= vehicles + spare
  - every garage holds the biggest vehicle (width bed.x + 0.6, length bed.z + 2.2) inside the lot, with the road depth left free
  - neighbouring garages in a row are at least a vehicle width + gap apart
It also checks the sort map (G329, class sortmap: material = bin name): every material of the material site's bays
has an entry, and every named bin is a bin of the yard.
"""
import json
import pathlib
import sys

LEVEL = pathlib.Path(__file__).resolve().parents[2] / "demos/destruction_demo/levels/yard.level.json"


def nums(text, n):
    v = [float(x) for x in str(text).split()]
    return (v + [0.0] * n)[:n]


def check(entities):
    errors = []
    vehicles = [e for e in entities if e["class"] == "vehicle"]
    garages = [e for e in entities if e["class"] == "garage"]
    lots = [e for e in entities if e["class"] == "parking"]
    if not lots:
        return ["no parking entity in the level (class parking: lot, gap, road, spare)"]
    lot = lots[0]
    lw, ld = nums(lot["props"].get("lot", "40 20"), 2)
    gap = float(lot["props"].get("gap", 1))
    road = float(lot["props"].get("road", 6))
    spare = int(float(lot["props"].get("spare", 2)))
    width = length = 0.0
    for v in vehicles:
        bed = nums(v["props"].get("bed", "2 0.2 3"), 3)
        width, length = max(width, bed[0] + 0.6), max(length, bed[2] + 2.2)
    if len(garages) < len(vehicles) + spare:
        errors.append(f"{len(garages)} garages for {len(vehicles)} vehicles + {spare} spare")
    lx, lz = lot["pos"][0], lot["pos"][2]
    for g in garages:
        gx, gz = g["pos"][0], g["pos"][2]
        name = g["props"].get("name", "garage")
        if abs(gx - lx) + width / 2 > lw / 2:
            errors.append(f"{name}: the biggest vehicle ({width:.1f} m wide) sticks out of the lot sideways")
        if gz - length / 2 < lz - ld / 2 or gz + length / 2 > lz + ld / 2 - road:
            errors.append(f"{name}: the biggest vehicle ({length:.1f} m long) leaves less than {road:g} m of road in the lot")
    rows = sorted(garages, key=lambda g: (round(g["pos"][2]), g["pos"][0]))
    for a, b in zip(rows, rows[1:]):
        if round(a["pos"][2]) == round(b["pos"][2]) and b["pos"][0] - a["pos"][0] < width + gap:
            errors.append(f"{a['props'].get('name')} and {b['props'].get('name')} are {b['pos'][0] - a['pos'][0]:.1f} m apart, need {width + gap:.1f}")
    return errors


SITE = LEVEL.parent / "material_site.level.json"


def check_sortmap(entities, site):
    errors = []
    maps = [e for e in entities if e["class"] == "sortmap"]
    if not maps:
        return ["no sortmap entity in the yard level (material = bin name)"]
    props = maps[0]["props"]
    bins = {e["props"].get("name") for e in entities if e["class"] == "bin"}
    for e in site:
        material = e["props"].get("material") if e["class"] in ("bay", "car") else None
        if material and material not in props and "default" not in props:
            errors.append(f"material '{material}' has no bin in the sort map")
    for key, value in props.items():
        if not key.startswith("label_") and value not in bins:
            errors.append(f"sort map: '{key}' goes to '{value}', which is not a bin of the yard")
    return errors


def main():
    entities = json.loads(LEVEL.read_text())["entities"]
    errors = check(entities) + check_sortmap(entities, json.loads(SITE.read_text())["entities"])
    for e in errors:
        print("yard parking:", e)
    if errors:
        return 1
    print("yard parking: every vehicle fits, spare bays and road room are there; the sort map covers every material")
    return 0


if __name__ == "__main__":
    sys.exit(main())
