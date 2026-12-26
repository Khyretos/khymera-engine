---
id: destruction/bullets-break-glass
title: A bullet that goes through a pane breaks it where it hits
area: destruction
kind: fix
status: merged
date: 2026-11-21
tasks: [218, 218c]
tags: [glass, bullets, pane, window, brittle, wear]
what: "A bullet went through a glass pane (tracer line on to the floor) and the pane stayed whole, no hole, no shards."
why: "A piece wears down until it has taken tough x volume joules. A pane's piece is a big sheet (up to 1 m across, 0.02 m thick), so its volume asked for 3000+ J and a pistol round (570 J) never got there; the round passed through (thin glass soaks only ~30 J) and left no mark."
how: "PieceWear::add: for brittle stuff (glass, ice) the energy a piece needs counts at most 4e-4 m3 of it (about 60 J), whatever its size. The piece the bullet hits crumbles, the left-over energy wears its neighbours."
purpose: "Glass breaks where a bullet goes through it, as people expect, without making a whole pane a 570 J target."
kees: "the bullets went through the wall was mainly with the glass one ... I could see the line going through it and then hitting the floor and not actually breaking the glass"
source: Kees voice notes, 2026-11-21 (task 218-2)
settings:
  - name: pieceToughness glass
    default: "1.5e5"
    range: J per m3
    does: "unchanged; only the volume it is multiplied with is capped for glass and ice"
proof: [tests/test_bullet_damage.cpp BulletDamage.OnePistolRoundBreaksTheGlassWhereItHits]
related: [destruction/piece-cap-per-breakable]
---

## What happened

Shooting the shop's glass front the tracer ran through the pane and on to
the floor; the glass did not break. A headless pistol and rifle shot at a
0.012 m pane: through-hit and exit-hit, nothing crumbled.

## The fix

`PieceWear::add` (engine/src/BulletDamage.cpp) caps the volume brittle
pieces count at 4e-4 m3.

## How to check it

`khy_tests --gtest_filter=BulletDamage.OnePistolRoundBreaksTheGlassWhereItHits`.

## Lesson

Brittle stuff breaks where it is hit; do not make the whole sheet pay for it.
