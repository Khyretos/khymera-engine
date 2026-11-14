---
id: cloth/a-sleeping-body-is-still-an-obstacle
title: A sleeping body is still an obstacle
area: cloth
kind: technique
status: merged
date: 2026-11-07
tasks: [earlier]
tags: [hair, cloth, sleep, collision]
what: Hair rested on a sheet for 2.5 s, then fell through once the sheet slept.
why: Sleeping must never switch collision off.
how: Count sleeping cloth when deciding what is near; see the body.
source: thread lesson file clothes/lesson.md
---

## The lesson as written by its thread

Bug: hair rested on a cloth sheet for 2.5 s, then fell through it.
Cause: the collision pass only counted cloth that was *awake* when deciding
whether hair was near cloth. Once the sheet settled and Jolt put it to sleep,
the hair was left out of the pass and gravity pulled it through.

How it was found: print one number per 10 steps (lowest hair y, lowest sheet y).
The sheet's value froze at the same moment the hair's dropped: sleep.

Rule: when you gate work on "is the other thing active?", ask whether the
moving side still needs the resting side as an obstacle. Usually it does.
Check: a test that runs long enough for things to fall asleep (4 s at 60 Hz).

From the thread lesson file clothes/lesson.md.
