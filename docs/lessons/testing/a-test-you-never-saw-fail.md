---
id: testing/a-test-you-never-saw-fail
title: A test you have never seen fail has not proven it can
area: testing
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [tracy, profiler, canary, tests]
what: A Tracy update connected fine but delivered zero zones.
why: "'It connects' is not 'it works'."
how: Count what arrives, then run once with the fix taken out to see the number go to 0.
source: job sheet TEST-102-tracy.md
---

## Lesson (tested in the cloud)

"It connects" is not "it works". The tempting test for a profiler update is: start the game, see the viewer connect, done. Here that would have passed with the bug in: connection fine, frames fine, zero zones. So I counted what arrived: one program sending zones, Tracy's own recorder receiving, and a number at the end. Then I ran it once more with the fix taken out, to see the number go to 0. A test you have never seen fail has not proven it can.

From the job sheet TEST-102-tracy.md (task 102).
