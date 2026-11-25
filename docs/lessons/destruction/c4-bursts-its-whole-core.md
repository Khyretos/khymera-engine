---
id: destruction/c4-bursts-its-whole-core
title: "A charge stuck on a wall bursts its whole core, not a puncture"
area: destruction
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [c4, charge, blast, wall, burst, pieces, thrown]
what: "PC batch 34 (CB, zz_c4): the C4 stuck, fireball and ring, but at most 5 pieces flew: more of a puncture than a burst. Only the bonds its impulse broke let go, and pieces further out got a push that faded to nothing at the edge."
why: "Kees: destruction feel, C4 throws pieces; far harder than the hammer."
how: "RigidBreakables::chargeCore (0.6): a charge with a push within blastContact of a piece clears every bond within 0.6 x its radius and throws all of that at its full push (as the hammer's directed burst does with burstCore); past the core the push fades as before."
purpose: "C4, grenades and any charge against a wall or slab."
kees: "C4 throws pieces"
source: "Coordinator 2026-11-25 (b34 films). Test ScriptBreakables.AChargeOnAWallBurstsItsWholeCore: 18 of 19 pieces within 1.4 m fly with the core, 11 of 19 without."
settings:
  - name: RigidBreakables::chargeCore
    default: "0.6"
    range: "0-1 (share of the blast radius)"
    does: how much round a charge against an object is cleared and thrown at full push
related: [destruction/hammer-cracks-then-bursts, destruction/blast-throws-pieces-out-not-along]
---

## Lesson

A blast's impulse decides what breaks, but the feel decides what flies:
round a charge stuck on a wall, everything in the core goes, at one speed,
so it reads as a burst and not a hole punched in a cracked panel.

## Proof [theory until the PC film]

Cloud CB run (lavapipe): 10 pieces faster than 2 m/s at 0.25 s after the
blast (5 before), the wall 17% down (9% before); most go out the far face,
into the base, as the charge's side throws them.
