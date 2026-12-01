---
id: process/one-player-module-for-every-game
title: "One player module for every game: a fix in one copy never reached the others"
area: process
kind: fix
status: open
date: 2026-12-01
tasks: [158]
tags: [player, shared-player, chaos-buddies, kreative-destruction, lua, refactor]
what: "The starter game, Chaos Buddies and Kreative Destruction each had their own copy of PlayerModule (1254, 1796 and 1802 lines). Their Lua tables had drifted apart: player.push reached the starter game but not CB (BUILD copied it by hand), the starter's newer jump feel and stairs pace never reached KD or CB, and KD's evolved aimed swing lived beside an older copy in CB."
why: "The body (PlayerBody) had been shared since 18c2c3bcf, but the module that drives it was copied into each game when the game started, and every later fix went into one copy."
how: "One PlayerModule in khy_player (games/template/animation), the union of the three: KD's charge, pin, stand, carry hooks and swing stance; CB's aim, crate carry, knockout (setDown), slide and grip states, wind-up, freeMouse and the game-wide see-through; the starter's push, motionResets, steer{fast}, side view, kick, shake, autoWalk and the jump feel. Merged three ways with git merge-file (the starter as base), the 31 conflicts by hand, then the starter-only parts both games lacked put back. What was one game's own is now a setting the game makes in its main.cpp: tuneLocomotion (CB: no wall runs, knee-high vaults), tuneFirstPerson (KD: eyes further forward), ownAnimations (KD's clip folder). player.speedScale is one function (CB's getter, KD's crouch speed), applied when the scale changes. The see-through is game-wide only once player.seeThrough is called; otherwise each rig keeps its own settings."
purpose: "A fix to how the player moves or what Lua can ask of it reaches every game and demo with the mannequin at once."
proof: [games/template/animation/PlayerModule.cpp, games/template/animation/PlayerModule.h, games/chaos_buddies/src/ChaosPlayer.h, games/kreative_destruction/src/main.cpp]
source: "CB thread report 2026-12-01 (player.push missing in CB, da938818c)"
related: [animation/the-drawn-hands-are-known-from-the-first-frame]
---

[theory] until a PC run. Behaviour that changed for a game: KD and CB now have the starter's jump feel (quick jump on the move, faster fall, 4.6 m/s jump) and its stairs pace from the stair gait's leg limit; the starter game gets the camera zoom keys and the aimed swing stance. Checked in the cloud: every game and demo builds with 0 warnings, khy_tests pass, KD's test scripts and CB's proofs run.
