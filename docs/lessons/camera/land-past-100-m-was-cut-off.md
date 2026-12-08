---
id: camera/land-past-100-m-was-cut-off
title: Land past 100 m was cut off, so rocks floated
area: camera
kind: fix
status: merged
date: 2026-12-08
tasks: [401]
tags: [biomes, far-plane, draw-distance, floating-rocks, missing-trunks, clipping, terrain]
what: "Biomes showed rocks floating over a ridge and oaks that were only leaf clumps without trunks."
why: "The camera draws 100 m by default and the 240 m land never raised it, so ground and trunks past that were sliced off while the nearer leaves stayed."
how: "biomes.lua calls camera.range(400) at Init, and the engine warns once when a land is wider than the camera's draw range."
purpose: "When things float or lose parts far away, try camera.range before suspecting fog, clusters or mesh LOD: none of those changed it."
settings:
  - name: camera.range
    does: "How far the camera draws, in metres (default 100; biomes uses 400)"
proof: [games/biomes/scripts/biomes.lua, engine/src/ScriptTerrain.cpp]
---

PC, same view and frame: fog distance, clusters off and mesh LOD off
changed nothing; raising the camera 15 m cut off even more; a 400 m range
brought back the ridge, the ground under the rocks and every trunk.
