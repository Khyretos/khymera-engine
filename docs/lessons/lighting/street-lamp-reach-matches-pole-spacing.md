---
id: lighting/street-lamp-reach-matches-pole-spacing
title: "Street lamp reach follows pole spacing; the night exposure lift is the game's choice"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: [G593]
tags: [street lamps, night, exposure, pools, range]
what: "CB at 21:00 from above: the roads were one evenly lit cross with no pool per pole, and the street still looked washed out, even after the lamps fell off with inverse square."
why: "The poles stand about 14 m from their nearest neighbour, 4.15 m tall, but had a 16 m range: each lit the road 15 m round it, over the next two poles. The engine's night exposure lift (2.2) then merged what was left into one glow."
how: "town.lua POST_RANGE 7.5 (about 6 m of road round each pole) and POST_LIGHT 14. New clock.nightExposure(share) (DayNight::nightExposure scales the lift); CB daynight NIGHT_EXPOSURE 0.4. KHY_OPTION_G593=before gives the be78b53e6 night."
purpose: "Set a lamp's range from the spacing of its neighbours: the ground it reaches should be about half the distance to the next pole."
---
Ground reach of a lamp at height h with range r: sqrt(r^2 - h^2). Follows lighting/floods-and-room-lights-fade-too.
