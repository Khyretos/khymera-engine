---
id: physics/a-step-up-keeps-the-walking-speed
title: "A step up keeps the walking speed across the step's edge"
area: physics
kind: fix
status: open
date: 2026-12-01
tasks: [243]
tags: [stairs, character, capsule, step-up, speed, jolt, stairs-proof]
what: "Kees: running up stairs should look smoother and faster. Traced: up a flight the capsule's speed swung 0.6 to 2.75 m/s once a step (1.24 m/s average against a 1.76 m/s limit): a stall and a surge on every tread."
why: "Two causes. (1) Jolt's stair walk steps the capsule up only until its round bottom sits on the step's edge; the rest of the climb is the bottom riding that edge like a slope, and the controller slides the flat walk along it, losing the part that points into it (half the speed for 12 frames). (2) Locomotion's wall rule (a run into a wall builds no speed) read that stall as a wall and held the asked speed to the measured one, so it climbed back at the acceleration rate."
how: "RigidWorld::CharacterDesc::constantFloorSpeed (on by default, like Godot's CharacterBody3D floor_constant_speed): on the ground the walk gets the lift that keeps its speed across, from the ground and every walkable contact low on the capsule it walks into (a step's edge), never more than the walk itself; the lift is taken out of the velocity after the move and a body it carried off the ground is put back on it (StickToFloor), so it never hops a tread. Locomotion skips the wall rule for 0.15 s after the feet went up on the ground. Since the capsule now really runs at the stair gait's limit, StairGait::Settings::upPaceShare 0.85 holds the pace up a flight under the top cadence (at 1.0 the feet fell behind, hips 0.29 of standing) but never under a walk (upPaceFloor 1.2 m/s: MotionSuite's steep flight at 1 m/s kept only 91% at the share alone), and PlayerBody never wants the drawn body above the capsule while climbing (the hard stop there jerked the pelvis). Final stairs proof (640x360): walk up 4.3 to 3.6 s, run up 3.6 to 3.3 s, squat frames 33 to 5 (0 in the run ups), pelvis jumps 33 to 45. KHY_NO_FLOOR_SPEED=1 runs the old walk from the same build."
purpose: "Up stairs and slopes the body keeps the pace the player asks for, so a run up a flight is one steady motion."
proof: [engine/src/backends/jolt/JoltWorld.cpp, engine/src/Locomotion.cpp, engine/include/khy/RigidWorld.h, engine/include/khy/StairGait.h, games/template/animation/PlayerBody.cpp]
source: "stairs proof 2026-12-01 (tools/anim_weight/stairs_proof.sh, KHY_STAIR_TRACE=1: cap, v, cmd per frame); Godot CharacterBody3D floor_constant_speed (docs.godotengine.org, idea only)"
related: [animation/steep-stairs-step-one-tread-at-a-time, animation/a-standing-body-pulls-its-far-foot-back]
---

[theory] until a PC run (cloud, 320x180 trace runs). First version put the slope lift from the ground normal only and kept it in the velocity: the capsule flew over each tread (13-20 frames off the ground, the stair gait dropped). With the ground normal alone the edge contact (ahead of the ground contact) still cost a 2-frame dip to 1.1 m/s; counting the low walkable contacts too removed it. A riser is too steep, so it never lifts: that stays Jolt's step-up (lifting against it held the capsule on the first step).

Pace test (2026-12-01, three paces side by side): upPaceShare 1.0 squats in the run up, 0.72 squats again in the run up after a turn, 0.85 none. Pelvis jumps rose 33 to 60 with the faster climb (the lead foot's tread above the capsule for a few frames, then a hard stop): wanting the body never above the capsule took them to 45. Left: the 12 remaining jumps over the old run.
