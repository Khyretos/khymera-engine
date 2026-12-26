---
id: destruction/c4-bursts-its-whole-core
title: "A charge stuck on a wall bursts its whole core both ways, not a puncture"
area: destruction
kind: fix
status: queued
date: 2026-11-25
tasks: [218, 225]
tags: [c4, charge, blast, wall, burst, pieces, thrown]
what: "PC batch 34 (CB, zz_c4): the C4 stuck, fireball and ring, but at most 5 pieces flew: more of a puncture than a burst. Only the bonds its impulse broke let go, and pieces further out got a push that faded to nothing at the edge."
why: "Kees: destruction feel, C4 throws pieces; far harder than the hammer."
how: "RigidBreakables::chargeCore (0.6): a charge with a push within blastContact of a piece clears every bond within 0.6 x its radius and throws all of that at its full push, held for burstHold so touching neighbours can't stop it (as the hammer's burst). chargeBack (0.4) of the core goes back out of the charge's own face, the rest through the wall, all lifted by chargeLift (0.35) so it flies further: pieces everywhere (Kees, b34)."
purpose: "C4, grenades and any charge against a wall or slab."
kees: "C4 throws pieces"
source: "Coordinator 2026-11-25 (b34 films). Test ScriptBreakables.AChargeOnAWallBurstsItsWholeCore: 19 of 19 pieces within 1.4 m fly with the core (11 without); 7 land over 1.5 m out on the charge's side, 12 through the wall, the furthest 12.9 m (without: 0, 12, 5.3 m)."
settings:
  - name: RigidBreakables::chargeCore / chargeBack / chargeLift / chargeReach
    default: "0.6 / 0.4 / 0.35 / 0.65"
    range: "0-1 / 0-1 / 0-1 / 0-1 (share of the radius; Blast::reach in m per charge)"
    does: how much round a charge against an object is cleared and thrown at full push; the share of it thrown back toward the setter; how much it is lifted
related: [destruction/hammer-cracks-then-bursts, destruction/blast-throws-pieces-out-not-along]
---

## Lesson

A blast's impulse decides what breaks, but the feel decides what flies:
round a charge stuck on a wall, everything in the core goes, at one speed,
so it reads as a burst and not a hole punched in a cracked panel.

## Proof [theory until the PC film]

Cloud CB run (lavapipe, zz_c4wall.lua: CB's own C4 numbers, the charge on a
panel's outer face 1 m up): 20 to 29 pieces flying in the first second, half
toward the thrower, half through the wall. Frames: fireball, chunks fly out
over the grass and land spread up to the player 6 m away, a hole with sky
through it, a heap at the wall's foot. A C4 on the ground 1.3 m off the wall
(zz_c4ground.lua): 20-24 pieces flying, chunks fly out at the player and knock
them down, a hole low in the wall, a heap at its foot. Test
AChargeOnTheGroundByAWallStillBurstsIt: 8 pieces thrown over 1 m, 2 with reach 0.
Why 0.65 x radius: the push fades to nothing at the radius, so past about two
thirds of it a wall would get under a third of the push (a crack, not a burst);
it also lands the C4 at about the 1.5 m a missed throw lies from a wall.
