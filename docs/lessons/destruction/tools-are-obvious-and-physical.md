---
id: destruction/tools-are-obvious-and-physical
title: "Destruction tools are obvious and physical: real guns, bullets, prompts"
area: destruction
kind: fix
status: merged
date: 2026-11-13
tasks: [132]
tags: [destruction, guns, bullets, grenade, c4, jackhammer, prompts, decals]
what: Kees did not know how to set off the grenade or the C4, the guns were not the Synty models, there were no physical bullets, some decals were missing and some stones never broke.
why: A tool the player cannot figure out, or a stone that looks breakable and is not, feels broken.
how: Tools held as Synty models (BattleRoyale guns, POLYGON_Construction breaker), one click per shot, visible bullets with ricochet, a hitscan toggle, thrown sticky C4 and an impact grenade with prompts, and debris made visible to rays so every stone can be hit.
purpose: Every tool in a game shows how to use it on screen and uses a real model the character holds.
kees: destruction is not very intuitive ... I do not know how to set it off ... we have so many gun models ... I would like physical bullets
source: Kees 2026-11-13 12:35
settings:
  - name: KKE_DESTRUCT_HITSCAN
    range: 0 or 1
    does: instant hits instead of bullets in flight
proof: [showcase/physics/task132/]
related: [controls/one-shared-layout, destruction/rubble-goes-quiet]
---

## Causes worth remembering

- Stones that never broke: the debris layer was invisible to rays; `RigidWorld::raycastWithDebris`.
- 2840 impact sounds in 2 idle minutes: rubble never slept ([rubble goes quiet](rubble-goes-quiet.md)).
- A Ctrl+C "hang" was PC disk load, not the demo; a `cmd &` from a non-interactive shell ignores SIGINT,
  so use `set -m` when testing Ctrl+C.

Kees still plays the C4 and the grenade by hand (look check open).
