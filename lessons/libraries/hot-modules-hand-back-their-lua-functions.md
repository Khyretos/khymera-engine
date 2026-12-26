---
id: libraries/hot-modules-hand-back-their-lua-functions
title: "A hot C++ module hands back its Lua functions before its code is unloaded"
area: libraries
kind: fix
status: queued
date: 2026-12-19
tasks: [rule]
tags: [hot-reload, lua, modules, game-code]
what: "A game's C++ module that gives Lua functions (KD's carry.* and cart.*) could not be a hot module: the script VM kept every registered function object for good, so after a reload unloaded the old build, destroying or calling one ran code that was gone."
why: "Kees 19 Dec: a game's own C++ must change without rebuilding the engine; hot modules are how, and game modules give Lua their API."
how: "ScriptVM::releaseFunctions(table) destroys a table's function objects while the module's code is still loaded (call it in shutdown()); a released function answers a Lua error until registered again, and the new build's function goes into the same slot, so closures a script kept call the new code."
purpose: "Every hot module with a Lua API (docs/HOT_RELOAD.md, Lua functions from a hot module)."
proof: [engine/src/ScriptVM.cpp, tests/test_script_vm.cpp]
source: "EDITOR plan 19 Dec (editor level plan, part d)"
---

## How to check it

`khy_tests --gtest_filter=ScriptVM.ReleasedFunctionsAnswerAnErrorAndComeBackInTheSameSlot`.
