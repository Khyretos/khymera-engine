---
id: animation/a-high-guards-elbows-rise
title: "A high guard's elbows rise: the usual elbow way follows the hand's height"
area: animation
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [weapon, style, elbow, guard, ox, high guard, arms, weapon arts]
purpose: "Every weapon style: keys with the hilt above the shoulder get believable arms without an elbow set by hand."
what: "Kees set the ox guard's elbow up and out by hand ([0.5, 0.85, -0.1]) and moved the high guard's hilt outside the shoulder; the solver's one default (elbow down and out) is wrong for every high key, and 7 styles x 13 keys will not be corrected by hand."
why: "Weapon arts design (5 Dec), point 3: an elbow hanging under a raised hilt is what made him reach for the elbow first."
how: "formMainElbowFor(hand): down and a little out as before, turning to up and out as the key's hand rises from 0.05 to 0.3 arm lengths above the shoulder; the other elbow stays down and in (raised, its forearm went into the head on the ox guard: BodyContact test). A key's own elbow still wins; blends between keys use each key's usual way. His two guard edits were copied to assets/combat (the shared styles) too."
---
[theory] until the Battle Test shows the ox, high guard and overhead chamber old against new on the PC, with body contact depth
as the number (longsword arms still went 3 to 4 cm into the body). Test: tests/test_weapon_form.cpp
TheUsualElbowRisesWithAHighHand.
