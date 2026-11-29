---
id: animation/a-riser-is-climbed-eased-never-in-one-frame
title: "Stairs: a foot never goes up a riser in one frame, even with its sole still down"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122h]
tags: [stairs, steps, foot, knee, pop, shaking, ik]
what: "Going up the walk demo's stairs the character shook: once a step a knee turned 50-63 degrees in one frame (22 pose pops on the stairs, 10 of the route's 30)."
why: "A knee that snaps is the shaking Kees sees on stairs; a climb only looks balanced when each leg's motion is smooth."
how: "Found with a per-frame trace of each leg (lock state, the FootPlacer offset, its floor): as a foot starts its swing the clip still has its sole on the floor (under 2 cm) while it moves forward, so the toes slide over the next tread's edge. FootPlacer took the new floor as the floor of a planted foot and put the foot up the whole riser at once (16 cm, offset -0.108 -> +0.055). The swing's rise limit (swingRiseSpeed) only held for feet whose clip sole was up, and it was measured from max(before, 0), so a foot held below the model's origin (the body had risen a step) could jump to the origin's height in one frame anyway. Now a floor that comes up more than stepUpAtOnce (4 cm) in a frame is climbed at the swing's speed whatever the clip's sole says, from where the foot is, and the rise eases in (swingRiseAccel 60 m/s^2): 5 cm in the first frame still bent a near-straight knee 35 degrees. Small fits of a planted foot (under 4 cm) still happen at once."
purpose: "Every character on stairs, kerbs and steps (FootPlacer, on by default)."
kees: "the procedural animation to go up the stairs is very wonky still. You see the character shaking a lot."
source: "Kees 2026-11-15 21:57 UTC on the walk demo after 122g."
settings:
  - name: FootPlacer::Settings stepUpAtOnce
    default: 0.04
    range: 0.02 to 0.1 (m; 10 = the old rule)
    does: a floor coming up more than this in one frame is climbed eased even with the sole down
  - name: FootPlacer::Settings swingRiseAccel
    default: 60
    range: 0 to 200 (m/s^2; 0 = full swingRiseSpeed at once)
    does: how fast the rise speeds up to swingRiseSpeed
related: [animation/plan-each-step-onto-one-tread, animation/stairs-one-foot-over-the-other, animation/a-held-foot-settles-onto-the-ground]
---

## Lesson

"Planted" is the clip's word, not the ground's. When the floor under a foot
jumps by a riser, the foot is not standing there yet, whatever the clip says:
move it there over a few frames, starting slowly, because a near-straight knee
turns fast for a small change of the foot's height.

## Proof (cloud, walk_demo stairs station, KHY_FIXED_DT=60, 420 frames)

Pose pops made after the clip 22 -> 2 (the 2 left are the station's start,
the landing from the spawn); while walking 0. Unit test
AnimRig.AFloorComingUpARiserAtOnceIsClimbedEased: first frame under 3 cm
(the old rule: the whole 0.2 m), on the step after.

## Soucouyant result (2026-11-16)

Merged at 17d7d978 (0 warnings, 3184 pass). check_log passes for route, end, throw, riser and settle-after. Proof: showcase/3d-gameplay/task122h/. No pose pops on the stairs (10 in total, 7 after the clip; was 30).
