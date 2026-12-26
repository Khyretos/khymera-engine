---
id: animation/a-carried-piece-has-four-grips
title: "A carried piece has four grips, and a wide plank rests on the forearms"
area: animation
kind: technique
status: open
date: 2026-12-01
tasks: [158]
tags: [carry, grips, arms, clipping, plank, kreative-destruction, shared-player]
what: "Kees: a wide plank clipped the forearms (54-63 mm in): it was held at the fingertips like a plate. People carry things in different ways: on level palms and forearms, overhead with the arms up, under the arm, on the back. The body should try them and keep the one that clips least, and a button changes the grip."
why: "Three bugs on the way. (1) The body was measured from the game's idle clip, whose bones come from another skeleton: the shoulders 0.86 m up instead of 1.46, so every grip but the front one missed the piece. (2) poseCarry took the way to the piece as forward: under the arm the piece is to the right, so the hands aimed a quarter turn round, 1 m out. (3) The game's drawn-face fix (G163) measures its own front hold and threw the hands 0.14-0.5 m off a piece held any other way."
how: "PlayerBody::CarryGrip Front/Top/Under/Back, carryGrip(), carryPlace() (where the piece goes and which way each side lies), chooseCarryGrip() (two-bone arms, chest and head capsules scored by khy::fitGrip from the contact theory thread (khy/CarryFit.h): true depth in thin pieces, the spots it rests on and the overhang; lowest score plus a small grip cost wins; KHY_NO_CARRY_FIT=1 gives the old box check), bodyMeasures() from the rest pose, gripHand() per grip. Front cradle: a flat piece too wide for its sides goes on level forearms from the elbows (just ahead of the belly) with the palms flush under it (cradleElbow), 4 contacts. Under: on edge along the right side (or the left, carryUnderSide), its top in the armpit, the arm over it, palm flat on its outer face. Top: on raised palms. Back: the trunk bends 35 degrees. Slots re-chosen for 45 frames after a regrip. RigidWorld::setCharacterIgnore: the carried piece passes through its carrier's capsule. KHY_NO_CRADLE=1 gives the old front hold."
purpose: "Any piece is carried in the way a person would, and the player can pick the grip that feels right."
proof: [engine/include/khy/CarryFit.h, games/template/animation/PlayerBody.cpp, games/template/animation/PlayerBody.h, engine/src/backends/jolt/JoltWorld.cpp]
source: "Kees's reference photos 2026-12-01 (carrying planks, sacks, boards); KD tests/carry_poses.lua (local) with player.handsInPiece"
related: [physics/a-step-up-keeps-the-walking-speed]
---

[theory] until a PC run. KD's 2 m x 0.4 m wall plank, arms in the piece at worst over 120 frames (60 standing, 60 walking), frames over 0.5 mm: front 54-63 mm in every frame before, now 28 of 119 frames (the walk's bob; standing it rests flush); top 0 mm (fingertips 36-52 mm); under and back still 72 mm at worst (the upper arm through the plank in some frames): next. The scorer now predicts front 22 mm where the real hold measured 51-63. With the carry fit on the plank: front 21.9 mm, rests on 4 parts, score 36.9; top 122 (nothing rests, all overhang); under 115; back 164. A flatter chest (two capsules side by side, 11 cm thick, in place of one of radius chestHalf) took the chest out of the plank in front: front 14.0 mm (left upper arm), score 24.0.
