---
id: destruction/hammer-cracks-for-real
title: "A hammer cracks the real pieces, deeper on the same spot, and breaks out once through"
area: destruction
kind: technique
status: queued
date: 2026-11-25
tasks: [218, 224, 225]
tags: [hammer, sledgehammer, crack, fracture, progressive, wall, pieces]
what: "The sledgehammer's cracks were a decal (a crack picture) on a wall that did not change until the 5th hit burst it."
why: "Kees 2026-11-25: 'Is it not possible to actually fracture? Instead of a cracking sticker? ... hitting the same spot causes it to crack more ... if the crack reaches the other side ... the lose parts will fly out'."
how: "RigidBreakables::crackHit (Lua breakable.hit): each hit cuts the pieces round it (fractureBody, forced on), then every held piece inside a cylinder along the blow (width, widened per hit, 1/hits of the thickness deeper per hit) is drawn moved in and tipped (chunkTransform x a per-piece crackMove) and its broken faces are drawn (ScriptBreakables opens crack faces of cracked pieces). Once the depth reaches the thickness, the next hit on the spot breaks every bond of the cracked pieces, splits the body and throws them along the blow (burst, burstHold)."
purpose: "Sledgehammers, pickaxes, rams; any tool that should wear a spot down over several blows."
kees: "real fracture, not a crack sticker"
source: "Test ScriptBreakables.HammerHitsFractureTheSpotDeeperUntilItBreaksOut (CB wall panel): hits 1-4 crack 25/50/75/100% through with 9/24/55/82 pieces in the crack, opened 17-29 mm, 0 loose; hit 5 throws 82 along the swing and 98% of the panel still stands (a burst piece rubbing its hole no longer breaks the rim: before, half the panel fell)."
settings:
  - name: RigidBreakables::crack (spot / width / widen / hits / open / tilt / burst / cut / maxThrough)
    default: "0.35 m / 0.16 m / 0.3 / 4 / 0.025 m / 7 deg / 7 m/s / 0.1 m / 0.6 m"
    range: "RigidBreakables::crackFields() (labels and tooltips for panels; Lua breakable.crack())"
    does: which hits count as the same spot, how wide and how fast the crack grows, how far its pieces open, how fast they fly once through, the cut's smallest piece, the thickest it goes through
related: [destruction/hammer-cracks-then-bursts, destruction/c4-bursts-its-whole-core]
---

## Lesson

A crack you can believe is the material itself coming apart: cut it where it is hit and move the cut
pieces a few millimetres, so their own broken faces show. A picture on the surface never deepens, never
reaches the far side and never tells the game when the wall is ready to give.

## Proof [theory until the PC film]

Cloud test above; the destruction demo's Sledgehammer tool (KKE_DESTRUCT_TOOL=8) on the Walls scene.
