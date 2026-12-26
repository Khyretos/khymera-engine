---
id: process/the-last-one-to-write-wins
title: The last one to write wins
area: process
kind: method
status: merged
date: 2026-11-09
tasks: [15c]
tags: [settings, window, order, KHY_WINDOW]
what: KHY_WINDOW opened 1280x720, then the saved settings resized the window.
why: A later step quietly undid an earlier one, twice.
how: Find every writer of a value and their order; see the body.
source: thread lesson file quality/task15c/lesson.md
---

## The lesson as written by its thread

Two bugs in this task have the same shape. Each time, a later step quietly undid an earlier one.

1. **KHY_WINDOW.** The window opened at 1280x720. A few milliseconds later, the settings were
   loaded and applied, and they resized it to the saved 3820x2104. Reading the override earlier
   did not help, because the override has to be checked wherever the size is set. Now
   `applyMode` and `setFullscreen` ask `windowModeFor(pin, asked)` every time.
2. **CSS.** `.row.hidden { display: none }` and `.row.choice { display: flex }` are both two
   classes, so they weigh the same, and the rule written later wins. A hidden choice row
   kept `flex`.

Try it (cloud build):
```bash
xvfb-run -a ./bin/khy_tests --gtest_filter='WindowPin.*:DemoPanelLayout.*'
```
Then move `.row.hidden { display: none; }` back above `.row.choice` in DemoPanelModule.cpp and rebuild.
`DemoPanelLayout.HiddenRowsOfEveryKindAreGone` fails with "choice". That is the bug, caught by a test
that lays out the real stylesheet instead of reading it.

Rule of thumb: when an override "doesn't work", look for who writes the same value *after* you.

From the thread lesson file quality/task15c/lesson.md.
