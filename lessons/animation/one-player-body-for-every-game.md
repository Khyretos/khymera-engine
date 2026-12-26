---
id: animation/one-player-body-for-every-game
title: "One player body for every game, never a copy"
area: animation
kind: direction
status: open
date: 2026-11-30
tasks: [241]
tags: [player, shared-module, parkour, stairs, kreative-destruction, chaos-buddies]
what: "Kees asked whether Kreative Destruction and Chaos Buddies had the new mantling, hanging, jumps and stairs: they did not. Each compiled its own copy of the starter game's PlayerBody, made weeks earlier, and every fix since (the sole cast, the jump body, the stairs turns) reached only the template and the demos."
why: "A game folder that copies the player to change it keeps the copy forever: the copies drift (KD 1330 lines off, CB 830), and both games had grown features the template lacked (KD's carry, pin and two-handed swing; CB's wind-up, slide and editor grip)."
how: "games/template/animation is the library khy_player; every game and demo with the mannequin links it (template, cookbook, KD, CB, 7 demos, and the sandbox's walk mode, whose Walker keeps its own controller and camera) and tools/new_game no longer copies it. The three copies were merged three ways (each game's file at its creation as the base), KD first, then CB, keeping one version of each feature: KD's general oriented-box carry also carries CB's crate (a carryBox overload), the template's jump body replaced CB's own arm lowering. A game's own clips folder is a setting (PlayerBody::setOwnAnimations), not a compile-time path."
purpose: "A fix to how the player moves reaches every game at once, and a game adds what it needs to the one body."
proof: [games/template/animation/CMakeLists.txt, games/template/animation/PlayerBody.h, tools/new_game.cmake]
source: "Kees 2026-11-30 (\"do all the demos and does creative destruction and chaos buddies have the mantling ... the new jumps?\")"
related: [animation/a-sole-is-cast-as-its-hull-onto-what-it-stands-on]
---

[theory] until KD and CB are played on the PC. The walk demo's stairs and jump proofs are frame for frame the same before and after (squat 42 / sole 12, jump proof squat 3 / jump 18), so the template's body did not change; KD and CB now move with the template's newer stairs, jumps, mantling and hanging on top of their own features.
