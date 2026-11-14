---
id: animation/ledge-hang-hands-on-the-edge
title: "Ledge hang: hands on the edge, not in the corner"
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [121b, 121c]
tags: [ledge, hang, hands, pops, ik, mixamo, camera, clipping]
what: On the PC the hands sank into the ledge corner (455 frames), the feet slid 18.9 cm and there were 212 pose pops.
why: Kees hates clipping and wants weight in animations; a hang is a close-up moment where both show.
how: Hands on the edge at the grip spot (handsOnEdge), grips ease in from the clip hand, no IK pops on stairs and shimmies, the drawn body follows the capsule over steps, and a hang camera that shows the character.
purpose: Climbing and hanging in a game use the same grip-on-edge rule; test with the real clip set.
source: 121's PC run 2026-11-14 14:23; merged at 2fdc10a1
settings:
  - name: FootPlacer swingClearance
    default: 0.06 m
    does: foot clearance while swinging (stops the stairs-down knee flip)
  - name: FootPlacer minReach
    default: 0.5
    does: least reach before a foot target is used
  - name: teleport threshold
    default: 0.75 m a frame
    does: a bigger jump counts as a teleport, not a pop
proof: [showcase/3d-gameplay/task121b/]
related: [assets/test-with-the-target-asset-set, animation/hands-stop-at-surfaces]
---

## Result on the PC

Hand inside the ledge 455 -> 0 frames, foot slide 18.9 -> 2.1 cm, pops 212 -> 32.

## Cause

The cloud's Mixamo copy had no braced shimmy clip, so the cloud said 2 frames and the PC 380. With
the clip, gripEdge let the moving hand go on and off each step (arm pops, fingers in the corner), and
Hanging Idle was aligned 8 cm in and 6 cm down (elbows in the wall).

## Open (121c)

The fingers still sit a little off the ledge lip, and a right-arm burst at the start of the hang is
most of the 32 pops left. A feet-on-wall braced idle loop would look better than Mixamo's Hanging Idle.
