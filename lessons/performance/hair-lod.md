---
id: performance/hair-lod
title: Far heads simulate their hair less
area: performance
kind: technique
status: queued
date: 2026-11-23
tasks: [PF12b]
tags: [performance, hair, lod, crowds]
what: "Every head's hair cost the same physics whether it was 2 m or 40 m from the camera (16 heads: 5.6 ms a step in the cloud)."
why: A crowd with hair can not fit a 16.7 ms frame if every strand is solved at full quality.
how: HairLod makes a head's motion (solver iterations, down to none) follow its distance to the viewer, with near, far, far motion and solid distance as settings; off by default.
purpose: Turn it on for crowds and give the camera position each frame; tune the distances to where hair stops being looked at.
settings:
  - name: HairLod.enabled
    default: 0
    range: 0 or 1
    does: Switches the distance rule on; off leaves every hair as it always was.
  - name: HairLod.nearDistance
    default: 4
    range: metres
    does: Full hair motion up to this distance.
  - name: HairLod.farDistance
    default: 25
    range: metres
    does: From here on a head gets farMotion.
  - name: HairLod.farMotion
    default: 0.35
    range: 0 to 1
    does: The motion of far hair; fewer solver iterations, down to about a third.
  - name: HairLod.solidDistance
    default: 0
    range: metres, 0 = never
    does: Past this the hair is solid (not simulated, no physics cost).
proof: []
---

## What happened

The profile of one physics step with hair showed about 80% of the cost in Jolt's solve of the strand soft bodies, linear in the number of heads (16 long-haired heads: 5.58 ms a step).

## The fix

`RigidWorld::setHairLod` and `setHairViewer`; the cloth system sets each hair's motion from its head matrix's distance (in tenths, so the solver is touched only when a level changes). The game's `setHairMotion` stays the most a hair moves.

## How to check it

`HairLod.*` tests (the curve, the game's value as the maximum, off does nothing). Timing: `HairLod.DISABLED_PrintsWhatTheLodSaves`: off 5.58 ms, on 4.72 ms, with hair past 36 m solid 3.67 ms. Look: far hair moves less; needs a near/far side-by-side on the PC.

## Lesson

Level of detail applies to physics too: the cheapest simulation is the one nobody looks at, so let distance drive iterations, and make every distance a setting.
