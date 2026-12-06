---
id: process/falling-off-does-not-mend-the-city
title: "A Recover path back to a goal keeps what the goal had counted, and stays in its race"
area: process
kind: fix
status: queued
date: 2026-12-06
tasks: [209h]
tags: [gpmn, recover, respawn, destroy, first, race, save-load]
what: "In Break the City, falling off the edge took the Destroy goal's Recover path (respawn) and came back to the goal with its count at 0, and outside the First race against the clock: the buildings already down no longer counted, and winning left the clock token running."
why: "The world does not mend when the player respawns: three buildings down stay down. A game that forgets them punishes a fall far harder than its maker meant, and a child sees the counter jump back."
how: "ProcessRun::failToken keeps a counting event's count and total (Collect, Defeat, Destroy) when its Recover path is taken, and gives them back to the token that path brings back to the same node; the kept counts save with the tokens. The Recover path also keeps the token's First group, so the race's other ways still cancel it and it cancels them."
purpose: "Any Recover path that returns to the goal it left (respawn, back to the entrance, reset the room) in a process game."
proof: [tests/test_process_run.cpp, tests/test_break_the_city.cpp]
related: [process/a-diagram-runs-as-tokens-on-a-fixed-tick, process/a-zone-is-an-area-event-the-rest-is-a-signal]
---

## What happened

Task 209h, the proof of concept of the notation: the diagram is `start -> generate city -> first(destroy 50 %
-> win, timer 180 s -> lose)` with a Recover edge `destroy --die--> do respawn -> destroy`. The interpreter
kept counts on the token, and a failed token's Recover path made a fresh one (count 0, group 0).

## Watch for

A Recover path that goes somewhere else (Lose, another act) leaves its kept count behind unused; it is
cleared when the game ends. A Recover path that wants a fresh start on purpose (reset the room's coins)
should go to a new Collect node rather than the one it left.
