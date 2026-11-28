---
id: destruction/cut-faces-show-the-material
title: A broken model's cut faces show what it is made of
area: destruction
kind: fix
status: merged
date: 2026-11-28
tasks: [224]
tags: [breakables, textures, materials, pipe, concrete, cut faces]
what: "A broken concrete pipe showed nearly black insides, as if it were burnt."
why: "Cut faces took the colour of the model's nearest surface, and a pack often paints a pipe's bore black."
how: "A model drawn with its pictures colours its cut faces with its material's own colour (MaterialInfo::color, a little deeper); untextured models keep their sampled colours."
purpose: Any breakable store-pack model whose insides were never meant to be seen.
settings: []
proof: []
---

## What happened

The insides came from `Item::chunkColors`, sampled from the model's nearest
corners, which on a hollow pipe are the black bore.

## The fix

`engine/src/ScriptBreakables.cpp` (`inside` in the mesh buckets).
