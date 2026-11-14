---
id: lighting/lamps-fade-with-distance
title: Street lamps fade with distance (no hard pools, no dark bands)
area: lighting
kind: fix
status: merged
date: 2026-11-14
tasks: [133f, 133c]
tags: [point lights, inverse square, falloff, range, bands, torch, darkness]
what: "Diagonal dark bands crossed the plaza at night, and the dungeon was evenly lit beige: point lights only had a range window (1-(d/r)^4)^2, so they lit their whole range evenly and stopped hard."
why: Real light fades with distance; an even pool with a hard edge makes stripes between lamps and kills darkness.
how: "Lamps use inverse square, 1/(1+d^2), times the range window (Light::inverseSquare, opt-in; negative intensity in the many-light GPU record). Street lamps: range 12, intensity 80. Dungeon: no ambient, torch 12, wall torches 8, brazier 16."
purpose: Any lamp, torch or fire in a game should use inverse square; use the range only to cut the cost.
source: 133e PC stills (plaza bands); 133c PC run (dungeon mean grey 98/255)
settings:
  - name: light.point{inverseSquare = true}
    range: Lua
    does: inverse-square fade for a script light
  - name: KKE_TOWN_LAMP_FADE
    default: 1
    range: 0 or 1
    does: 0 = the old even pools
  - name: street lamp range / intensity
    default: 12 m / 80
    does: the town's lamp look (TownLife.cpp lampLook)
proof: [showcase/3d-gameplay/task133f/, showcase/rendering/task133c/]
related: [lighting/night-works-together, lighting/count-lights-per-pixel]
---

## Lesson 133f (tested)

The ticket said "shadow bands", but turning every shadow off would have kept them: the dark stripes were
simply where no lamp reached. A tiny script that lit a flat wall with the town's lamp spacing (15 m apart,
4.55 m from the shop fronts) reproduced the stripes exactly, before any build. Before hunting a "shadow
bug", light the same spot with every shadow off; if the dark is still there, it is the light's reach.

## Lesson 133c round 2 (tested)

The first guess was "too much ambient". A cloud run with the torch removed measured mean grey 0.1, so the
ambient was not it. Turn each light off on its own and measure what is left; the light's law, not the
mood, was the problem. Dungeon start frame mean grey 49 -> 2.3.

Cost: inverse square lists more lamps per pixel (street 2.05 -> 3.3, plaza 1.4 -> 2.7).
