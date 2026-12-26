---
id: destruction/sledge-hole-stays-crack-size
title: "A wall's own thrown pieces and their crumbs are no blow on that wall"
area: destruction
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 224]
tags: [sledgehammer, crack, burst, crumble, hole, wall, bonds]
what: "PC b39: after the 5th sledge hit the hole ran up to the concrete panel's top edge, with an open seam to its right edge."
why: "Thrown pieces broke up in the air (crumbleSpeed 7) into new objects. Those were not the wall's own, so their hits on the rim counted as blows: 80 bonds broke and half the panel stood loose."
purpose: "A sledgehammer leaves a hole the size of the crack it made, so a breach is where the player hit."
how: "passOnBurst: crumbs of a thrown piece keep its burst and point at the wall they came from; a burst piece (or its crumbs) can't hit that wall as a blow for burstQuiet (1.5 s). Test ASledgeBreakOutStaysTheCracksSize."
---
When a hole is too big, log every blow on the held body with who threw it: here the blows came from an object id the wall never had.
A unit test without the game's own extras (crumbling) did not show it; the demo with a temporary log did.
