---
id: testing/tests-read-memory-through-the-engine
title: "Tests read memory through khy::platform, never /proc, so they build on Windows"
area: testing
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [tests, windows, memory, platform, msys2]
what: "The Windows native build (MSYS2 g++ 16.2) of khy_tests failed in test_collision_shapes.cpp: rssKb() read /proc/self/statm and called sysconf(_SC_PAGESIZE)."
why: "A test that reaches the OS itself builds on one platform only; the engine already has the reading for every platform."
how: "Use khy::platform::residentMemoryMb() (khy/Platform.h: /proc on Linux, GetProcessMemoryInfo on Windows). test_collision_shapes and test_house_cost now do; no unistd.h in tests."
purpose: "khy_tests must build on every platform the games ship on."
---
Rule 8 of AGENTS.md holds for tests too: the engine's API, not the platform's.
