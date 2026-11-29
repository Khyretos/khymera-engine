---
id: lighting/night-works-together
title: "The night works together: moon by phase, clouds dim it, lamps on"
area: lighting
kind: fix
status: merged
date: 2026-11-13
tasks: [133b]
tags: [night, moon, moonlight, stars, clouds, street lamps, ambience, mood]
what: At night the town had a starry sky and a moon but no moonlight, and no street lamps.
why: "The night must build the ambience the way daylight does: a clear full-moon night is brighter than a cloudy one."
how: The moon is the night key light, by phase (full 0.6), with a deep blue moonlit sky glow as fill; cloud cover from the weather dims both; Synty lamp poles (or plain shapes) with point lights; the two nearest lit lamps get point shadows.
purpose: Every game with a day/night cycle uses the same clock; tune strength and fill before adding lights.
kees: if it's a starry night with a moon, then you should have moonlight, and if it's a starry night with a lot of clouds, then it's a bit darker. So these things need to work together correctly ... This is very important for creating the correct ambiance, as we did with the daylight.
source: Kees 2026-11-13 16:56
settings:
  - name: clock.moonLight / clock.moonSky
    range: Lua
    does: moonlight strength and the moonlit sky fill
  - name: KHY_LAMP_SHADOWS
    range: count
    does: how many nearest lamps get point shadows
proof: [showcase/3d-gameplay/task133b/]
related: [lighting/key-light-is-the-moon-at-night, lighting/lamps-fade-with-distance]
---

## Lesson (tested)

The engine already had a moon as its night key light, so "no moonlight" was a matter of strength, not of a
missing feature: at 0.4 with no sky glow, walls facing away from the moon rendered pure black, which reads
as "unlit". A deep blue moonlit sky plus a phase curve made the difference measurable: average brightness
of the same frame 34 (old) vs 48 (clear full moon) vs 31 (overcast) vs about 25 (new moon). Before building
a new light, measure what the existing one adds to the frame; tune strength and fill first.
