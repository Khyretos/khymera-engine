---
id: destruction/piece-cap-per-breakable
title: A breakable never holds more than 500 bodies
area: destruction
kind: fix
status: merged
date: 2026-11-21
tasks: [218, 218a]
tags: [pieces, cap, grenade, house, crash, debris, bodies]
what: "One breakable (the demo's house under 150 grenades) grew to 600+ loose bodies with no limit; only the loose single pieces over ALL objects were capped (maxDebris 600)."
why: "An unbounded body count per object makes every mesh rebuild, stress pass and contact list grow with it, and is where a heap-corruption crash would hide when thousands of pieces exist. Kees asked for 300-500 pieces per breakable parent."
how: "RigidBreakables::maxBodiesPerObject (default 500). trimDebris() now also trims each object that is over it: the oldest single loose piece at rest goes first (dust), then the oldest single piece. Held parts are never removed."
purpose: "Give every destructible a hard ceiling on its pieces, so a spammed explosion costs a bounded amount whatever is thrown at it."
kees: "I threw a lot of impact grenades to the house ... got an error ... we need to safeguard ourselves for that. ... any object that is destroyable should be able to have like 300 or 500 children"
source: Kees voice notes 19 and 24, 2026-11-16
settings:
  - name: RigidBreakables::maxBodiesPerObject
    default: 500
    range: 0 (no cap) and up
    does: "most bodies one breakable may have; past it its oldest loose pieces (resting first) are removed"
  - name: RigidBreakables::maxDebris
    default: 600
    range: 0 and up
    does: "single loose pieces across all breakables (unchanged)"
proof: [tests/test_demolition.cpp Demolition.AHouseUnderManyGrenadesStaysUnderItsPieceCap]
related: [destruction/street-holds-60-fps]
---

## What happened

Kees threw many impact grenades at the demo's house and, separately, the
crane's building, and the demo died with `munmap_chunk(): invalid pointer`.
A headless copy of that house, 250 grenades with their shrapnel strikes and
crumbling, ran clean under address checking but showed one object holding
631 bodies and 400+ crumb objects alive.

## The fix

`RigidBreakables::trimDebris()` (engine/src/RigidBreakables.cpp) trims any
object past `maxBodiesPerObject`. The crash itself is tracked separately
(task 218-1): the cap is the safeguard Kees asked for, not a claim that the
crash is fixed.

## How to check it

`khy_tests --gtest_filter=Demolition.AHouseUnderManyGrenadesStaysUnderItsPieceCap`:
60 grenades on the house; no object ever has more than 500 bodies.

## Lesson

Cap pieces per breakable as well as in total, and remove the oldest loose
ones first: a game never pays for more pieces than the cap, however many
explosions the player spams.
