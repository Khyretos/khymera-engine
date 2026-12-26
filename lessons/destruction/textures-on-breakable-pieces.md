---
id: destruction/textures-on-breakable-pieces
title: Breakable walls keep a picture - set per material in the editor
area: destruction
kind: fix
status: merged
date: 2026-11-28
tasks: [220]
tags: [destruction, breakable, structure, texture, material, editor, uv, box mapping]
what: A breakable wall could only be a flat colour, so a project's brick walls could not look like brick.
why: "Kees 2026-11-28: solve the limitations the editor's assistant had; textured breakable walls was one."
how: "MaterialInfo gets texture, texture_size and texture_tint. ScriptBreakables maps each outer face by its main axis in the object's rest frame (so the picture runs on across pieces and stays on them) and hands textured faces out in buckets of their own; DynamicMeshRenderer draws those with cube.frag (glow.frag reads uv.x as glow, so a picture there came out as a grey to beige smear). The Inspector's Made of section (a breakable under Soft and breakable, or a piece's body) sets the three; material_looks.json keeps them and wins over scripts' definitions."
purpose: Any breakable that should look like its material without a model.
settings:
  - name: texture_size
    default: 1.0
    range: 0.05..100 m
    does: metres one repeat of the picture covers
proof: []
---

## What happened

Pieces of `breakable.structure` and `breakable.box` were drawn in the material's
colour only. Drawing them with a picture through the dynamic mesh's usual
shader failed silently: `glow.frag` uses `uv.x` as glow strength.

## The fix

`engine/src/ScriptBreakables.cpp` (`appendTextured`, the textured buckets; a
`breakable.box{model=}` keeps the model's own pictures: each outer face of a
piece takes the picture of the model triangle nearest it, `modelUv` clamped to
that triangle so an atlas never bleeds),
`engine/src/SphereImpostors.cpp` (`DynamicMeshRenderer::setTexture`),
`engine/src/MaterialLibrary.cpp` (looks), `ScriptSurfaces.cpp`
(`material_looks.json`). Broken faces keep the material's colour.
