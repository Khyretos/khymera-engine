---
id: network/friends-torch-needs-a-light-to-borrow
title: A friend's torch always gets a light, and its flame goes on after the hand
area: network
kind: fix
status: merged
date: 2026-11-16
tasks: [181b]
tags: [co-op, online, torch, lights, key lights, shadows, flame, onHeld, dungeon]
what: In the 181 PC run the friend's torch flame did not show on the host's screen. In the cloud the host's log said "Friend carries a torch (flame on, light MISSING)" in the wfc layout, and the flame trailed beside the torch, not on it.
why: A friend you can't see by their torch in a dark dungeon is half the point of co-op; and a torch that burns but lights nothing reads as broken.
how: The friend's light is made by friendLamp (dungeon.lua). The dungeon's lamps can hold all 14 shadowed script lights, so when none is free it borrows the light of the unlit wall torch farthest away; that lamp makes its light again when it is lit. With none to borrow, a light without shadows. The flame, light and crackle go onto the friend's torch from online.onHeld, right after their body put the torch in the hand, as player.onHeld does for your own. Gone flames give their light back with light.remove; they used to be switched off and keep the slot.
purpose: Any game where moving lights (players' torches, lanterns) share the 16 key lights with a level full of lamps, and any flame on something a body carries.
settings:
  - name: KKE_OPTION_NETLOG
    default: 0
    range: 0 or 1
    does: logs once a second where each friend's flame sits (up, in front of their feet, placed by the hand or not); the first line says whether its flame and light were made
proof: []
---

## What happened

Kees's PC run of 181: the friend's torch flame does not show on the host's screen.
The cloud run found two causes. In the wfc layout (17 lamps) the host's log said
`Friend carries a torch (flame on, light MISSING)`: `light.point` with shadows
returns nothing once the 14 script slots (16 key lights minus the sun and the
fill) are used, and the dungeon makes every lamp's light up front, lit or not.
And the flame was placed from the Think hook at the hand's place one frame
before (at 3 to 5 fps in the cloud a full stride off; with no hand yet, above the
head), so the torch in the friend's hand burned beside itself.

## The fix

- `friendLamp(spot)` in demos/dungeon_demo/scripts/dungeon.lua: a light with
  shadows if there is a slot; else it removes the light of the unlit wall torch
  farthest away (`t.lampAt` keeps where it was) and makes the friend's there;
  `lightUp` makes a lamp's light again if it lent it. Else a light without
  shadows (the many-lights pool). The split-screen partner's torch uses it too.
- `online.onHeld(fn)` (demos/dungeon_demo/src/Online.cpp): fn(id, top, head, raise)
  from each friend body's `onHeldCpp`, right after the body placed the torch.
  The Think hook only places the flame when no hand did for two frames
  (counted in frames, not seconds: at 3 fps 0.25 s is one frame).
- `dropRemoteFlame`: a flame that goes out removes its light.

## How to check it

Cloud, host with `KKE_OPTION_LAYOUT=wfc KKE_OPTION_SEED=5`, a joiner on the
tour: before, `light MISSING` and the host's corridor stayed dark beside the
friend; after, `a friend's torch borrows the light of the unlit wall torch 66 m
away` and `light on`, and the corridor lights up round the friend on the host's
screen (showcase/3d-gameplay/task181b/torch-both-screens.mp4, wfc-coop.mp4).
NETLOG lines say `on their torch, placed by the hand`.

## Lesson

A light that moves with a player must be sure to get one of the few shadowed
light slots: count them, and take one back from a light nobody sees (an unlit
lamp far away) rather than silently failing. Put anything that rides on a held
item in the body's after-pose callback, never in the frame's script update.

## Soucouyant result (2026-11-16)

Merged at 7929186c (3203 pass). Proof: showcase/3d-gameplay/task181b/ (torch-both-screens.mp4, three-players.mp4, wfc-coop.mp4). The friend's torch shows on both screens. Open: the borrowed light was a lamp 82 m away; prefer the nearest unlit one.
