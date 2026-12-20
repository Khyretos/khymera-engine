---
id: world/a-before-run-leaves-the-saved-land-off
title: "A before run can leave the saved land work off (terrain.create edits = false)"
area: world
kind: fix
status: queued
date: 2026-12-20
tasks: [G960]
tags: [terrain, editor, kd, options]
what: "With KHY_OPTION_LAND_EDITS=ignore and KHY_OPTION_TOWN1_GROUND=box, a cut saved in the editor still drew as a flat light-grey patch, wider than the 4 m cut (whole 4.3 m land cells), though the hidden grass box under it held the player."
why: "Phone thread, G900 step 6 on 45d549a92 (20 Dec)."
how: "The engine put terrain_editor.kkterrain on the land whenever it matched, and the option only stopped the scripts from skipping their own work. The cut cells showed what was under them, which was the unseen box. terrain.create now takes edits = false, which leaves the saved brush work off, so terrain.info().edited is false. KD's look.lua passes edits = false when land_edits is ignore, so the before run is the script's own land (grass) with the box under it. Test ScriptTerrain.InfoSaysWhenTheEditorsSavedWorkIsOnTheLand."
purpose: "An option that says 'as before' must take away all of the new work, not only the part the scripts see."
proof: [engine/src/ScriptTerrain.cpp, docs/api/lua/terrain.yaml, games/kreative_destruction/scripts/look.lua, tests/test_script_terrain_world.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

The G900 scratch copy (its scripts/terrain_editor.kkterrain holds the 4 m cut). Run with KHY_OPTION_LAND_EDITS=ignore KHY_OPTION_TOWN1_GROUND=box: there is no "saved work" line, and the lawn right of the road shows grass where the cut was, with no grey patch, and the walk stands on it. Without the options, the cut is there and the player falls in, as in G900 step 4. Not run here.

## The lesson

When a "before" switch leaves part of the new path running, the picture mixes both and reads as a bug. Gate the load itself, not only what reads it.
