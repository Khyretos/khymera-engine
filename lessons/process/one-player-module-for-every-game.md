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

**The duel on the shared body** (2026-12-01): the fighters are a PlayerBody each, driven by Locomotion::show (the game moves them). New on the shared body for it: setStrafe (a 2D mix of the forward, back and side walks, and jogs if present, picked by the capsule's local velocity, played at each direction's stride; needs UAL1.fbx's Walk_L/R/Bwd_Loop, else the forward walk stays), setStance (hip drop, lead shoulder, lean, chin; turned on the spine before the IK) and setExtraClips (more UAL2 clips by prefix, and UAL1's full set, before load). Two bugs on the way: a list of strike clips kept as an initializer_list inside a pair pointed at a temporary (a crash in strlen at start), and the guard is measured off last frame's head and hands, but the body only kept its drawn bones once a game asked for the arms: bones() was empty, the guard never started and the fighters boxed with their arms hanging. The body now keeps them as well when a game places the hands or sets a stance. Cloud film: guard up as before, footwork on the shared feet.
