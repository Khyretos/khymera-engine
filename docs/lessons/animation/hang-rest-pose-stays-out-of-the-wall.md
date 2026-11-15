---
id: animation/hang-rest-pose-stays-out-of-the-wall
title: "The resting ledge hang stays out of the wall, shoulders in their sockets"
area: animation
kind: direction
status: open
date: 2026-11-15
tasks: [122c, 121c]
tags: [ledge, hang, rest-pose, clipping, shoulders, ik]
what: "In the resting pose of the ledge hang the body went completely through the wall and the shoulders looked dislocated."
why: "Kees hates clipping, and a stretched shoulder reads as broken at once; the hang is a pose players stare at."
how: "Push the chest and hips out from the wall face by the body's thickness, keep the arms within their reach so the shoulders stay in place (the IK must bend the elbows or move the body, never stretch the arm out of its socket), and test the drawn mesh against the wall, not only the bones."
purpose: "Every hang, climb and lean against a wall: check the rest pose close up from the side."
kees: "the rested position of when the player is hanging is completely clipping through the wall and the shoulders are dislocated."
source: Kees 2026-11-15 00:26 UTC
related: [feel/no-clipping, animation/fingers-on-the-ledge-lip, animation/human-joint-limits]
---

## Lesson

Fix the hand on the ledge, then place the body: out of the wall by its own
thickness, arms within reach. Never let IK stretch a limb to make a hand land.
