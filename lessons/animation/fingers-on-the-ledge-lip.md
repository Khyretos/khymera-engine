---
id: animation/fingers-on-the-ledge-lip
title: "Fingers on the ledge lip: knuckles on the corner, fingers solved against the block"
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [121c]
tags: [ledge, hang, hands, fingers, ik, pops, clipping, joint-limits]
what: In the braced hang the fingers curled in the air above the ledge top or dipped into it, and a burst of right-arm pops came at the start of the hang.
why: Kees noticed the finger placement was "a little bit off"; hands on an edge are a close-up moment, and he hates clipping and twitching.
how: The hand is placed by its knuckles on the lip (not its wrist on the top), then a new EdgeFingers solver bends each finger joint against the block's round corner until the pads touch with a 1.5 mm squeeze, within human joint ranges and speed limits; a hand a fading layer still held is handed to the clip in body space.
purpose: Any hand that holds an edge (ledge, wall top, crate rim, windowsill) can use khy::EdgeFingers after the arm IK.
source: Kees 2026-11-14 17:20 on 121b; cloud runs with the PC clip set, task 121c
settings:
  - name: KHY_EDGE_FINGERS
    default: 1
    range: 0 or 1
    does: 0 leaves the clip's fingers (the before)
  - name: EdgeFingerSettings::squeeze
    default: 0.0015 m
    range: 0 to 0.004
    does: how far the pads press into the top (skin giving, not hovering)
  - name: EdgeFingerSettings::maxSpeed / openSpeed
    default: 9 / 15 rad/s
    range: 4 to 20
    does: joint speed for curling onto / opening out of the block (a pop is 20+ degrees a frame)
  - name: EdgeFingerSettings::maxAccel
    default: 300 rad/s^2 (twice opening)
    does: starts and stops of a finger joint, so it brakes onto its target
  - name: PlayerBody kKnuckleIn / knuckleUp
    default: 0.008 m / 0.020 m
    does: where the knuckles sit on the lip (in from the face, up from the top)
  - name: PlayerBody kHandoffSeconds
    default: 0.25 s
    does: how long a hand a layer held takes to come back to the clip in body space
proof: [showcase/3d-gameplay/task121c/]
related: [animation/ledge-hang-hands-on-the-edge, animation/hands-stop-at-surfaces, animation/human-joint-limits]
---

## What happened

On the 121b build the hands held the ledge with the wrist on the top and the palm turned up, so the
knuckles were about 9 cm above the top and the clip's fingers curled into a fist in the air (or, as
the clip curled them, dipped into the top). In the cloud ledge run with the PC clip set, a finger was
more than 5 mm off the block in 538 of 742 hand frames and more than 3 mm inside it in 211, mean gap
8.6 mm, deepest 43.8 mm. The start of the hang had a burst of 7 pops up to 78 degrees, most on the
right arm.

## The fix

- `engine/include/khy/EdgeFingers.h`, `engine/src/EdgeFingers.cpp`: the held corner is a block with
  a round edge (`EdgeSolid::distance`). Each finger is bent knuckle first, then the middle joint, then
  the tip, both ways: curl until the pads touch (minus `squeeze`), or open until the finger is out of
  the block. A finger that can't reach the block keeps the clip's bend (no fist in the air). Joint
  ranges are human (fingers -25..90, -5..105, -10..75 degrees). The speed and acceleration limits act
  on the bend as drawn (clip plus correction), so a fast clip curl can't dip the finger in either.
  The curl axis is the hand's side axis, not a per-finger one (that flipped between frames: pinky pops
  of 30 to 45 degrees).
- `games/template/PlayerFingers.{h,cpp}`, `PlayerBody.cpp` (gripEdge): the hold puts the knuckles on
  the lip, 8 mm in and a finger radius plus 2 cm up, so the fingers can lie on the top. A hand out
  over the face keeps its fingers clear of it on the way back (up to 7 cm). The ledge "inside"
  measure now uses the round-corner distance.
- The pop burst: the hang starts while the body still turns on the spot, and a wall touch fading out
  in world space dragged the right arm round. The hand now goes from where it was drawn to the clip
  with the gap fading in body space over 0.25 s.

## How to check it

`tests/test_edge_fingers.cpp` (6 tests: corner distance, curl onto the top, open out of the block,
far fingers keep the clip, speed limits on catch and let-go, let-go returns the clip exactly).
`KHY_ANIM_STATS=1` logs "fingers on the edge" lines; `tools/anim_weight/record_121c.sh` records the
close before/after videos. Cloud, ledge run: finger off 538 -> 49 frames, in 211 -> 20, mean gap
8.6 -> 1.3 mm. Full weight tour: off 658 -> 52, in 211 -> 18; hang-start pops 7 -> 5 (worst 78 ->
43 degrees). Cost about 0.15 to 0.3 ms a frame on lavapipe's CPU.

Still open: the left palm heel rests about 1.3 cm into the face just under the lip in some frames
(the arm IK can't take the wrist further out), and 5 pops remain at the hang start (the body's turn
on the spot when the hang begins).

## Lesson

Place a gripping hand by its knuckles on the edge, not by its wrist, then solve each finger against
the solid with joint ranges and speed limits on the drawn angle; and hand a layer's hand back to the
clip in the body's space, not the world's.

## Soucouyant result (2026-11-15)

Merged at 28abc09c: the fingers hook over the lip (gap 8.6 -> 1.4 mm) and
the pops at the start of the hang went from 7 to 2. Regressions against
121b, now in task 122c: the hand or forearm is more than 1 cm inside the
ledge in 75 of 504 frames (worst 20.9 cm at index_01_l, possibly placed
fingers being counted), the tour foot slide is 4.48 cm per step (122b had
0.29), and 250 frames are past the twitch limits.
