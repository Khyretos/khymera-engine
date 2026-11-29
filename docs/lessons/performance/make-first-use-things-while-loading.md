---
id: performance/make-first-use-things-while-loading
title: Make what is made on first use while the game loads
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [162f]
tags: [hitch, first use, decals, particles, loading, gpu wait, frame budget, wfc]
what: "After 162e the world builder had one hitch left in 60 s on the PC: 53 ms on the first fill, all in 'lua: wfc place' (Scripts.update 51.3). Later fills were smooth."
why: "The first torch put a scorch mark on the wall. The first decal.place makes the decal texture array and the scorch layer, and each waits for the GPU (a one-shot submit and a queue wait) inside that frame. A frame that waits for the GPU is a hitch you feel, and it only happens once, so averages never show it."
how: "New decal.prepare(name, ...) and fx.prepare(name, ...): the decal textures (and each named layer) and the particle pool and library are made when called. The world builder calls them when its script loads. Cloud (lavapipe) first-fill 'wfc place': 125.7 ms before, 0.18 ms after (the decals were all of it; fx.prepare alone left 126.0 ms)."
purpose: "Any game that places decals (bullet holes, scorches, footprints) or starts effects during play: prepare them while loading, so the first one costs no frame."
settings:
  - name: decal.prepare(name, ...)
    default: "not called (made on first use)"
    range: "built-in names or assets/decals/<name>.png names"
    does: "Makes the decal texture array and each named layer now. Returns how many are ready."
  - name: fx.prepare(name, ...)
    default: "not called (made by the first fx.* call)"
    range: "effect names (fx.names())"
    does: "Makes the particle pool and library now. Returns how many of the names are effects."
proof: [demos/wfc_demo/scripts/wfc_world.lua, engine/src/modules/ScriptModule.cpp, tools/api_index/lua_index.py]
---

## What happened

PC batch 20 (162e merged): `KHY_OPTION_AUTO=3 KHY_OPTION_HITCHES=1 ./wfc_demo`
for 60 s logged one hitch, 53 ms on the first fill, with `lua: wfc place`
taking 51.3 of it. Every later fill was smooth.

## The fix

What only the first fill does: the first torch's `decal.place("scorch")`
builds `DecalTextures` (an image array, cleared with a one-shot submit and
a queue wait) and then the scorch layer (made on the CPU, uploaded with
another wait). The engine's own note in `Application.h` already said
"~0.1 s, a hitch on the first bullet hole"; C++ games called
`app.prepareDecals()`, Lua had no way to.

- `decal.prepare(name, ...)` (ScriptModule.cpp): `prepareDecals()`, then a
  decal of each name placed out of sight and taken away again, which is
  what makes its layer.
- `fx.prepare(name, ...)`: makes the effect library (its particle pool
  and the built-in effects) now.
- `wfc_world.lua` calls both when it loads.

Measured in the cloud (lavapipe, plain blocks), the first filling frame's
`lua: wfc place`: 125.68 ms before, 0.18 ms after; the slowest of the first
40 filling frames after: 0.30 ms. With only `fx.prepare` it stayed
126.03 ms, so the decal textures were the whole hitch.

## How to check it

`python3 tools/api_index/lua_index.py --check` (the two functions are
documented), then on the PC `KHY_OPTION_AUTO=3 KHY_OPTION_HITCHES=1
./wfc_demo` for 60 s in real time: no `wfc hitch:` line.

## Lesson

Anything made the first time it is used (textures, pools, pipelines,
decoded sounds) costs its first frame. Make it while the game loads, and
hunt the frames that happen once: averages hide them.

## Soucouyant result (2026-11-15)

Merged with 162f (PC batch 25, HEAD 09186ce3, 3073 pass): no hitch at all in 60 s across 10 layouts (was 1 hitch of 53 ms after 162e, 8 before).
