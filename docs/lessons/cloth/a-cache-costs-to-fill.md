---
id: cloth/a-cache-costs-to-fill
title: Measure what a cache costs to fill before trusting what it saves
area: cloth
kind: method
status: merged
date: 2026-11-14
tasks: [134c]
tags: [cloth, cache, sub-steps, bed]
what: One search per update for all six sub-steps gave the same cloth but made the bed slower.
why: While everything falls, the list must cover a whole update.
how: Measure the fill cost; see the body.
source: thread lesson file cloth134c/lesson.md
---

## The lesson as written by its thread

Tested lesson: **measure what a cache costs to fill before trusting what it saves.** One search per update for all
six sub-steps gave the very same cloth, bit for bit, yet made the bed slower: while everything falls, the list that
must cover a whole update is 15 times what one pass needs, and checking it each pass cost as much as searching anew.

Also: a "p95 over frames" goal weighs scenes by how many frames they draw, not by how long they run. The Hair scene
(~10 ms every frame) is 4% of the cloth tour's frames, so it sits right at the tour's 95th percentile.

And: a speed-up that changes the order of fixes can't be judged on a 4-core cloud machine (work hardly spreads there)
or on the three tuning scenes alone: the 60 review scenes found one second throw left 4 edges through, so it ships off.

From the thread lesson file cloth134c/lesson.md.
