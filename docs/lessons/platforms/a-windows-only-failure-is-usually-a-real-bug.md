---
id: platforms/a-windows-only-failure-is-usually-a-real-bug
title: A test that fails only on Windows is usually a real Windows bug
area: platforms
kind: method
status: merged
date: 2026-11-13
tasks: [139]
tags: [windows, wine, paths, files]
what: 9 of 11 Windows-only failures were engine bugs players would hit (moods never saved, emoji never shown).
why: Changing the test would have shipped the bugs.
how: Look at what the engine does first; close a file before replacing it; turn '/' paths into the platform's separators.
source: job sheet TEST-139.md
---

## Lesson (tested)

A test that passes on Linux and fails on Windows is usually a real Windows bug, so look at what the engine does before you change the test. Here, 9 of the 11 failures were engine bugs players would hit: moods that never saved, and emoji that never showed on Windows and the phone. Two habits catch most of them: close a file before you replace it, and when you add a '/' path to a folder, turn the result into the platform's own separators.

From the job sheet TEST-139.md (task 139).
