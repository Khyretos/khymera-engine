---
id: testing/a-dark-level-proof-lights-it-first
title: "Row 178's mist tour filmed black: the rule book's rooms are dark until lit"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: ["178"]
tags: [proof, dungeon, lighting, recipe]
what: "BUILD on 322e12fe7: the AIR_SHOW room tour (LAYOUT=gen) logged every room's mist right, but all 18 lights were off and every frame was black."
why: "Not an engine fault: the dungeon is dark by design until the player takes the torch and lights the lamps. AT=hall lights everything, but only for the drawn map's hall; the recipe had no way to light a generated dungeon."
how: "dungeon.lua: KHY_OPTION_LIT=1 puts the torch in hand and lights every lamp where you start, with any layout. The 178 recipe adds it."
purpose: "Pictures of a dark level show what the row is about."
---
Proof: the 178 rerun with KHY_OPTION_LIT=1: lit rooms, mist to the knee and over the head where the log says so.
