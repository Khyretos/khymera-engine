---
id: process/a-diagram-runs-as-tokens-on-a-fixed-tick
title: "A game diagram runs as tokens that move only on the fixed tick"
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [209]
tags: [gpmn, interpreter, determinism, save-load]
what: "khy::ProcessRun plays a checked process diagram: tokens wait on events, pass through steps, split and join at gateways, and its whole state saves to JSON."
why: "A run that advances only on update(dt) and signal() replays the same way and can be saved mid-game; a loop that asks inside one tick would spin."
how: "A token enters a node and settles: steps call the host and move on, events wait for update or signal, All joins wait for every incoming edge, First cancels its siblings by sharing a group id, an Act runs the diagram of its children, a failure takes a Recover edge or loses the game, and a Loop waits one update before it asks again."
purpose: "Drive every game's goals from one diagram the editor can draw; test it headless with a fake host."
proof: []
---

## What happened

Task 209d: the validator (209c) says a diagram can be finished; the interpreter has to actually finish it. Tests: `tests/test_process_run.cpp` (timer, either by fact, split/join, first, collect and destroy percent, recover, act, loop, save and load, event order).

## Watch for

A Loop that asks as soon as a token arrives never lets the game tick. It waits one update; the interpreter also stops a diagram that repeats ten thousand zero-time steps in one update and loses the game with a message.
