---
id: world/dungeon-side-rooms-are-forks
title: "A mission dungeon's side rooms count as forks in its stats"
area: world
kind: fix
status: queued
date: 2026-11-25
tasks: [172]
tags: [dungeon, mission, grammar, loops, forks, side-rooms, generator, stats]
what: "Hard grammar dungeons (khy gen dungeon --tier hard --mission grammar) showed side rooms on the map but their stats said forks 0."
why: "PC re-render of 172c, seeds 7 and 42: the forks counter only knew the rule book's sections (paths that part and meet again)."
purpose: "Any generated dungeon from a mission: the stats line says how often the way forks."
how: "placeFromMission counts the mission's side rooms (stat side-rooms); the rules stage adds them to forks."
---
Loops 0 there is real, not a counting slip: a hard mission is mostly a chain of tests (fights, torches, plates), a loop
may never touch or walk round one, and most hard seeds have no place left for one. The space's finding says how many fit
("only N loop(s) fit this mission").
