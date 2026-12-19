---
id: process/a-hot-reload-hands-over-the-world-not-the-code
title: "A hot reload hands over what the code holds and takes back only the code itself"
area: process
kind: technique
status: queued
date: 2026-12-19
tasks: [G898]
tags: [hot-reload, carry, cart, engine-first]
what: "KD's hot library restarted the level on every C++ reload: the old build let go of the held piece and removed the barrows, so a change to the carry or the barrow could not be tried on the same piece."
why: "LIST row G898, out of LATER: keep playing across a reload of the KD code."
how: "hotSave writes every carry and cart field (KdHotState.h put/take; tunables only when off their default) and marks the hand-over; shutdown then only releases carry.*/cart.* and the player's handsOn lambda; hotLoad reads them back and sets handsOn again. KHY_OPTION_KD_HOT_RESTART=1 = old restart."
proof: [games/kreative_destruction/src/KdHotState.h, games/kreative_destruction/src/hot/KdGameplay.cpp, tests/test_kd_hot_state.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "KD hot reload keeps the held piece and the barrow (G898)".

Anything a library hands to the engine that holds its code (a std::function, a Lua function) must be taken back before
the library goes, even when its data stays: the new build hands in its own again.
