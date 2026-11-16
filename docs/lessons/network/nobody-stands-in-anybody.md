---
id: network/nobody-stands-in-anybody
title: Co-op bodies are solid to each other, and a joiner steps aside before anyone sees it
area: network
kind: fix
status: merged
date: 2026-11-16
tasks: [181b]
tags: [co-op, online, split screen, spawn, overlap, clipping, character collision, jolt, dungeon]
what: In the 181 PC run the host's and the friend's bodies overlapped for a moment where the joiner came in. Jolt's virtual characters don't collide with each other unless asked, so two players could also walk straight through each other.
why: "Kees: nothing passes through anything (he hates clipping), his own body or someone else's."
how: "RigidWorld::CharacterDesc::solidToCharacters puts a character in Jolt's CharacterVsCharacterCollisionSimple (off by default: crowds and input replay step alone). The dungeon's player, split-screen partner and friends' bodies ask for it. A joiner steps off anyone the host's snapshots show at its spot before their bodies are made on its screen, sends no state until its script says it stands in the host's world (online.stepAside), and then steps aside again if someone is there; a friend's body never snaps into someone, it walks there and bumps."
purpose: Any co-op or online game where players spawn at one start point, and any game where two characters must never share space.
settings:
  - name: CharacterDesc::solidToCharacters
    default: "false"
    range: "true or false"
    does: this character collides with the other characters that ask for it too (pushed out if it starts inside one)
  - name: kApart (Online.cpp)
    default: 0.8 m
    range: more than two capsule radii (0.6 m)
    does: how far apart two bodies' feet must be for a spawn spot to count as free
proof: []
---

## What happened

Kees's PC run of 181: the bodies overlap briefly where the joiner spawns. A
joiner starts at the dungeon's start, where the host usually still stands; the
host made the friend's body where the first state said, inside the host. The
joiner's screen did the same with the host's body. And the bodies would have
gone through each other anyway: Jolt's CharacterVirtual only collides with
other characters through a CharacterVsCharacterCollision, which nothing set.

## The fix

- engine: `CharacterDesc::solidToCharacters` (RigidWorld.h/.cpp), with
  add/remove keeping Jolt's list. Characters step one at a time, as the simple
  collision needs.
- games/template/PlayerModule: `solidToCharacters` passed on; only player 1
  sets the interaction system's player source (a friend's body or the
  partner starting took it over).
- demos/dungeon_demo: player, partner and the three friend bodies are solid.
  OnlineModule::keepClear: before it is placed, a joiner steps off anyone the
  snapshots show at its spot; it sends nothing until `online.stepAside` (the
  dungeon calls it after `dg.world`, at the host dungeon's start) or 10 s;
  every teleport (a jump of more than 3 m) checks again. freeSpotNear tries
  beside, behind, in front and the diagonals at 1.1, 1.9 and 2.8 m: no wall in
  between, a floor under it, 0.8 m from every body. `drive` only snaps a
  friend's body to a spot nobody stands on.
- NETLOG logs the closest two bodies each second, `(INSIDE each other)` under 0.6 m.

## How to check it

tests: RigidWorld.SolidCharactersNeverPassThroughEachOther (walk into each
other: closest > 0.55 m, never swap sides; start 0.1 m apart: pushed out; not
solid: they pass through), RigidWorld.RemovingASolidCharacterLetsTheOthersThrough.
Cloud, three windows (host, Friend on the tour, Friend2; 100 ms, 5% loss):
before the pre-placement step the joiners' logs said `0.00 m apart (INSIDE each
other)` in their first second; after, the closest two bodies on every screen
came 0.64 m apart, all run long.

## Lesson

Spawn points shared by several players need a free-spot search against every
body, done before the others are shown the newcomer, and the bodies themselves
must collide, so nothing that slips past the search can stand inside another.

## Soucouyant result (2026-11-16)

Merged at 7929186c (3203 pass). Proof: showcase/3d-gameplay/task181b/ (torch-both-screens.mp4, three-players.mp4, wfc-coop.mp4). Players collide and no longer overlap at the joiner's spawn; three players stay in sync.
