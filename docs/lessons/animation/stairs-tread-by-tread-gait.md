---
id: animation/stairs-tread-by-tread-gait
title: "Stairs: step tread by tread, the back leg swinging past the front one"
area: animation
kind: fix
status: queued
date: 2026-11-16
tasks: [122i]
tags: [stairs, steps, gait, toe probe, step-to, skip, clearance, knee]
what: "On walk_demo's stairs the walk clip's own steps (0.8 m, a fixed cadence) landed anywhere on the 0.4 m treads: feet side by side on one tread (\"parallel\"), a step back down, an early plant on the first stair (\"a toddler\"), toes up to 19 cm inside a riser, and the body shaking."
why: "A person on stairs puts one foot per tread and the back leg swings past the front one to the next tread; slower, both feet meet on a tread; faster, a tread is skipped. Anything else reads as wrong at once, and a foot in a riser breaks the rule that nothing passes through anything."
how: "StairGait (engine/include/kke/StairGait.h) takes the feet over from the clip on stairs. The ground along the walk is sampled and cut into treads at every riser; only the back foot swings, to the tread n past the standing foot, n from the pace (speed / (cadence 2 steps/s x tread depth), 1 or 2), and below stepToSpeed 0.35 m/s onto the standing foot's tread. A landing must be within maxReach 0.96 of the leg from where the hip will be and the swing leg may fold only so far at its peak: a tread out of reach or too high to clear is not taken, a nearer one is. The flight rises first, travels after and comes down last, its peak clearing every edge by clearance 0.05 m; in flight the toe probe looks at heel, middle and toe tip, where the foot is and 4 cm ahead, and lifts the foot over any ground under it. The planted back foot rolls onto its ball (heelLift 0.08 m), its toes bent back to stay flat. Steps on the floors at both ends (approach steps) bring the feet to the first tread at the walk's own length, so there is no short plant. CharacterIk blends the clip's feet out (FootPlacer off), stands the hips up until the legs are nearly straight (stairStandReach 0.94, at most stairMaxRaise 0.12 m) and drops them only as far as a leg needs, on a critically damped spring. Running (two treads a step) the swing follows the steps up instead of rising first (a cone ahead of the toe, 1.4 m up per m, lifts it before each riser; up-first put the foot at the hip's height under the body and the leg turned over 150 degrees in a frame), the body is carried up through the swing, and the foot behind leaves earlier (the body 0.7 of the step behind as the front foot lands). Over quickSteps 1 m/s there is no pause on both feet and the swing is shorter (down at a run the feet fell behind the body until the character knelt at the bottom). A landing sits on the ground under the sole, not on the tread's height (the floor past walk_demo's stairs is a dune slope: the feet climbed into the air). Going down, the hips' height is smoothed (critically damped, 0.08 s) and the body lowered through the swing. PlayerModule slows the walk to a stair pace (walk 0.9, run 1.7, sprint 2.3 m/s up; 0.8, 1.2, 1.4 down) so the steps stay human."
purpose: "Any character walking or running up or down stairs, a ladder-like ramp of steps, kerbs in a row."
kees: "the legs will go each on one step ... Depending on the velocity, you either step 2 times on the same step, or you step next step over ... it shouldn't stop parallel ... some kind of point indicating the tip of the foot. And if it hits a wall ... it tries to go over it ... If it cannot go over it, it will continue with the step."
source: "Kees 2026-11-15 21:57, on walk_demo after 122h. Johansen 2009, Automated Semi-Procedural Animation for Character Locomotion, ch. 5 (footsteps planned at lift-off, flight paths); runevision LocomotionSystem (MPL-2.0, learnt from, nothing copied)."
settings:
  - name: "StairGait::Settings cadence"
    default: "2.0 steps/s"
    range: "1.5 to 2.6"
    does: "how many treads a step covers at a pace"
  - name: "StairGait::Settings stepToSpeed"
    default: "0.35 m/s"
    range: "0 to 0.6"
    does: "under it both feet meet on each tread"
  - name: "StairGait::Settings clearance"
    default: "0.05 m"
    range: "0.02 to 0.1"
    does: "how far the sole stays over every edge"
  - name: "StairGait::Settings heelLift"
    default: "0.08 m"
    range: "0 to 0.12"
    does: "the push-off's heel rise on the back foot"
  - name: "CharacterIk::Settings stairStandReach / stairMaxRaise"
    default: "0.94 / 0.12 m"
    does: "how tall the hips stand over the legs on stairs"
  - name: "KKE_STAIR_GAIT"
    default: "1"
    range: "0 or 1"
    does: "0 = the 122h stairs (for before pictures)"
  - name: "KKE_STAIR_TRACE"
    default: "off"
    range: "1"
    does: "a line a frame for tools/anim_weight/stair_trace.py"
proof: [tests/test_stair_gait.cpp, tools/anim_weight/stair_trace.py, showcase/3d-gameplay/task122i/]
related: [animation/stairs-one-foot-over-the-other, animation/plan-each-step-onto-one-tread, animation/stairs-body-rises-after-the-foot]
---

## Lesson

On stairs, plan footsteps per tread, one foot at a time: the back foot
swings past the front one, its flight clears every edge and a toe probe
keeps the sole out of the risers.

## Proof (cloud harness, walk_demo stairs station, 450 frames)

`python3 tools/anim_weight/stair_trace.py` on a `KKE_STAIR_TRACE=1` log:

| | 122h (KKE_STAIR_GAIT=0 KKE_STAIR_BODY=0) | 122i |
|---|---|---|
| treads past the other foot per landing | -1: 2, 0: 3, 1: 7, 2: 4 | 0: 1 (the top floor), 1: 10 |
| changes of foot | | 10 of 10 |
| toe tip inside a step | 87 foot-frames, 19.2 cm | 0 |
| pelvis worst acceleration | 138 m/s^2 | 79 m/s^2 |
| ankles worst acceleration | 709 m/s^2 | 261 m/s^2 |
| pose pops walking up (after the spawn) | 3 | 1 (calf 26 degrees) |

Down (START=stairsdown): 10 landings, all one tread past the other foot, no toe in
a step, pelvis worst 60 m/s^2, 1 pop (34 degrees, turning at the top). Running
down: 10 of 10 one tread, pops at most 38 degrees (before: legs turned 100-170
degrees in a frame and the body knelt at the bottom). Running up: 4 two-tread
steps, no pop over 42 degrees (before: 150).

Unit tests: walk up and down one tread per foot, legs alternating; a run
skips treads; slow, the feet meet; no sole more than 1.5 cm into a step;
off the stairs the clip has the feet again.
