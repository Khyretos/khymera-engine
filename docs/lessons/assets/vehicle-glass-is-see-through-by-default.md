---
id: assets/vehicle-glass-is-see-through-by-default
title: "Vehicle windows are see-through by default, so the driver shows"
area: assets
kind: fix
status: queued
date: 2026-12-13
tasks: [G670]
tags: [vehicles, synty, glass, model cuts, alpha]
what: "Only Chaos Buddies' trucks had see-through windows: it cut the pickup's painted-in windows itself and set their alpha. In every other game, a driver sat behind solid glass."
why: "Synty vehicles paint their windows into the body's atlas, and the engine had no glass of its own. Each game had to find the window's UV rectangle and set alpha by hand."
how: "vehicle.spawn draws every body material named glass or window at alpha 0.35; `glass = false` or a number changes that, and `alpha = {...}` wins. The engine ships cuts for the packs it knows in assets/kits/model_cuts.json, under each game's model_cuts.json (a game's cut of the same name wins)."
purpose: "Any game's vehicle shows who drives it without game code, on PC and phone (the glass is the cheap blended pass)."
---
Proof: tests ModelFaceCut.TheEnginesCutsGoUnderTheGamesAndTheGamesOwnNameWins and VehicleModel.ItsGlassIsTheMaterialsNamedGlassOrWindow. The driver through the windows is filmed on PC, where the Synty vehicles are. The windows of the mini loader and the container truck need a KHY_UV_PROBE run on the PC.
