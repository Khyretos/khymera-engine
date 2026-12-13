#!/usr/bin/env python3
"""Writes scripts/00_town1_layout.lua from levels/town1.layout.json (G645): the game's Lua can't read JSON, so the
layout file stays the one truth (khy::streetplan reads it too) and this copy is made from it. Run after editing it:
    python3 games/kreative_destruction/tools/town1_layout_lua.py
"""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "levels", "town1.layout.json")
OUT = os.path.join(HERE, "..", "scripts", "00_town1_layout.lua")


def lua(v, ind=""):
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return json.dumps(v)
    if isinstance(v, list):
        if all(not isinstance(x, (dict, list)) for x in v):
            return "{ " + ", ".join(lua(x) for x in v) + " }"
        return "{\n" + "".join(ind + "  " + lua(x, ind + "  ") + ",\n" for x in v) + ind + "}"
    if isinstance(v, dict):
        return "{\n" + "".join(f"{ind}  {k} = {lua(x, ind + '  ')},\n" for k, x in v.items() if k != "comment") + ind + "}"
    raise TypeError(type(v))


doc = json.load(open(SRC))
with open(OUT, "w") as f:
    f.write("-- 00_town1_layout.lua: MADE by tools/town1_layout_lua.py from levels/town1.layout.json (G645, town 1 layout v8).\n")
    f.write("-- Do not edit here: change the JSON and run the tool. town1.lua builds the town from it.\n")
    f.write("shared.town1Layout = " + lua(doc) + "\n")
print("wrote", OUT)
