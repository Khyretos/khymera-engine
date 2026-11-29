---
id: animation/hold-a-tool-by-its-grips
title: Hold a tool by its grips, wrist placed so the palm lands on them
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [132e]
tags: [hands, grip, jackhammer, breaker, wrist, palm, fingers, clipping, reach, lean, twitch]
what: Both hands sat wrong on the Synty jackhammer. Now each palm lies on top of its grip with a small squeeze, the fingers close round it, and the body leans over the breaker when the handles are lower or further than the arms reach.
why: A hand that slots through a handle, or stops short of it, does not read as holding anything; the tool looks weightless.
how: Measure each grip on its own vertices (khy::fitBreaker, centre, tilt and thickness), hold it as khy::Equipment grips, give the arm IK the WRIST from Equipment::handFor (not the grip point) plus the hand's rotation, close the fingers with khy::wrapFingers after the IK, and bend the spine just enough for both wrists to be in reach, at human speed.
purpose: Any two-handed tool or prop (breaker, shovel, wheelbarrow, mower) is held this way; give it grips and let Equipment place the hands.
kees: the placement of the hands is not correct ... Maybe the handles are not very well defined, or the bounding boxes ... or the slots of the hand are not well defined
source: Kees 2026-11-14 17:20 (look review of the 132c street); the 17:31 body rules (hands stop at the surface, human speed)
settings:
  - name: Hand squeeze
    default: 2 mm
    range: 0 to 6 mm
    does: how far a palm presses into a grip (skin gives); the fingers still stop at the grip's real surface
  - name: Breaker distance
    default: 0.48 m
    range: 0.35 to 0.7 m
    does: feet to chisel (was 0.62 m, where a 1.8 m figure could not reach the handles)
  - name: Lean limit
    default: 35 degrees
    range: 0 to 45 degrees
    does: how far the body may bend from the waist over the breaker; the lean moves at most 60 deg/s, 300 deg/s2
  - name: breaker ground follow
    default: "up at once (task 189, was 2 m/s), down 3 m/s (9.81 m/s2)"
    does: the chisel steps up onto a lump at once, so it is never inside it, and drops into its hole no faster than falling (destruction/chisel-rests-on-top)
  - name: KHY_DESTRUCT_DEBUG
    default: 0
    range: 0 or 1
    does: logs a 'grip:' line every 60 frames, each palm's distance off its grip (mm, minus = pressed in), along it, the lean and how closed the fingers are
proof: [showcase/physics/task132e/]
related: [animation/hands-stop-at-surfaces, animation/human-joint-limits, world/place-by-the-part-that-matters]
---

## Four causes, one look

1. **The wrist went to the handle.** `CharacterIk::hand` places the hand
   bone, which is the wrist. The breaker code gave it the handle's middle,
   so the handle ended up at the wrist and went through the hand. The
   rifle's support hand had the same slip (it passed the palm point as the
   wrist). Fix: `Equipment::handFor(side, item, grip, itemWorld)` gives the
   wrist's transform for a palm lying on the grip; pass its origin and its
   rotation.
2. **The hand was never turned.** Without a rotation the clip's hand
   angle stayed, so the grip could lie along the fingers instead of across
   the palm. The grip frames now say: thumbs in along the bar, palm facing
   down onto it, tipped back a little toward the body.
3. **The fingers never closed.** Nothing called `wrapFingers` in this
   demo. It now runs after the IK (`PlayerBody::afterIk`) on a capsule the
   size of each grip, so every finger stops at the surface.
4. **The handles were out of reach.** The chisel stood 0.62 m in front of
   the feet; with the handles about 1 m up, a 1.8 m figure's arms were
   about 0.9 m from them against 0.6 m of arm. Now 0.48 m, and the spine
   bends (spread over spine_01..03) by the least angle that brings both
   wrists within 96% of the arm's length, eased in at human speed. A
   chisel down in its hole makes the body lean over, as a person does.

The grips themselves were measured on the box round the whole top slice
of the model: a bar set back from the housing, or lower than its top, put
the palms in the housing or in the air. `fitBreaker` now measures each
grip on its own points: how far the bar really goes, the grip a hand's
width in from that end, the axis through its cross-sections (raked or
swept grips tilt it), the thickness from its thinner side.

## Proof

- tests/test_handheld_fit.cpp: ABreakersGripsAreFoundOnTheGripsNotTheBoxRoundTheTop,
  ARakedGripTiltsItsAxis.
- The 'grip:' log line: each palm within a few mm of its grip's surface.
- Close video of the hands on the handles, with fps:
  showcase/physics/task132e/ (soucouyant run).

## How to spot it next time

A hand that looks like it is "near" a handle but not holding it: check
which point the IK places (wrist or palm), whether a rotation goes with
it, and whether anything closes the fingers. Then check reach: shoulder
to wrist target against the arm's length.

## Soucouyant result (2026-11-14)

Merged at 098df3ad with the real Synty breaker: both palms sit 2.0 mm onto
the grips, the fingers close, and the rifle's two-hand hold still works.
Waiting for Kees's look (showcase/physics/task132e/hands-close.mp4).
