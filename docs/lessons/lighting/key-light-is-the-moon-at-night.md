---
id: lighting/key-light-is-the-moon-at-night
title: At night lights[0] is the moon, not the sun
area: lighting
kind: fix
status: merged
date: 2026-11-14
tasks: [133d]
tags: [night, moon, sun, key light, street lamps, shops]
what: "The street and flat lamps never came on at night and the shops stayed black: code asked 'how high is lights[0]?' to mean 'is the sun up?', and at night lights[0] is the moon."
why: One wrong reader of a shared slot broke three things at once.
how: townIsDark(key, lighting.night.keyIsMoon) asks the clock, not the key light's height. Closed shops keep window light 0.35 until 23:30; the Shops tour picks shops that are open at night.
purpose: Ask the clock whether it is night; never infer it from the key light.
kees: Right now the lighting looks very good
source: 133b PC run 2026-11-13 19:13; Kees OK 2026-11-14 18:25
proof: [showcase/3d-gameplay/task133d/]
related: [lighting/night-works-together]
---

## Lesson (tested)

When you change what a shared slot means (the key light becomes the moon), grep for every reader of that
slot and test one of them at the new time of day. The new test runs the real day/night clock at 22:30 and
shows that the old rule says "day".
