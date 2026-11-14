---
id: animation/foot-locking-and-ik-dead-zones
title: Locking planted feet in mocap, and a dead zone in IK
area: animation
kind: technique
status: merged
date: 2026-11-01
tasks: [121]
tags: [foot lock, mocap, ik, quaternion]
what: Captured feet slid while carrying the weight; after the lock they still slid 3.4 mm.
why: Planted feet are the base of weight in animation.
how: Detect planted runs, hold the mean point, two-bone IK with a knee pole; replace the 'shortest rotation' dot>0.99999 cut-off with the half-way quaternion.
source: thread lesson file lessons/foot-locking-and-ik-dead-zones.md
---

## The lesson as written by its thread

**Task.** Stop captured feet from sliding while they carry the weight.

**Recipe (tested in tests/test_mocap.cpp, MocapFeet):**
1. Get every foot's model-space position per frame: forward kinematics
   over the pose (`poseToModel`).
2. Planted = within 5 cm of the lowest foot AND horizontal speed under
   0.3 m/s (central difference). Keep runs of at least 0.1 s.
3. Hold point = mean of the run. Weight 1 inside the run; ramp down over
   0.1 s before and after so the foot lands on its spot and lifts off it.
4. Solve two-bone IK per leg to the hold point, with the pole out past the
   current knee: knee + (knee - midpoint(hip, foot)). This keeps the bend.
5. Put the foot's model-space rotation back afterwards:
   local = inverse(parentWorldRot) * originalWorldRot.
6. Do this before removing root travel (in-place). On an in-place walk the
   planted foot is supposed to move back at walking speed.

**The trap that cost the most time.** After the lock, the feet still slid
3.4 mm. Debug output showed some frames that should have been locked
coming out byte-identical to the input. The cause was the IK's
"shortest rotation" helper:

    if (dot > 0.99999) return identity;   // acos is unstable near 1

That cut-off means turns under 0.26 degrees are ignored. At the end of
a 0.75 m leg that is 3.4 mm. The fix is the half-way quaternion, which is
exact for tiny angles: q = normalize(quat(1 + dot, cross(from, to))).
Keep the special case only for nearly opposite vectors.

**How to spot it yourself:** a solver that stops a few millimetres short
with no pattern, and some frames identical to the input. Search the code
for threshold early-outs near 1 on a dot product.

**Check:** the test walk skates 3 cm per step. Slide before: 1.5 cm.
After: under 1 mm. The swing frames are unchanged to 1e-5 m.

From the thread lesson file lessons/foot-locking-and-ik-dead-zones.md.
