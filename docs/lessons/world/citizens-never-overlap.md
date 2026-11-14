---
id: world/citizens-never-overlap
title: Two people never stand inside each other
area: world
kind: fix
status: merged
date: 2026-11-14
tasks: [133i]
tags: [crowds, clerks, spacing, clipping, town]
what: Two shop clerks stood next to each other, clipping each other.
why: "Kees: small things like this still look like bugs."
how: "Not fixed yet (task 133i): a minimum spacing for placed citizens and a test that no two citizens overlap."
purpose: Any placed crowd needs a spacing rule and a test.
kees: two shop clerks standing next to each other and clapping [clipping] each other. These are small things that unfortunately still look like bugs.
source: Kees 2026-11-14 18:25
related: [feel/no-clipping, world/interiors-inside-their-rooms]
---

## Plan

Give each placed spot a radius, reject or shift spots that overlap another's radius, and add a test over
the whole town (like `TownKit.ShopAndFlatInteriorsFitTheirRooms` does for rooms).

## Soucouyant result (2026-11-14)

Merged at 77d06c67: the shop clerks stand apart, each with its own shadow.
