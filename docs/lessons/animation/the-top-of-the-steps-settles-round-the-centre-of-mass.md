---
id: animation/the-top-of-the-steps-settles-round-the-centre-of-mass
title: "Stopping at the top of the steps settles the feet round the centre of mass"
area: animation
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [stairs, balance, centre-of-mass, stair-gait, falls, proof]
what: "The run proof fell twice at the top of the everyday steps (centre of mass 3 and 8 cm off the feet): once standing after a sprint up, once setting off down."
why: "The stair gait settled the feet round the capsule, not the body's weight, and a foot still in the air when the body stopped landed where the run would have put it."
how: "PlayerBody hands the centre of mass to CharacterIk::setCentreOfMass; StairGait settles the feet round it once the body is still, and a step in the air when the body stops lands under it. Cloud runproof 2 falls -> 0, stairsproof 5 -> 4 (turn starts, still open)."
purpose: "Every character with the starter body: stopping on or at the top of stairs leaves it standing balanced."
---
Proofs: walk_demo START=runproof / stairsproof, any off-balance frame falls (KHY_OPTION_FALLAFTER=0). [theory] until a PC run.
The four stairsproof falls left are run or walk starts that turn about from standing: the feet cross while the body turns.
Tried 5 Dec: standing still until the feet have stepped round before setting off (PlayerModule, at most 0.6 s): stairsproof 4 -> 3 falls but runproof 0 -> 2 and balanceproof 0 -> 2 (centre of mass 3 cm off the feet while standing for the step round). Reverted; the patch is not kept.
