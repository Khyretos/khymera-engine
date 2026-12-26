---
id: animation/hits-push-bodies-and-parries-push-back
title: "Combat is reactive: hits push bodies, shields take the blow, a parry throws the force back"
area: animation
kind: direction
status: open
date: 2026-11-15
tasks: [175, 176, 177, 179, 182]
tags: [combat, active-ragdoll, hit-reaction, parry, shield, slicing, weight]
what: "Kees wants fights that feel weighty: bodies react to each other, the shield side takes the hit, a hit pushes the target back, a blade slows in what it cuts, and a parry sends the swing's force back."
why: "Static clips that ignore the other body feel weightless; impact is what Kees misses most."
how: "Authored clips drive an active ragdoll whose strength drops on impact and recovers (stumble steps); the shield side absorbs; hit stop by energy; the blade loses speed in the cut; a parry returns 1.5x the swing force (tunable 1-2). Body limits and no clipping apply."
purpose: "Every melee hit: check that both bodies react, and that the force adds up."
kees: "when somebody makes a swing with a certain amount of force, when it's parried, the same amount of force doubled is thrown back at them ... or 1.5 amounts of force"
source: "Kees 2026-11-15 03:44 UTC; the souls-like devlog videos he uploaded"
related: [animation/human-joint-limits, feel/no-clipping]
---

## Lesson

A hit is a force between two bodies, not two clips playing at once.

## Soucouyant result, 175 (2026-11-15)

The parry return is in (PC batch 23, HEAD d9cf9cd4, 3072 pass): 39 kg m/s thrown back in the spar log. Body reactions come with 176.
