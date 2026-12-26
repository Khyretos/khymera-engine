---
id: network/a-body-put-somewhere-jumps-there
title: "A body put somewhere else jumps there on the clients, not slides"
area: network
kind: fix
status: queued
date: 2026-11-26
tasks: [rule]
tags: [network, interpolation, teleport, setPosition, snapshot, bodies]
what: "physics.setPosition (fd3cd03ff, review 2026-11-26) moves a server body at once, but clients drew server bodies between two snapshots and slid it from the old place to the new one across the gap. Players already had a teleport check (a flag or more than 8 m); bodies had none."
why: "A teleport that slides looks like the body flew through the walls in between."
how: "interpolate(NetBodyState): a body that moved more than 8 m between two snapshots and more than twice what its speed explains (mean speed x the gap, plus 1 m) is shown at the old place until the new snapshot, then at the new one. A rocket that really flew the distance still slides."
purpose: "Every server body that scripts can move (physics.setPosition), in every online game."
kees: "(none: engine review)"
source: "Engine review of fd3cd03ff for the coordinator (2026-11-26). Test NetSession.ABodyPutSomewhereElseJumpsThereAndAFastOneStillSlides."
related: []
---

## Lesson

Interpolating snapshots hides the network's steps, but it also turns every
jump into a slide. When a state can change at once (a teleport, a respawn),
the client needs to tell the two apart: a flag in the message, or a rule on
what the motion explains. Bodies have no flag, so the rule compares the jump
with the speed the two snapshots carry.

## Proof [theory until an online run]

Unit test only.
