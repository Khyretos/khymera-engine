---
id: performance/lua-generational-collector
title: Lua's generational collector can be switched on
area: performance
kind: technique
status: queued
date: 2026-11-23
tasks: [109]
tags: [performance, lua, garbage, scripting]
what: Scripts that make a small table every frame spent their time in Lua's incremental collector.
why: A vector or table per frame is the usual script pattern; a faster collector gives frame time back to the game.
how: ScriptVM can run Lua's generational collector (Limits::generationalGc, or KHY_LUA_GC=generational for any game); off by default until the PC's frame times say it is better.
purpose: If a script makes many short-lived tables, try KHY_LUA_GC=generational and compare the frame time.
settings:
  - name: KHY_LUA_GC
    default: incremental
    range: incremental or generational
    does: Picks Lua's garbage collector for the run (developer builds); wins over the C++ setting.
proof: []
---

## What happened

The engine never called `lua_gc`, so every game used Lua's incremental collector. A script that makes 200,000 short-lived tables took 28.7 ms in the cloud.

## The fix

`ScriptVM::Limits::generationalGc` and `KHY_LUA_GC` select the generational collector (`lua_gc(L, LUA_GCGEN)`); `ScriptVM::collector()` reads the mode. Same script, same result, 25.7 ms (10% less). Default unchanged.

## How to check it

`ScriptVMCollector.*` (mode defaults, the switch wins, both modes give one answer). Timing: `ScriptVMCollector.DISABLED_PrintsTheTimeInBothModes`; on the PC run the showcase and first_lua_game with `KHY_LUA_GC=generational` and without.

## Lesson

Garbage collection mode is a cheap experiment for script-heavy games: switch it by environment variable and compare frame times before changing a default.
