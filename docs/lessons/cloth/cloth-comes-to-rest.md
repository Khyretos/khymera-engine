---
id: cloth/cloth-comes-to-rest
title: "Cloth must settle calmly: a tiny gap beats endless struggling"
area: cloth
kind: direction
status: standing
date: 2026-11-07
tasks: [rule, 134]
tags: [cloth, settle, sleep, contact, gap, rest band, jitter]
what: "Contact must not keep rejecting and struggling. As in real life things never quite touch: a tiny gap is fine. Cloth must come to rest under gravity and weight."
why: Cloth that never stops moving looks broken even when nothing passes through anything.
how: "A rest tolerance band and damped relative motion instead of re-pushing every step; judge a fix by 'does it come to rest'. Anything that wakes bodies every frame (a kinematic move to the same pose, a wind change) blocks sleep: check wake sources first."
purpose: Judge every cloth in a game by whether it settles; prefer a small gap over clipping.
source: Kees 2026-11-07 22:00 (cloth_demo on monitor 1)
settings:
  - name: kRestBand
    default: 0.8 thickness
    does: "rest tolerance (0.5 broke stacked sheets: 900 crossings)"
  - name: kWindWake
    default: 0.25 m/s
    does: a sleeping cloth wakes only if the wind on it changed this much
related: [feel/no-clipping, cloth/cape-does-not-twitch]
---

## Root causes found (2026-11-08)

- The shirt hem drifted forever: RigidWorld::moveKinematic to the same pose woke the Jolt bodies (and the
  shirt) every frame. Fixed with zero velocity instead.
- The Fabrics drapes never slept: ClothSystem::setWind woke every cloth on every gust change. Now only if
  the wind on it is above calm or changed more than kWindWake since it slept. Fabrics physics 9.3 -> 1.9 ms.
- Sheets fell through sleeping sheets: a patch counts as busy if it moved more than 0.5 thickness.

## Kees's other cloth rules

The bed pillow should be a soft body with cotton-filled properties (today a Jolt pressure bag; he may still
want FEMFX). Cloth is at the bottom of the list now (good enough for now).
