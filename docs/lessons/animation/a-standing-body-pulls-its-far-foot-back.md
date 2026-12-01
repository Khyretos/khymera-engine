---
id: animation/a-standing-body-pulls-its-far-foot-back
title: "A standing body pulls its far foot back, whatever the wish says"
area: animation
kind: fix
status: merged
date: 2026-11-30
tasks: [241]
tags: [stairs, stair-gait, turn, settle, squat, stairs-proof]
what: "Turning about at the foot of the stairs (Kees: \"in second 32 he does a deep dive into the ground\"): the hips 45 cm down for about a second, 38 squat frames, hips at 0.35 of standing on the PC."
why: "Two holes. The settle step (both feet back under a standing body) waited for the wish to stop, but turning about the wish already points up the stairs while the body stands; and it only fired with the feet far apart, while here both were ahead of the body (0.24 and 0.72 m), 0.48 m apart. And when the gait came on with a foot still up from the turn, it sent that foot 0.6 m on at a planned 0.5 m/s while the body stood."
how: "The settle also fires when the body itself has stood a quarter second (its pace under 5 cm/s), and also when one foot is over 0.45 m from the body. A foot in the air when the gait takes over is put down where it is if the body is all but standing (under 0.3 m/s). Turn about at the bottom 38 to 2 squat frames, its lowest hips 0.39 to 0.64; the whole run 53 to 42 (84 before this round)."
purpose: "A body that stands has its feet under it, so it never reaches for a foot it left behind."
proof: [engine/src/animation/procedural/StairGait.cpp, engine/include/khy/StairGait.h]
source: "stairs proof 2026-11-30 (tools/anim_weight/stairs_proof.sh, part 14, f1919-1979)"
related: [animation/a-turn-about-on-stairs-plans-the-new-way-at-once, animation/two-treads-a-step-only-where-two-treads-are-a-stride]
---

Confirmed on the PC 2026-11-30 (integration 40620d7d5, stairs proof on the GPU): the sit at the bottom gone, squat 84 to 42, jump 71 to 52. Cloud first (320x180). Measured alone: the far-foot settle only (turn 38, the run up after it 26 to 0), plus the standing-body clause and the put-down (turn 2). A variant planning the in-air foot at the body's own pace instead of putting it down gave fewer squats (31) but 9 sunk-foot frames in a quick turn, so it was not kept. Left: the walk up after the turns squats 7-9 frames, the run up 21 (these numbers swing with any change: the run is chaotic).
