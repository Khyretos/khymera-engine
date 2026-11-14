---
id: platforms/a-probe-process-still-writes-to-the-terminal
title: A program started only to probe still writes to the terminal
area: platforms
kind: method
status: merged
date: 2026-11-13
tasks: [141]
tags: [posix_spawn, spd-say, screen reader, terminal]
what: Checking whether spd-say exists printed its banner in the terminal.
why: Noise in the player's terminal looks broken.
how: Give every posix_spawn file actions that point 0/1/2 at /dev/null, and check the exit status.
source: job sheet TEST-141.md
---

## Lesson

A program started only to see whether it exists still writes to our terminal: give every
posix_spawn file actions that point 0/1/2 at /dev/null, and check the exit status, not only that
the spawn worked.

From the job sheet TEST-141.md (task 141).
