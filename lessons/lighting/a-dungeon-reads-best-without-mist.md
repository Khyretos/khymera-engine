---
id: lighting/a-dungeon-reads-best-without-mist
title: "A torch-lit dungeon read best without mist; mist is for caves and open, lit spaces"
area: lighting
kind: direction
status: queued
date: 2026-12-14
tasks: ["178"]
tags: [mist, dungeon, cave, mood, direction]
what: "Comparing no mist, the old mist and the r2 mist in the dungeon demo, the user picked no mist. The dungeon's mist is off by default now; MIST=on and MIST=old still show it."
why: "In tight rooms lit by a torch, ground mist mostly carried or hid the torchlight. The references that work are caves with outside light coming in, where the mist does the lighting."
how: "dungeon.lua 'Mist in the hall' setting defaults to off; mistWanted() = (MIST=on|old or the setting) and not MIST=0; room_air.lua follows it. The mist code and its switches stay for the later cave/dungeon ambience row."
purpose: "Choose mist by the kind of place: caves with light coming in get it, tight torch-lit dungeons look better without."
source: "user 14 Dec 13:34 NL, after the three-way mist sheets"
---
References: the shared project files, references/dungeon-ambience-1214. Later row: a wider dome test scene with the dungeon packs, one torch plus mist without light bleed, then sunlight through a ceiling hole with mist and drips.
