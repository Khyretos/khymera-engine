---
id: cloth/cape-does-not-twitch
title: The cape does not twitch when sub-steps switch on
area: cloth
kind: fix
status: merged
date: 2026-11-13
tasks: [134, 134b, 134c]
tags: [cape, twitch, sub-steps, skinning, jolt, cloth, fail-safe]
what: The cape twitched at random moments, table cloths bubbled at the edges, bed sheets left a gap between layers.
why: A twitching cape is the most visible cloth bug in a game.
how: With sub-steps on, Jolt interpolated skinned targets over one collision step, so the whole frame's body motion hit the first sixth. Skin per collision step (ClothSystem::skinBetween). 134b added a fail-safe that puts crossed vertices back to the last state with nothing crossed.
purpose: Characters with capes or loose clothes keep skinBetween and the fail-safe on.
kees: The cape twitches often ... it looks well, but it's not good enough
source: Kees 2026-11-13 12:35
settings:
  - name: KHY_CLOTH_SHELL
    range: 0 or 1
    does: draw sheets as slabs
  - name: KHY_CLOTH_LIFT_HOLD
    range: 0 or 1
    does: hold the drawn lift while calm
proof: [showcase/physics/134c-Cape-after.mp4]
related: [cloth/cloth-comes-to-rest, testing/measure-before-guessing]
---

## Numbers

Worst jump 252 -> 97 mm, p99 220 -> 65 mm (ClothLook.TheCapeDoesNotTwitch); cape physics 1.41 -> 0.53 ms.

## Lesson 134 (tested)

Measure the twitch before guessing. A per-frame jerk (p(t+1) - 2p(t) + p(t-1) of what is drawn, in the
body's frame) printed next to what the solver did that frame showed it at once: every spike sat on the frame
the sub-steps switched from 1 to 6.

## Lesson 134b (tested)

A fail-safe that puts crossed vertices back to the last state with nothing crossed beats more passes: the
second throw went from about 2,000 edges through to 0. Draw-only fixes still need the as-drawn clipping
tests: a drawn-gap fix was turned off because drawn layers crossed where they fold.

Open (bottom of the list): heavy objects through stacked layers (mass ratio, needs the 134d solver change).
