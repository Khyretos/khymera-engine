---
id: libraries/boring-updates-are-the-goal
title: Small regular updates keep the big ones from piling up
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [gtest, renovate, dependencies]
what: GoogleTest moved three versions with one line and one test run.
why: ImGui took 22 months of changes at once because small updates were skipped.
how: Update often; Renovate makes it automatic.
source: job sheet TEST-102-gtest.md
---

## Lesson

The boring update is the goal. A test tool that moves three versions and changes nothing you can see is what a healthy dependency looks like. It took one line and one full test run. Doing these small ones regularly is what keeps the big ones (ImGui took 22 months of changes at once) from piling up; the Renovate config at the end of this task is there to make that automatic.

From the job sheet TEST-102-gtest.md (task 102).
