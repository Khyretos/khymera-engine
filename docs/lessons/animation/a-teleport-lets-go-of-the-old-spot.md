---
id: animation/a-teleport-lets-go-of-the-old-spot
title: A teleport lets the IK go of the old spot, and lands the feet on the ground
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [166b]
tags: [teleport, ik, feet, foot lock, ground, sitting, script, lua, prompt]
what: "After a script's player.teleport the character sat on the ground with its legs stretched out: the foot IK still held the feet locked where it had stood, metres away. A teleport to a fixed height over a hill also put the feet inside the ground."
why: "Kees's PC run of 166: the player sits on the ground after the teleport to the target stand."
how: "CharacterIk::apply resets itself when the root jumps more than 4 m in one frame (no one moves that far in a frame; a sprint is ~0.15 m), so every game is covered, not only the ones that call reset(). Locomotion::teleport casts a ray up from the feet: a surface met from behind is ground the feet are under, and they go onto it; one that starts inside a solid finds its top from above; a table or ceiling over the feet is left alone. khy_demo's Lua player.teleport also resets the IK, as the map's travel always did."
purpose: "Any teleport (scripts, respawns, map travel, net corrections) needs no extra call to look right."
kees: "the player sits on the ground after the teleport"
source: PC batch 16 result, 2026-11-15 04:50
settings:
  - name: CharacterIk kTeleportJump
    does: "4 m in one apply(): treated as a teleport"
  - name: Locomotion kTeleportLift
    does: "3 m: feet this far under the ground come up onto it"
  - name: World-button prompt
    does: "bottom 31% of the screen (was 22%, under the range's panel); drawn again over a developer panel that covers it"
proof: [tests/test_gun_aim.cpp]
related: [controls/start-stop-in-the-world]
---

Cloud check: probe script teleports to the target stand (136.6, 0.1,
-142): before, the mannequin sat with its legs out; after, it stands
with the "E Start target practice" prompt under it.

## Soucouyant result (2026-11-15)

Merged with 166b (PC batch 22, HEAD 02f518ce, 3055 pass, 60 fps): the player stands after the teleport.
