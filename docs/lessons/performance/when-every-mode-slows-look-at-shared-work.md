---
id: performance/when-every-mode-slows-look-at-shared-work
title: When every mode slows by the same amount, look at the work they share
area: performance
kind: method
status: merged
date: 2026-11-14
tasks: [133g]
tags: [cpu, bounce light, shadows, profiling]
what: A CPU cost looked like shadows, but 'shadows off' slowed by the same 0.37 ms.
why: Guessing the wrong system wastes a round.
how: "Find the work every mode runs (here the bounce light) and a bench that moves what the demo moves: a moving lamp cost 2.7x a still one."
source: job sheet TEST-133g.md
---

## Lesson (tested)

The CPU time looked like a shadow cost, but "shadows off" got slower by the same 0.37 ms, so it was not the shadows. The one thing that ran every frame no matter the mode was the bounce light, and the cloud bench showed its price: a moving lamp cost 2.7 times a still one. Lesson: when every mode slows by the same amount, look for the work they all share, and find a bench that moves the same thing your demo moves.

From the job sheet TEST-133g.md (task 133g).
