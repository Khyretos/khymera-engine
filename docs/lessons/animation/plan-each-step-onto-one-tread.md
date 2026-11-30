---
id: animation/plan-each-step-onto-one-tread
title: "Stairs: plan each step as the foot lifts, so the whole sole lands on one tread"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122g]
tags: [stairs, steps, footstep, prediction, foot, float, ik]
what: "On the stairs the feet floated over the steps and landed across a step's edge (heel on one tread, toes over the next riser)."
why: "A foot that hangs in the air or over an edge is the first thing anyone sees on stairs; feet planted flat on the treads make the climb look heavy and real."
how: "Two fixes in FootPlacer. (1) The float: the feet's height offsets are eased in model space, and the body rises a step while a foot swings, so the landing foot stayed 3-5 cm over the tread and the foot lock held it there. Each frame the body's own rise (CharacterIk -> setBodyRise) is taken off the offsets. (2) The plan (after Johansen 2009, ch. 5): when a foot lifts, predict its landing (the clip's landing spot plus body speed times the swing time left), sample the ground every 2 cm along the walk round it, and take the smallest shift (planFoothold 0.2 m) where heel to toe lies on one tread, preferring a tread the other foot is not on. Look again at 40 % of the swing but keep that tread (re-planning freely flip-flopped between -0.2 and +0.14 m because the body rises mid-swing: heights are judged from the other foot's floor, not the model origin). Ease the shift in over planReach (65 %) of the swing; the swing aims at the planned tread's height. Unlike the 122c foothold fit (removed), this plans once per step from a prediction, so it does not chase edges or see slopes as stairs."
purpose: "Any character walking up or down stairs, kerbs or terraced ground: the step plan is on by default (planFoothold 0 turns it off)."
kees: "it still struggles a lot with stairs ... the feet are not planted under stairs, they're actually floating under stairs"
source: "Kees 2026-11-15 13:28 UTC, on walk_demo after 122e. Papers he sent: R. S. Johansen, Automated Semi-Procedural Animation for Character Locomotion (Aarhus 2009) and the MPL-2.0 Locomotion System (github.com/runevision/LocomotionSystem; learnt from, reimplemented, nothing copied); Kovar, Schreiner, Gleicher, Footskate Cleanup for Motion Capture Editing (SCA 2002: the foot lock idea, already in CharacterIk); Rosen, An Indie Approach to Procedural Animation (GDC 2014); Abdul Karim et al., Procedural Locomotion of Multilegged Characters in Dynamic Environments (2013)."
settings:
  - name: FootPlacer::Settings planFoothold
    default: 0.2
    range: 0 to 0.3 (m; 0 = no plan)
    does: how far a planned step may be moved to land on one tread
  - name: FootPlacer::Settings planMargin / planHeelBack / planReach
    default: 0.035 / 0.06 / 0.65
    range: C++
    does: kept off each edge (m), heel behind the ankle (m), share of the swing the shift eases in over
related: [animation/stairs-one-foot-over-the-other, animation/walk-tall-with-a-straight-stance-knee, animation/real-weight-starts-stops-and-planted-feet]
---

## Lesson

Decide where a foot lands when it lifts, not when it touches down: predict
the landing, move it onto one tread, and keep that choice for the step.
Ease height offsets in the space the ground is in, or a rising body leaves
the feet in the air.

## Proof (cloud harness, tests/test_gait.cpp, 0.2 m risers, 0.4 m treads, 1.6 m/s)

Gait.FootstepsPlannedOntoOneTreadEachAndTheSolesOnIt. Frames with a sole
across a step's edge 7 -> 0; twitch frames 64 -> 39; sole gap 8.5 -> 5.8 mm
mean (rise fix alone 3.1 mm; the plan adds push-off frames to the mean).
Flat ground and slopes unchanged (0.9 and 3.4 mm). At 1.6 m/s a stride
(0.7-0.85 m) still covers two 0.4 m treads: one foot per step, every other
tread, which is how people take stairs that shallow too.

## Soucouyant result (2026-11-15)

Merged at 370748d2 (task 122g); the build and tests passed on soucouyant, videos pending in /media/development/Software/khymera-engine/showcase/3d-gameplay/task122g/.
