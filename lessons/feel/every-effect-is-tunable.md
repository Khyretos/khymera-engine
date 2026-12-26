---
id: feel/every-effect-is-tunable
title: Every visual effect has a game knob and a player setting
area: feel
kind: direction
status: standing
date: 2026-11-01
tasks: [rule]
tags: [settings, weather, particles, slider, player options, graphics]
what: "Nothing visual is set in stone: each effect has a float the game can set (a Lua call) and a player setting (settings.json graphics.* plus a row in the Settings menu) that turns it down or off."
why: Taste and hardware differ; Kees wants weather to range from light showers to storms and players to turn effects off for speed or taste.
how: Add the game knob and the player setting in the same change as the effect. Scale only what is drawn, never the simulation state, so games can still read it.
purpose: When a game needs a calmer or cheaper look, turn the knob; never fork the effect.
kees: weather should always be manageable ... akin to setting a slider or float value ... a user should be able to disable weather effects ... this is a visual choice
source: Kees 2026-11-01
settings:
  - name: weather.particles / weather.surfaces / weather.clouds
    range: 0..1
    does: how much rain/snow is drawn, how wet surfaces look, how much cloud (Lua)
  - name: graphics.weatherParticles / weatherSurfaces / weatherClouds
    range: 0..1
    does: the player's matching settings
related: [feel/performance-first-60-fps, feel/new-technique-is-a-mode]
---

## Example

Weather v2 is the model: `weather.particles`, `weather.surfaces` and `weather.clouds` for the game,
and `graphics.weatherParticles`, `weatherSurfaces` and `weatherClouds` for the player. Later effects
follow the same pattern: mist density and heaviness (96d), splash spray (`graphics.waterSpray`, 140),
lamp glow (133e), destruction detail (144).

Also from the same day: characters never get snow on them.
