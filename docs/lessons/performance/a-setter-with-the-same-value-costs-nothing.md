---
id: performance/a-setter-with-the-same-value-costs-nothing
title: A setter called with its current value must cost nothing
area: performance
kind: fix
status: merged
date: 2026-11-14
tasks: [148]
tags: [spikes, stutter, town, setVisible, frame time]
what: The living town jumped 2 ms on every 16th frame.
why: Regular spikes are felt as stutter even when the average is fine.
how: setVisible returns early when nothing changed.
purpose: Every setter in game code checks for 'no change' first.
source: job sheet TEST-148
---

## Lesson (tested)

The cloud capture before and after shows the 2 ms jump on every 16th frame gone, only because `setVisible`
now returns early when nothing changed.

Still open (148b): Kees to play the night town in a normal window and say whether it stutters; test runs on
a hidden workspace show slow frames at vsync even though the work fits in 16.7 ms.
