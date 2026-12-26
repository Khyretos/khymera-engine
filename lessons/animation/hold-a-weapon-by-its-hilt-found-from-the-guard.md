---
id: animation/hold-a-weapon-by-its-hilt-found-from-the-guard
title: A weapon is held by its hilt, found from its cross guard or its head, never by the point
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [202b]
tags: [combat, weapons, grip, handle, grab-points, interactions, polytope, rest-pose, clipping]
what: "In the dungeon spar and the duel, the Polytope swords were held upside down: the hand closed on the blade near the point, the hilt stuck out past the little finger. At rest the partner's blade lay across its own body."
why: "A sword held by the blade reads as wrong at a glance, and a blade through the body is clipping, which Kees hates. Every store pack stands its models differently, so the grip can't assume the handle is at the bottom."
how: "Find the handle's end from the shape (khy::modelHandleEnd): a cross guard (one slice much wider than the rest with narrow slices on both sides) is near the hilt; a head at one end (hammer, axe, torch basket) puts the hilt at the other. modelHeldShape turns the model so that end is down, then grips `grip` of the way up. The palm faces the blade's flat (khy::bladeFacedGrip) so the edge leads. The editor's grab point (interactions.json, asset key unity:<pack>/<file>) wins when there is one: combat.wield uses it by default, player.hold with grab = true. Standing idle, the blade eases into a low guard at the hand's side (khy::restHeld)."
purpose: "Any game that puts a store-pack weapon or tool in a hand: hold it by the right end without hand-tuning every model, and let the editor override it per asset."
kees: "the swords you're using are being held upside down and not by the handle (2026-11-15 16:04 UTC)"
source: "Kees's screenshot kees-feedback/2026-11-15-sword-upside-down.png and the 202 PC video showcase/3d-gameplay/task202/spar-polytope.mp4; fixed in task 202b (ModelShape.cpp, ScriptCombat.cpp, PlayerModule.cpp, sparring.lua)"
settings:
  - name: modelHandleEnd guard test
    default: "widest slice >= 1.6 x the median, <= 4 slices long, slices 3 out on both sides < half as wide"
    range: "32 slices along the length"
    does: "what counts as a cross guard; a part wider for longer at an end counts as a head (outer 15%)"
  - name: bladeFacedGrip flatRatio
    default: 2.0
    range: 1.5-4
    does: "how much wider than thick the blade must be before the palm is turned onto its flat; rounder things keep their grip"
  - name: kHeldRestDown
    default: "0.6 rad (~35 degrees)"
    range: 0.3-1.0 rad
    does: "how far below level the resting blade points; the tip clears the floor from a hip-high hand"
  - name: kHeldRestOut
    default: 0.35
    range: 0-0.6
    does: "how far the resting blade points out to the holding hand's side, away from the legs"
  - name: kHeldRestRate / kHeldRestLeave
    default: "3 /s in, 12 /s out"
    range: "1-6 /s in, 8-20 /s out"
    does: "how quickly the blade eases into the rest guard (~0.3 s) and back out when a swing starts (~0.08 s, no one-frame snap)"
proof: [tests/test_weapon_grip.cpp]
---

## What happened

Kees saw it at once in the dungeon spar and the duel: the swords were held upside down, the
hand on the blade, not on the handle. Polytope's swords stand on their point in the FBX; the
grip took 12% of the way up from the bottom, which on those files is next to the point. The
175b code only turned a model that lay on its side, and for those it guessed the thin end, which
the cross guard can make the wrong end.

The 202 PC video also showed the partner's blade resting across its own body.

## The fix

- `khy::modelHandleEnd` (ModelShape.cpp) reads the outline along the long axis in 32 slices,
  sampling the triangles' edges (a low-poly grip has vertices only at its two ends). A cross
  guard is a short, much wider part with narrow slices on both sides: the hilt is at its nearer
  end. A wide part at an end is a head: the hilt is at the other end. Neither: unchanged.
- `modelHeldShape` uses it for standing and lying models alike, turning a sword that stands on
  its point upside up before it measures the grip.
- `khy::bladeFacedGrip` turns the grip about the handle so the palm faces the blade's flat.
- Grab points from the editor (task 158-6) now carry their whole place and turn:
  `combat.wield` uses the item's first grab point unless told `grab = false`, and returns how it
  found the handle ("grab point", "shape", "placed"); `player.hold(model, {grab = true})` prefers
  it to a given grip. Unity-store models get the asset key `unity:<pack>/<file>` so their grab
  points can be placed in the editor.
- `khy::restHeld`: standing idle and not blocking, the blade eases to forward, 35 degrees down and
  a little out to the hand's side, then the body and floor guards run as before.

## How to check it

`tests/test_weapon_grip.cpp`: `TheHandleEndIsFoundByTheCrossGuardOrTheHead`,
`ASwordOnItsPointOrLyingIsHeldByTheHiltBladeOut` (fails before: the grip lands 0.10 m from the
point), `ThePalmFacesTheBladesFlatSoTheEdgeLeads`, `AtRestTheBladeIsForwardDownAndOutAtTheHandsSide`.
In the spar the log says "the partner holds its sword_shield by its shape" (or "grab point").

## Lesson

Never assume which end of a store model is the handle: find the hilt from the cross guard or
the head, and let a grab point from the editor override it per asset. Give a resting weapon a
rest pose of its own instead of trusting the idle clip's wrist.

## Soucouyant result (2026-11-15)

Merged at 6228f059 (0 warnings, 3122 pass). The Polytope swords sit in the hand by the hilt and the resting blade stays clear of the body. Proof: showcase/3d-gameplay/task202b/spar-polytope.mp4 and spar-rest.png. Open: during a knockdown the partner's sword stands upright on its point.
