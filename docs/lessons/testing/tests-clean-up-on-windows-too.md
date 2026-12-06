---
id: testing/tests-clean-up-on-windows-too
title: "Tests clean up and pick paths that work on Windows too"
area: testing
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [tests, windows, msys2, files, git, portability]
what: "12 of 4472 khy_tests failed on the Windows native build (n76): mostly cleanup and path assumptions in the tests, two answers that differ by platform."
why: "Windows can't remove an open or read-only file, won't set a folder's time, gives a drive to a rooted path, answers -1 for a broken Vulkan layer and SDL's pref path ends in a backslash; llvmpipe there can be slower than a GPU step may take."
how: "Close the test's own reader before remove_all; khy_test::removeTree (tests/TestFolders.h) clears read-only bits (git objects); set a folder's time with an error_code; build paths per platform; a write that must fail goes inside a file, not /proc. Engine: userDataFolder returns '/' separators."
purpose: "khy_tests passes on every platform the games ship on."
---
MpmWaterGpu skips (with the reason) when the GPU never finishes a step within the second the water allows.
