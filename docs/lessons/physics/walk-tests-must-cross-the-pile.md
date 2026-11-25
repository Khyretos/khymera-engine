---
id: physics/walk-tests-must-cross-the-pile
title: "A walk-over-rubble test must cross a lying piece, or it proves nothing"
area: physics
kind: method
status: queued
date: 2026-11-25
tasks: [225]
tags: [rubble, debris, character, test, c4, walk]
what: "The first walker test for CB bug 1.36 walked at the hole, stopped at the wall and passed with feet at 0.00: no piece was ever under it."
why: "A test that never meets the thing it checks passes before and after a fix, so a real bug hides behind a green tick."
purpose: "Rubble tests that fail when broken pieces stop being solid to people, so walking over a C4 pile keeps working."
how: "After the blast, find the biggest loose piece lying on the ground and walk straight across it. Check it both ways: with rubble kept walk-through the test must fail (feet 0.00, legs inside a piece), with the base it passes (feet rose 0.28 m)."
---
ScriptBreakables.AWalkerInAC4HoleStepsOnOrPushesThePieces prints every lying piece (size, place, rubble or solid) so a failure says which piece the legs went into.
In Chaos Buddies the same goes for the PROOF=c4throw WALK=1 film: the walk has to go through the hole and out the other side; one that stops at the hole's middle turns on the spot and swings its legs into the pieces beside it.
