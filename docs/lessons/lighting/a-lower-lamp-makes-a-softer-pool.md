---
id: lighting/a-lower-lamp-makes-a-softer-pool
title: "A street lamp's light sits lower than its head, so each pole has a soft pool"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: [G593]
tags: [lights, street lamps, falloff, inverse square, night, moon]
what: "Windows proof on a8252948f at 21:00: the street no longer washed out, but the near road was one flat bright area with a hard rim and no pool per post, and the house fronts were almost black."
why: "An inverse-square point light 4.15 m up fades only 2x from under the pole to 4 m out, so the range (7.5 m) cut the light off at a rim instead. The fronts facing away from the moon got only the moonlit sky's fill (0.6)."
how: "CB town.lua: the post's light 2.6 m up (POST_LIGHT_Y), POST_LIGHT 5, POST_RANGE 11: 3x dimmer 4 m out, 6x halfway to the next post, the rim past that. daynight.lua: MOON_LIGHT 0.15, MOON_SKY 1.2 (tunable, applied live). KHY_OPTION_G593=before keeps the old night. [theory: not built]"
purpose: "Point lights only: a pool's shape comes from the light's height against the spacing, not from the range."
proof: [games/chaos_buddies/scripts/town.lua, games/chaos_buddies/scripts/daynight.lua]
source: "Windows proof G593 a8252948f (PARTIAL)"
related: [lighting/street-lamp-reach-matches-pole-spacing, lighting/floods-and-room-lights-fade-too]
---

## How to check it

Run the G593 recipe at 21:00 on the street (zz_round1212 lamps run), with and without KHY_OPTION_G593=before. Under each
post the road is lit, it fades softly with no hard edge, and between two posts it is dark. The house fronts near a post are
lit, and fronts away from the moon read as dark blue rather than black.

## Lesson

With no spot lights, a point light's height sets how its pool falls off; the range only says where it stops. Pick the height
from the spacing and put the range past the halfway point.
