---
id: destruction/hammer-cracks-then-bursts
title: "A sledgehammer cracks a wall over a few hits, the last bursts it along the swing"
area: destruction
kind: fix
status: queued
date: 2026-11-24
tasks: [218, 225]
tags: [sledgehammer, hammer, crack, burst, swing, solid, debris, wall, walk-through]
what: "Chaos Buddies batch 30: a blast cracked a wall panel, its pieces stood where they were on the debris layer and the player walked 0.75 m into it. A hammer burst at radius 1 freed fewer than 3 pieces: thrown pieces caught on loose neighbours by friction and stopped in 0.1 s."
why: "Kees 2026-11-24 22:47: cartoony and violent; about 5 sledgehammer hits crack the wall, the last bursts the pieces out; never crumble in place."
how: "Options::solidSpeed (1 m/s): a single piece coming loose slower than this is solid at once if at least solidMinSize. Blast::dir (Lua breakable.blast 5th argument): pieces go along the swing in a cone (blastCone), the core (burstCore, the whole radius) at one speed and kept going for burstHold 0.2 s (neighbours held pieces by friction); a thrown piece faster than 2 x solidSpeed flies on the debris layer and is solid solidAfter s after it lands. Chaos Buddies items.lua hammerHit: hits 1-4 crack (crack_m + crack_grow_m a hit, push 0), the 5th bursts (burst_m 1.2, burst_push 7)."
purpose: "Every melee tool that breaks walls; every crack a character can walk into."
kees: "the sledgehammer should take like five hits ... and then the last hit, it bursts out"
source: "Kees 2026-11-24 22:47, PC batch 30 rubble proof. Tests ScriptBreakables.ACrackedWallIsSolidAndABlastInsideItThrowsItsPiecesOut and ScriptBreakables.HammerHitsCrackThenBurstAlongTheSwing."
settings:
  - name: RigidBreakables::Options solidSpeed
    default: "1"
    range: m/s
    does: a piece coming loose slower than this is solid at once (a cracked wall stops people)
  - name: RigidBreakables burstCore / burstHold
    default: "1 / 0.2"
    range: 0-1 of the radius / s
    does: the part of a directed burst thrown all at one speed / how long its pieces are kept going their way
  - name: Chaos Buddies sledgehammer hits_to_break / burst_m / burst_push
    default: "5 / 1.2 / 7"
    range: hits / m / m/s
    does: hits before the burst, how far round the last hit frees pieces, how fast they leave
related: [destruction/blast-throws-pieces-out-not-along, destruction/rubble-at-rest-is-solid]
---

## Lesson

A crack is solid, a burst flies. Pieces that only came loose must stop
people at once; pieces thrown fast must fly through the loose ones round
them (or friction holds them where they stood) and turn solid once they
land. Throw a burst's core at one speed, or the fast ones behind run into
the slow ones ahead and both stop.

## Proof (cloud harness) [theory until the PC video]

2026-11-25, Chaos Buddies in the cloud (lavapipe), 5 swings at a red panel: before burstHold, swings 1-4
cracked it (cracks grow, dust, nothing flies) but the 5th threw 3 pieces and 2 big ones fell back at the
player's feet. With burstHold: 9 of 9 flying pieces go along the swing at first, a hole opens and the
player walks through it; a few pieces from above the hole fall or bounce back on the player's side.
Test: of 7 pieces within 0.9 m of the hit, 7 end out the far side, 0 on the hammer's side.

Cracked wall, push 0: 0 slow pieces walk-through, a walker stopped at
z -0.62 (the face at -0.15). Push 8 from inside: 8 of 11 pieces thrown
over 0.5 m, 6 out one face and 2 the other, 0 walk-through after 3 s
(the far ones land at about 1.6 s). Hammer: hits 1-4 break 1, 6, 9, 12
bonds and throw nothing; hit 5 breaks 93 and throws 3 pieces, all along
the swing.
