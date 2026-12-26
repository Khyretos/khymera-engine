---
id: destruction/blast-throws-pieces-out-not-along
title: "A charge on a wall throws its pieces out through the wall, not along it"
area: destruction
kind: fix
status: queued
date: 2026-11-24
tasks: [218, 225]
tags: [c4, blast, push, debris, wall, settle, flying, hit, knockout]
what: "Chaos Buddies: a C4 broke a wall, but its pieces stayed where they were. Thrown straight out from the charge on the wall's face, they went along the wall into each other, the frame and the ground and stopped within 0.1 s. The heap's calming also slowed pieces still flying."
why: "Kees 2026-11-24: the pieces should blow out from where the C4 is, and hurt people they hit (knocked out like a full slap, no health lost)."
how: "RigidBreakables::blast: a charge within blastContact (0.6 m) of the object pushes what it frees out of it in a cone, as if from blastCone (2.5 m) behind the charge; 'out' is the wall's normal, the least-spread axis of the pieces round the charge (their covariance); inside a wall each side goes out its own face. A blast starts the settling clocks over, and calming leaves pieces faster than 3 x settleFlying alone. Flying pieces: RigidBreakables::flying(minSpeed), and DebrisHit (a fast piece meeting a character's capsule: hitSpeed 4 m/s, hitEnergy 15 J, once per piece and person each 0.5 s), Lua breakable.flying and hook DebrisHit. Chaos Buddies: scripts/slap.lua shared.cb.debrisHit knocks players and the rival like a full slap (data/items.json debris)."
purpose: "Every charge on a wall or a floor; every game where debris should hurt."
kees: "the pieces break and they just stay static in place ... it should blow out from where the C4 is ... if they hit somebody, they should not take health away, but make them unconscious, like a full blown slap"
source: "Kees 2026-11-24 22:05. Test ScriptBreakables.AChargeOnAWallBlowsItsPiecesOut (a wall as Chaos Buddies builds it, its C4 numbers)."
settings:
  - name: RigidBreakables blastContact / blastCone
    default: "0.6 / 2.5"
    range: m
    does: how near a charge counts as on the object / how narrow the cone its pieces leave in (0 = straight out round the charge)
  - name: RigidBreakables hitSpeed / hitEnergy / hitAgain
    default: "4 / 15 / 0.5"
    range: m/s / J / s
    does: how fast and hard a flying piece must be to hit someone, and how soon the same piece hits them again
related: [destruction/c4-blast-reaches-round-it, destruction/rubble-goes-quiet, destruction/rubble-at-rest-is-solid, destruction/hammer-cracks-then-bursts]
---

## Lesson

Push the pieces of a broken wall the way the gas goes: out through the
wall. Straight out round a charge on its face sends them sideways into
their neighbours and the frame, and they stop at once. And calm a heap
by what lies still, never by what is still flying.

## Proof (cloud harness) [theory until the PC video]

Test ScriptBreakables.AChargeOnAWallBlowsItsPiecesOut, of the 14 pieces
within 1.2 m of the charge. Before: 1 faster than 2 m/s at 0.1 s, 2
going away from the charge, 1 moved over 0.5 m by 1 s. After: 9 faster
than 2 m/s (the fastest 5.8 m/s), 11 going away, 11 moved (the furthest
4.0 m), and 4 pieces hit a person standing 1.6 m behind the wall (the
hardest 2800 J).
