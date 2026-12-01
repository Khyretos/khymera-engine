---
id: animation/a-body-on-holds-is-one-engine-pose
title: "A body on holds is one engine pose, not the climb race's own"
area: animation
kind: fix
status: open
date: 2026-12-01
tasks: [158]
tags: [climbing, holds, ik, shared-player, climb-race, refactor]
what: "The pose of a climber on a wall (pelvis at the climber's hips, frog legs kept out of the rock, arms with a person's ranges round the body, hands turned onto each hold and fingers wrapped on it) lived only in the climb race's Body.cpp, so the shared player could not climb holds."
why: "It was written for the climb race first and never moved when the shared body (khy_player) came; Kees chose one shared body for every human game (2026-12-01)."
how: "khy/HoldClimbPose.h: gripOnHold (where the knuckles sit on a hold of a kind and size), HoldClimbRig::build (limbs, hands, body shape, rest hands from the skeleton) and proportions (the climber's reach from the bones), and applyHoldClimb(rig, body, state, pose, xf, input, dt) for the frame. The climb race fills a HoldClimbInput from its Climber (or the network pose) and calls it; the rock check comes in as intoRock(point). Same numbers before and after: the autopilot run's hands sit within 0.7 cm on average, 12.7 cm at worst, over 2162 samples, both times. Then each racer became the shared player's body (starter::PlayerBody): PlayerBody::climbHolds(input, yaw) each frame hands the body to the holds (its hang clip, a crouch over the top, applyHoldClimb) and nullopt gives it back to Locomotion, the arms and legs letting go over a few frames; setModel swaps in the racer's tinted or dressed mannequin; another machine's climber (and the ghost) feeds its Locomotion with Locomotion::show from the network. With the shared body: 0.7 cm on average, 12.0 cm at worst."
purpose: "Any body that climbs on holds (the shared player next) poses the same way, and a fix to the climbing pose reaches every game."
proof: [engine/include/khy/HoldClimbPose.h, engine/src/HoldClimbPose.cpp, games/climb_race/Body.cpp, games/template/animation/PlayerBody.h, tests/test_locomotion.cpp]
source: "Kees 2026-12-01: shared body for the human games (climb race first)"
related: [process/one-player-module-for-every-game, animation/fingers-on-the-ledge-lip]
---

Check: `KHY_CLIMB_AUTOPILOT=1 KHY_CLIMB_QUIT=40 tools/check_game climb_race --frames 2600` logs the hands-on-holds line at the end. [theory] until a PC run (the move itself is a refactor, the numbers matched in the cloud).
