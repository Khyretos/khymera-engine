---
id: physics/count-what-the-player-notices
title: Count what the player hears and sees, not internal events
area: physics
kind: method
status: merged
date: 2026-11-14
tasks: [132d]
tags: [tests, rubble, sleep, compilers, flaky]
what: A test wanted the rubble heap to fall asleep exactly twice; GCC 16 put it to sleep three times before the second blast.
why: Internal event counts vary by compiler and thread count; what the player notices does not.
how: Check awake bodies, loud contacts and 'still waking late' with limits (before the blast 1..5 sleeps, none after 20 s; after it the last sleep within 8 s), and print the times.
purpose: Game tests assert on what a player would notice.
source: job sheet TEST-132d
related: [destruction/rubble-goes-quiet]
---

## Lesson (tested)

Count what the player hears and sees (awake, loud, still waking late), not how many internal events it took
to get there. Cloud: sleep at 6.8 s, re-sleep 1.0 s after the blast. Sorted contacts make each compiler
deterministic, so a 10 s limit cannot flake on the PC's 9 s.
