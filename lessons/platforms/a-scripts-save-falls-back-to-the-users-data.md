---
id: platforms/a-scripts-save-falls-back-to-the-users-data
title: "A script's relative save that can't be made where the game started goes to the user's data"
area: platforms
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [saves, store, install, sqlite]
what: "On the installed n77 build walk_demo logged 'store.add: can't open the save save/scripts.db': every store.* and saves.* call of a script failed."
why: "ScriptModule's default store is sqlite:save/scripts.db, relative to wherever the game was started; an installed game is often started from a folder it may not write."
how: "ScriptStore::store(): when a relative sqlite file can't be opened, it opens the same name under userDataFolder('scripts') and logs where. Test: ScriptStore.ARelativeSaveThatCantBeMadeHereGoesToTheUsersData."
purpose: "Any file a game writes: never only relative to the start folder; fall back to the user's data folder."
---
A development run that can write where it starts keeps its saves where they were.
