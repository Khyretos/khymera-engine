---
id: world/place-by-the-part-that-matters
title: Place pieces by the part that matters, measured on the vertices
area: world
kind: fix
status: merged
date: 2026-11-14
tasks: [133h]
tags: [dungeon, floor, tiles, torch, placement, bounding box, clipping]
what: "In the dungeon, feet and props sank into the floor tiles, and the torch flame sat beside the torch: every piece was placed by its box."
why: A box bottom is right for a crate, wrong for a floor tile (you stand on its top) and for a torch (its flame is over the head, not the box middle).
how: Tiles are sunk by their walk top (area-weighted median height of upward faces); a held torch grips at the vertex centre of its grip band and the flame sits at the head centre. Same torch brightness on the wall and in the hand.
purpose: When placing kit pieces in a game, measure the walking face or the working part, not the bounds.
source: Kees's dungeon look (round 4), 2026-11-14
settings:
  - name: models.walkTop / models.centreAt
    range: Lua
    does: the walking face height / the centre of a slice of the model
  - name: models.glow(..., true)
    range: Lua
    does: glow through the model's own albedo
  - name: KKE_OPTION_HELD_TORCH
    range: a piece name
    does: try other held torch models
proof: [showcase/3d-gameplay/task133h/]
related: [feel/no-clipping]
---

## Lesson (tested)

The cloud test with an L-shaped "torch" put the box middle 13 cm off the stick. Place by the part that
matters (the walking face, the torch head), measured on the vertices, not by the box. And when a cost goes
up in every mode, check what else was merged between the two runs before blaming the demo (here: the 96b
mist +1.02 ms and the 133f cluster default +0.3 ms).

## Soucouyant result (2026-11-14)

Merged at 2cc39205: the darkness goal is met and the wall torch flames sit
on the torch heads. GPU 3.02 ms in the dungeon (the mist accounts for the
rise over round 2). Still open: the held torch's flame leaves a puff trail
while running, and TorchStick_01 shows nothing in the hand. Both are
task 133j: [effects/carried-flames-follow-their-torch](../effects/carried-flames-follow-their-torch.md).
