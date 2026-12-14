---
id: testing/a-proof-film-stays-in-the-room-it-proves
title: "Row 178: the mist A/B couldn't tell knee rooms, the air show passes each room in a second"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: ["178"]
tags: [proof, dungeon, mist, recipe]
what: "BUILD g44 on b302d76a4: the MIST=0 vs on A/B showed clear haze at 2.5 s and only faint after; the AIR_SHOW tour moves room to room every second (the mist takes about a second to settle), so no frame was known to be a settled knee room."
why: "The air show was made for log lines, not pictures: each room is on screen for one second, mid-change, and frames don't say which room they show."
how: "room_air.lua: KHY_OPTION_AIR_ROOM=full|knee|wisps goes to the first room with that air after 1 s and stays (log 'stay: room N ... is knee'). The recipe films A/B per kind of room, shots after 3 s."
purpose: "A proof picture shows one settled state the row is about."
---
Proof: four runs (AIR_ROOM full and knee, each MIST=0 and on): full = haze over the whole view, knee = only the floor softened.
