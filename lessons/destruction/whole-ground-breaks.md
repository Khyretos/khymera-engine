---
id: destruction/whole-ground-breaks
title: A scene where the whole ground is one concrete block to break
area: destruction
kind: technique
status: merged
date: 2026-11-21
tasks: [218, 218f]
tags: [slab, ground, stress, chain explosions, sky, clouds, crash]
what: "The destruction demo had a flat sky and nothing big to break: one grenade spot ran out of things to destroy, so the crash was never reached."
why: "Kees threw many C4 and grenades at the house at once; with a few pieces there is nothing left to destroy. A crash that comes with thousands of pieces needs a scene with thousands of pieces."
how: "New scene 'Slab: the whole ground breaks' (DestructionDemoModule::addSlab): a 20 x 20 x 1.2 m concrete block (about 2000+ pieces) on an anchored soil layer; the player stands in the middle on it. Panel: 'Chain explosions all round you' (rate up to 30 a second, reach up to 9.5 m) throws grenade blasts at random spots on it. The demo's mood is now clear_day (sky, sun, clouds, meadow ambience) and game.lua turns the volumetric clouds and their shadows on. Test Demolition.ASlabUnderChainedExplosionsStaysWithinItsCaps runs 40 such blasts under address checking."
purpose: "A reproducible stress for the explosion crash, and a destruction demo that looks like a place."
kees: "be in the center of one concrete block, and you throw a lot of explosions, and you're going to generate thousands upon thousands of pieces and shards"
source: Kees voice notes, 2026-11-21 (task 218-14)
settings:
  - name: Chain explosions all round you
    default: "off"
    range: "on or off"
    does: "explosions rain on the slab round the player"
  - name: Explosions a second
    default: 4.0
    range: "0.5 to 30"
    does: "how fast"
  - name: Chain reach
    default: 9.0
    range: "2 to 9.5 m"
    does: "how far from the player they land"
proof: [tests/test_demolition.cpp Demolition.ASlabUnderChainedExplosionsStaysWithinItsCaps]
related: [destruction/piece-cap-per-breakable]
---

## What happened

Kees: the demo only threw one grenade at one spot, so there was never enough
to break to find the crash.

## How to try it

`./khy demo destruction_demo`, F3, Scene "Slab: the whole ground breaks", tick
"Chain explosions all round you", turn the rate up. Not run in the cloud (no
GPU); the headless test is clean under address checking and the piece cap
(500 bodies) was reached.

## Lesson

To hunt a crash that comes with many pieces, give the scene many pieces and a
way to rain on them.
