---
id: animation/stair-feet-never-jump-a-frame
title: "Stair feet never jump in one frame: probes look only where the foot goes"
area: animation
kind: fix
status: queued
date: 2026-11-24
tasks: [218]
tags: [stairs, feet, swing, probe, lift, knee, soft ik, heel, twitch, verifier]
what: "Walking up stairs the legs jerked: a foot shot up 15 cm in one frame just before it landed and dropped 17 cm as it landed; at every lift-off the ankle jumped 4 cm; a leg reaching for the tread above snapped straight and bent again, the knee 16 cm in one frame."
why: "Kees: 'when you walk on the stairs and then suddenly the legs go off balance ... what triggers this? And then adjust accordingly.' A jerk on every step reads as broken."
how: "Found frame by frame with the motion verifier (KKE_VERIFY_DUMP=2 on the stairs scenario: ankles drawn and in the clip, knees). StairGait: the toe probe looked a fixed 4 cm ahead, so at lift-off by a riser and on landing with the next riser just past the toe it saw the tread above; now it looks as far as the foot goes in 80 ms, never past where it lands, and its lift (and the over-the-steps cone's) is eased in and out at max(2, 2 x speed) m/s. The cone's far bound is the toe's own (as the landing height). CharacterIk::stairLegs: the heel roll's ankle shift now unrolls with the foot in the air instead of vanishing at lift-off, and the legs reach softly past 97% of their length (soft IK) instead of snapping straight."
purpose: "Every body on stairs (the starter player and the games copied from it, walk_demo)."
kees: "when you walk on the stairs and then suddenly the legs go off balance, just like, okay, this shouldn't happen. What triggers this?"
source: "Kees 2026-11-24 voice note. Soft IK: Andy Nicholas, 'Soft IK' (2014)."
settings:
  - name: StairGait toe probe look-ahead
    default: "min(4 cm, 80 ms of the foot's way), never past the landing"
    range: code (StairGait.cpp)
    does: how early a foot lifts for the riser in front of it
  - name: StairGait probe lift speed
    default: "max(2, 2 x body speed) m/s"
    range: code
    does: how fast the probe and the cone may lift a foot over its planned flight
  - name: stairLegs soft reach
    default: "3% of the leg"
    range: code (CharacterIk.cpp)
    does: the leg eases in past 97% of its length instead of going straight
related: [animation/verify-procedural-motion-frame-by-frame, animation/plan-each-step-onto-one-tread, animation/a-riser-is-climbed-eased-never-in-one-frame]
---

## Lesson

A probe that changes a position must only look where the thing is about
to be, and its correction must be eased. Any layer term that exists only
in one state (planted) must fade with the state, not switch off.

## Proof (tests/test_motion_verifier.cpp, 8 stairs up at a walk, 1.2 m/s)

Frames with a twitch 131 -> 97 of 240; the worst calf acceleration 758
-> 313 m/s^2 (limit 60); the landing jump (+15 cm then -17 cm a frame),
the lift-off jump (4 cm) and the knee snap (16 cm) are gone. Stairs down
at a walk: no joint, balance or airborne frame. StairGait, KerbGait and
Gait tests pass. Still open: jogging 8 stairs at 3 m/s (down: feet fall
behind, knees bend backwards; up: the swing foot 7 m/s past the clip).
