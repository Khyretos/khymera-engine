---
id: process/a-zone-is-an-area-event-the-rest-is-a-signal
title: "Game processes hear zones by themselves and everything else by one call"
area: process
kind: technique
status: queued
date: 2026-11-23
tasks: [209]
tags: [gpmn, lua, zones, hooks]
what: "The process.* Lua API loads a checked diagram, ticks it with the game, turns a player entering a zone into an Area event, and takes every other event as process.signal."
why: "The engine already knows zones, but not what a game means by 'a coin' or 'a wall'; making the game say it in one line keeps the diagram free of engine details."
how: "ScriptProcess chains onto the zone set's onEvent (after the wires), runs each step through the function process.onStep set, and queues ProcessEnter and ProcessEnd so the hooks run after the call that caused them returned."
purpose: "Use it for every game's goals; test a diagram with a fake script and a zone, as tests/test_script_process.cpp does."
proof: []
---

## What happened

Task 209e: the interpreter (209d) needed a way into the game. Two things are automatic (Timer and Area); the rest is signalled, so a game with its own pickup code adds one line there.

## Watch for

The zone callback is a single slot the wires already use. ScriptProcess keeps the earlier callback and calls it first; bind it after the wires or it is overwritten.
