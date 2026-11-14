---
id: destruction/feels-detailed-not-is-detailed
title: Destruction should feel detailed, not be detailed
area: destruction
kind: direction
status: standing
date: 2026-11-14
tasks: [rule, 144]
tags: [destruction, particles, debris, pieces, performance, look, parameter]
what: Use cheap tricks such as particle effects where they give the same feeling, instead of thousands of real pieces. Give destruction one parameter that trades performance against look.
why: Past a certain point extra pieces add nothing a player notices but cost frames; performance is key.
how: Real fracture cuts only where hit and caps pieces per hit; dust, chips and sparks are particles; rubble settles and sleeps fast.
purpose: When a game breaks things, spend the budget on what is seen up close and fake the rest with particles.
kees: It does not need to look detailed, it just needs to feel detailed ... something like a parameter that could be adjusted to have a fine point between performance and look.
source: Kees 2026-11-14 17:20
settings:
  - name: RigidBreakables::Options::fracture.piecesPerHit
    default: 40
    does: the most new pieces one hit may cut (cap)
  - name: street maxDebris
    default: 200
    does: loose pieces kept awake in the jackhammer street before old ones rest
related: [destruction/real-fracture-where-hit, destruction/rubble-goes-quiet, feel/performance-first-60-fps]
---

## Status

The single performance/look parameter is not built yet; today the knobs are the pieces-per-hit cap,
the debris limits and the settle times. Kees OK'd the destruction look on 2026-11-14 17:20
("looks very good").
