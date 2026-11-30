---
id: animation/a-stair-foot-reaches-from-where-the-body-will-really-be
title: "A stair step lands within reach of where the body will really be"
area: animation
kind: fix
status: open
date: 2026-11-30
tasks: [241]
tags: [stairs, stair-gait, reach, intent, squat, stairs-proof]
what: "Kees 2026-11-30: the stairs only slightly better (868 squat frames). Setting off up them at 0.3 m/s with the wish at 1.6, a foot landed 68 cm ahead and two treads up; the hips came down 28 cm in two frames to reach it (f169)."
why: "StairGait planned the landing's reach from the hip carried at m_speed, the higher of the body's pace and the player's wish (intention leads the steps' timing). The body cannot get there in the swing, and stalls at each riser on top."
how: "StairGait: the reach test's hip goes by the body's own pace plus a start-up of Settings::startAccel (4 m/s^2) over the swing, never past the planned pace; the timing still uses the wish. A farther tread out of reach takes a nearer one. Stairs proof squat frames 868 to 547 (cloud, 3300 frames)."
purpose: "Every stair step: a foot lands where the leg reaches from the hips as they will be, so the hips never drop to fetch it."
proof: [engine/src/animation/procedural/StairGait.cpp, engine/include/khy/StairGait.h]
source: "stairs proof 2026-11-30 (tools/anim_weight/stairs_proof.sh, f169 trace)"
related: [animation/on-stairs-the-step-is-due-when-the-body-would-fall-past-the-foot]
---

[theory] until a PC run. Tried and dropped the same day: keeping the last measured pace on a step-up frame (Locomotion; squat frames 1060), and stepping the capsule onto a riser by hand ahead of Jolt's round-bottom ride (JoltWorld; 763, the run up much worse). The capsule still stalls at each riser (1.6 to 0.5-0.8 m/s for 6-10 frames): its round bottom rides the edge as a slope, and Jolt's walk-stairs only steps off a steep face. Next: that stall, and the quick turns.
