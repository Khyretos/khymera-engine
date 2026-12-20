---
id: animation/a-value-written-over-every-frame-hides-its-tuning
title: "A value a module writes over every frame hides the game's tuning of it"
area: animation
kind: fix
status: queued
date: 2026-12-20
tasks: [G876]
tags: [tuning, crouch, crawl, player, settings]
what: "PlayerModule::updatePosture put 1.4 m/s (0.42 crawling) into Locomotion::Settings::crouchSpeed every frame, and the low-gap ladder, the roof mass (80 kg), the posture ease and the head top were constants in the function."
why: "locomotion.crouchSpeed is a player_tuning.json and player.tune key, so a game could set it and see nothing: the next frame wrote 1.4 over it (player.speedScale's crouch speed too). The low-space numbers could only change in C++, which G876 says a game must never need."
how: "The crouch walk keeps the tuned value (a value in the field that is not the one written last frame is a new tuning) and khy::postureWalkSpeed blends it to crawlSpeed. autoDuck, roofMinMass, crawlSpeed, postureEase, headTop and lowGap.* (khy::lowGapSettingRefs) are tuning keys, shown in the editor's Player and Low spaces rows."
purpose: "Every crouch and crawl number a game turns comes from its data file, Lua or the editor, and a tuned crouch speed is the one it walks at."
proof: []
---

G876 (Kees 15 Dec: game behaviour must never need an engine recompile). Before moving a constant into a setting, look for
code that writes the setting's field each frame: the tuning reaches the field and is gone a frame later. Tests
`LowGap.EveryLadderNumberHasANameAndTheFileSetsIt`, `LowGap.TheCrouchWalkKeepsItsTunedSpeedAndTheCrawlItsOwn`.
