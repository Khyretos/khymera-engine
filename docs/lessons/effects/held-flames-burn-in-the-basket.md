---
id: effects/held-flames-burn-in-the-basket
title: A held flame burns in the basket, moves after the hand, and the bracket stays on the wall
area: effects
kind: fix
status: merged
date: 2026-11-15
tasks: [133k]
tags: [dungeon, torch, flame, held item, frame lag, update order, bracket, islands, close-up, camera, fill light, inverse square]
what: "From 133j's soucouyant run: on the Ornate_01/_02 torches the held flame floated a head's width above or beside the basket (the wall torches looked fine), TorchStick_01 was reported 0.83 m in front of the body, the props close shot was fully black and a grey block filled the hand camera on Ornate_02."
why: A flame next to its torch reads as a bug, and a close-up that shows nothing cannot prove anything.
how: "Three causes. (1) The flame went on the head's rim + 8 cm, and was moved from the script's update, which runs before PlayerModule places the torch: one frame late (8 cm at a run, more while it is raised). New player.onHeld(fn(top, head, raise)) runs right after the body puts the torch in the hand; the dungeon moves flame, light and crackle there, at the head's middle (khy::HeldShape::head, the vertices of its top tenth) + 3 cm, on the wall too. (2) Ornate_02 carries its wall plate and bracket: khy::modelHeldTrim splits the piece into islands of connected triangles and keeps the top island and every island whose middle lies in the torch's column; PlayerModule holds that copy (made once, logged). (3) The 0.83 m was logged on the first frame in the hand, while the torch was still rising from the side; it is now logged once raise reaches 1 (cloud plain torch: 0.43 m). The props shot framed bones 16 m from every flame (inverse-square light: black) from 1.5 m, inside a crate pile: it now takes the props nearest the torch, from 2.2-3 m and 0.9 m up, with its own small fill lamp while the shot is on."
purpose: "Anything that moves with a held or animated thing (a flame, a light, a sound, a trail) must be moved after the thing is placed that frame, not from an update that runs before it. A wall piece used as a hand prop needs its wall parts dropped. A log of where something ended up must wait until it has arrived."
source: 133j's soucouyant run through the coordinator, 2026-11-14 22:18 UTC
settings:
  - name: KHY_OPTION_FLAME
    default: (unset)
    range: top
    does: puts the dungeon's flames back on the head's rim, 8 cm up (before 133k), for a comparison
  - name: khy::modelHeldTrim widen
    default: 1.25
    range: 1 and up
    does: how much wider than the head the kept column is (at least 3 cm)
  - name: FLAME_LIFT (dungeon.lua)
    default: 0.03
    range: metres
    does: how far above the head's middle the flame starts
proof: [showcase/3d-gameplay/task133k/]
related: [effects/carried-flames-follow-their-torch, world/place-by-the-part-that-matters]
---

## What happened

The dungeon set the held flame in its Think hook from `player.held()`. Modules update in the order they
were added and the ScriptModule comes before the PlayerModule, so `player.held()` gave where the body
had put the torch the frame before. Standing that is nothing; while it is raised or he runs, the flame
is a step behind. The flame also started on the head's rim and 8 cm up, so the fire burned over the
basket, not in it. Ornate_02 is a wall torch: its plate and bracket (the piece is 0.67 m deep) came
into the hand with it, a grey block in front of the hand camera, and pulled the grip off the stick.

## The fix

- `games/template/animation/PlayerModule.cpp`: `player.onHeld(fn)` (called after the body's update, with the
  torch's top, the middle of its head and how far it is raised); `player.held()` returns the same three.
  `carriedModel()` swaps a wall piece for its trimmed copy (log: `player.hold: model N is carried without
  K of its M pieces ...`).
- `engine/src/ModelShape.cpp`: `HeldShape::head`; `modelHeldTrim` (islands by union-find, vertices at
  the same place welded; the axis follows a leaning torch from the head to the top island's foot).
- `demos/dungeon_demo/scripts/dungeon.lua`: flames at the head's middle + 3 cm on the wall and in the
  hand; the "torch in hand" line after the raise; the props shot as above (`dungeon: props shot: the X
  at 8.2 m from the torch's flame`).

## How to check it

`ModelShape.AWallTorchIsCarriedWithoutItsPlateAndBracket`, `ModelShape.ATorchInOnePieceOrAPlainStickIsLeftWhole`,
`ModelShape.ALeaningWallTorchKeepsItsWholeStick`. On the PC: hand close shots of all three torches
(`KHY_OPTION_HELD_TORCH`), the props close shot, the Ornate_02 log line.

## Lesson

Move what rides on a thing after the thing has moved: find out which update runs first instead of
assuming. Measure where something ended up only once it has arrived. A light-accurate scene has dark
corners: a close-up for checking needs its own light.

## Soucouyant result (2026-11-15)

Merged with 133k on soucouyant (PC batch 15, HEAD 679a709d, 2986 pass, 0 fail).
