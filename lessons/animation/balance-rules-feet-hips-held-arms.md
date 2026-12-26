---
id: animation/balance-rules-feet-hips-held-arms
title: "Balance rules: hips over the standing foot, never both feet ahead, held arms steady"
area: animation
kind: fix
status: queued
date: 2026-11-23
tasks: [218]
tags: [balance, hips, pelvis, kerb, stairs, run, start, feet, ik, held, carry, arm, swing, weight]
what: "Stepping off a kerb into a run, one leg kicked straight out ahead and both feet were ahead of the hips; the hips dipped over a kerb; an arm holding a lantern or hammer swung with the walk."
why: "A body that is out of balance looks broken at once. Friends judging the game see it in the first minute: kerbs and run starts are everywhere, and so are carried things."
how: "Hard rules, not tuning (engine/src/animation/procedural/, README.md there). Hips: only a standing foot (sole within 2 cm of its floor) decides how low the hips go (FootPlacer, CharacterIk::standTall, the stair legs); the stand-tall height is over the floor of the foot that took the weight last, probed under its ball and its ankle (a ball over the kerb's edge read the street), and the eased rise follows the origin down a kerb. Balance.cpp: a swinging foot goes no further than balance.aheadMax (0.10 m) ahead of the pelvis while the standing foot is already that far ahead; a foot letting go of its hold goes no further ahead and no higher than both the held spot and the clip's foot (the hold's gap added to a clip foot already swinging forward was the kick). A spawned body counts its low feet as standing in the first frame. HeldArm.cpp: CharacterIk::holdSteady(side, kg) holds the hand at the clip's average from the chest (two passes of exponential smoothing, longer for heavier items), its turn too, and shifts the pelvis against the weight by the lever rule (kg x distance / (body + kg), at most 6 cm)."
purpose: "Every character with the starter body: walking, running, kerbs, stairs, carrying. Lua player.hold{kg = ...} gives the weight."
kees: "you always try to have your optimal height based on the ground you're touching with your feet ... both legs not on the ground means no balance ... you don't sway the arm that is holding that ... like a gimbal"
source: "Bug 218-34, Kees 2026-11-23 with screenshots (destruction demo, Kreative Destruction). Perry & Burnfield, Gait Analysis (2010); Winter, Biomechanics and Motor Control of Human Movement."
settings:
  - name: CharacterIk::Settings balance.aheadMax
    default: "0.10"
    range: 0.05 to 0.2 m
    does: how far ahead of the hips a foot may be while the other one is too
  - name: CharacterIk::Settings steady.halfLife / heavyHalfLife / heavyKg / lightKeep
    default: "0.25 / 0.6 / 8 / 0.25"
    range: C++ or the game's PlayerBody
    does: how steady a held item's hand is, light to heavy, and the swing a light item keeps
  - name: CharacterIk::Settings steady.bodyKg / shiftMax
    default: "75 / 0.06"
    range: kg / m
    does: the weight shift against what the hands hold
related: [animation/a-kerb-is-not-a-flight-of-stairs, animation/stairs-tread-by-tread-gait]
---

## Lesson

Write the body's balance as rules a test can count (frames with both feet
ahead, frames with no foot down, the hips over the standing foot's floor),
then make each layer obey them. Only a foot that carries weight may set
the hips. When two corrections add up (a hold's gap on top of the clip's
own swing), clamp the sum to what either would do alone.

## Proof (cloud harness: tests/test_kerb_gait.cpp, tests/test_held_arm.cpp, UAL clips)

Run start standing at a 5 cm kerb: frames with both feet ahead 7 -> 0, no
foot down 1 -> 0 (flat ground too); the forward kick (a foot 0.39 m ahead
at 0.37 m high, the clip's own -0.10) is gone; hips over the standing foot
at the lowest, starting off the kerb 0.773 -> 0.785 m (flat start 0.797).
Walking over the 5 cm kerb, the hips over the standing foot (the lower one
in double support) 0.839 m at the lowest, flat ground 0.853. Held: the hand's
swing along the walk 0.38 m free, 0.075 m with 1 kg, 0.046 m with 10 kg;
the hips 3.4 cm away from a 10 kg item, 2 cm back for 20 kg in both hands.
Gait, stair gait and footstep tests unchanged or better.
