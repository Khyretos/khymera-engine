---
id: animation/a-reach-can-turn-the-palm-flat
title: "A reach can turn the palm flat to a surface"
area: animation
kind: technique
status: open
date: 2026-12-01
tasks: [158]
tags: [hands, gestures, lua, chaos-buddies, slap, shared-player]
what: "CB asked for a slap that lands with the palm flat on a wall: player.reach only moved the hand, and the clip's wrist turn put the knuckles or the edge of the hand on the wall."
why: "Gestures::reach set the hand's position for the arm IK and left its rotation to the clip."
how: "player.reach{palm = Vec, fingers = Vec}: Gestures builds the world frame (palm normal, fingers along the arm or as given) and the hand bone's own frame from khy::makeHandRig (as Equipment measures the palm), turns the bone by world x local transposed, and eases from the clip's rotation with the reach's weight, through CharacterIk::hand's rotation."
purpose: "A hand put on a surface lies on it the way a person's would."
proof: [games/template/animation/PlayerGestures.cpp, games/template/animation/PlayerGestures.h, games/template/animation/PlayerModule.cpp]
source: "CB thread request 2026-12-01"
related: [process/one-player-module-for-every-game]
---

[theory] until CB's slap is filmed on the PC.
