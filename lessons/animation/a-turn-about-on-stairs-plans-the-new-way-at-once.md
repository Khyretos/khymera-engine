---
id: animation/a-turn-about-on-stairs-plans-the-new-way-at-once
title: "A turn about on the stairs plans the new way at once"
area: animation
kind: fix
status: open
date: 2026-11-30
tasks: [241]
tags: [stairs, stair-gait, turn, jog, squat, stairs-proof]
what: "The stairs proof's quick turns: feet 14-20 cm inside the risers walking up after a run down, and splits walking down after a walk up (both feet planted two treads behind, hips 45 cm low). 553 squat and 112 sunk frames."
why: "StairGait held the walk's way while a foot was in the air, so turning about mid-flight it kept planning the old way. A jog (the clip's legs) was kept to the end of its flight, past a turn about, so a walk up the same flight ran on the clip's legs."
how: "The way flips at once when the wish turns against it, foot in the air or not. A jog ends at a turn about and is chosen again for 0.6 s from the player's wish (the gait holds the body to its steps' pace). Squat 553 to 356, sunk 112 to 4, soles 224 to 111."
purpose: "Turning about anywhere on a flight, the steps go the new way from the next one."
proof: [engine/src/animation/procedural/StairGait.cpp, engine/include/khy/StairGait.h]
source: "stairs proof 2026-11-30 (tools/anim_weight/stairs_proof.sh, quick turns f2500-2700)"
related: [animation/a-sole-is-cast-as-its-hull-onto-what-it-stands-on, animation/a-stair-foot-reaches-from-where-the-body-will-really-be]
---

[theory] until a PC run (cloud, 320x180). Each change alone measured: ending the jog at a turn only (squat 696: the run down after it then used the stair steps at a capped pace), plus the wish deciding (964: walking down the steps left a foot behind), plus maxCadenceDown 1.6 (736), plus the way flipping at once (324). maxCadenceDown went back to 2.5 (356): at 1.6 a plain walk down was a jog, the clip's legs, and the stair tests (a walk down steps tread by tread) failed. Left: squats on the walk and run up (30-60 frames each) and the turn about at the bottom (41).
