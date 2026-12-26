---
id: libraries/low-risk-is-a-guess
title: "\"Low risk\" is a guess made before reading"
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [102]
tags: [stb, astcenc, inter, update, routine]
what: Three of fourteen 'low risk' updates were not what the table said.
why: Skipping the routine because a table said 'low' is how a small update becomes a long evening.
how: "Give every update the same routine: look at what changed, build strict, run every test, and compare written files byte for byte."
source: job sheet TEST-102-lowrisk.md
---

## Lesson (tested in the cloud)

"Low risk" is a guess made before reading, and three of fourteen guesses were off. stb's "three months of small fixes" was 300 commits. astcenc's "patch" changed a function we call. And Inter's update did not exist: the new release holds the font file we already have. None of that was dangerous, because each one got the same routine as a risky update: look at what really changed, build strict, run every test, and for the two that write files (baked scenes, compressed textures) compare old output with new output byte for byte. The routine is cheap; skipping it because a table said "low" is how a small update becomes a long evening.

From the job sheet TEST-102-lowrisk.md (task 102).
