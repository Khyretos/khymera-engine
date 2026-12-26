---
id: editor/prefabs-carry-their-parts
title: Prefabs - a model that brings its own light, flame, sound and handles
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, prefab, parts, socket, origin, grab point, light, effect, sound, inspector, gizmo]
what: Every torch in a level needed its light, flame and sound placed by hand next to it, and scripts guessed where a hand holds a sword or a muzzle flash starts.
why: "Kees (editor vision, 158-5): prefabs - mini scenes per item with lights, grab points, effect origins, shown in the inspector."
how: "One plain JSON file per prefab (<game>/prefabs/<name>.prefab.json): a model plus named parts (light, effect, sound, model, socket, origin), each with a place and turn in the model's own space. At spawn every part becomes the real light, emitter, sound or model; each frame a copy that moved moves its parts (part world = copy matrix x part local). The inspector lists the parts, picks one for the gizmo (converted back into the model's space), adds and removes them; Save writes the file and every copy follows at once. Make prefab turns a placed model and the lights in its box into a prefab. Lua: prefab.spawn, prefab.point (where a socket or origin is now), prefab.parts, prefab.list, prefab.of."
purpose: Dress a level with things that work as soon as they are dropped, and give scripts named points instead of numbers.
settings:
  - name: re-read interval (dev builds)
    default: 0.5 s
    range: seconds
    does: how often the prefabs folder is checked for changed files; a hand edit shows in the running game
  - name: prefabs per script
    default: 4096
    range: kMaxPrefabsPerScript
    does: a runaway loop of prefab.spawn stops with an error instead of filling the scene
  - name: Make prefab light reach
    default: 0.5 m
    range: metres beyond the model's box
    does: which lights around a model become its light parts
  - name: KHY_OPTION_PREFAB
    default: unset
    range: "1"
    does: dungeon demo only, puts a wall_torch copy in front of the camera and picks its glow (pictures)
proof: [showcase/editor/task158-5/]
---

## What happened

A wall torch in the dungeon is a model, a point light, a flame emitter and a
crackle, each placed by its own script line with the same numbers repeated.
A sword had no named grip; combat code kept offsets of its own. Kees's editor
vision asked for prefabs: small scenes per item with their lights, grab points
and effect origins, shown in the inspector.

## The fix

`engine/include/khy/Prefab.h` + `engine/src/Prefab.cpp`: the file format
(kept in the author's order, numbers tidied to 4 decimals, an unknown kind or a
missing asset refused with the reason) and `prefab::Library` (one directory
listing per refresh, files compared by time).
`engine/src/modules/ScriptPrefabs.cpp`: copies; each part made into the live
thing it names (lights through the script light pool, effects through the fx
library and tracker, sounds as looping spatial voices, models as instances);
`updatePrefabs` moves parts only when the copy's matrix changed and drops a
copy whose model is gone. `engine/src/modules/EditorPrefabUi.cpp`: the
inspector's Prefab section, the part gizmo, the rings, Assets > Prefabs, Make
prefab. `editor.add("prefab:<name>")` and Ctrl+D place copies; `loadAsset`
now finds paths in the game's own folder (`models/torch.obj`), as `assetOf`
writes them.

## How to check it

`Prefab.*` tests: a file round-trips, a bad file is refused with the reason,
parts follow a copy's move and turn, the library sees new, changed and saved
files. By hand: `KHY_OPTION_PREFAB=1 KHY_EDITOR=1 ./khy demo dungeon_demo`:
the inspector shows Prefab: wall_torch with five parts and glow picked, the
scene shows the rings, the log says the spawned copy's grip moved to the
origin with it.

## Lesson

Keep the prefab file plain data and make the parts the engine's own things at
spawn: a copy costs exactly what its parts cost, every existing tool (light
pool, fx tracker, sound voices) keeps working, and a part is just a name plus
a place in the model's space, which scripts ask for by name.

## Soucouyant result (2026-11-15)

Merged in PC batch 28 at 484c4165: prefabs carry their lights, effects, sounds, sockets and origins; editor audit 39/39. Picture /media/development/Software/khymera-engine/showcase/editor/task158-5/prefab-inspector.png.
