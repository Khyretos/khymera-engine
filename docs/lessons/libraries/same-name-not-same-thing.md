---
id: libraries/same-name-not-same-thing
title: Same name does not mean same thing
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [102]
tags: [fonts, icons, font awesome, update]
what: Font Awesome's icon names survived, but the file format changed and a line height inside the file made every icon 4% bigger.
why: Changes no compiler reports are the ones that reach the screen.
how: Draw old and new files through the same loader the editor uses and compare the boxes in numbers, not by eye.
source: job sheet TEST-102-fontawesome.md
---

## Lesson (tested in the cloud)

Same name does not mean same thing. The risk the audit named was "icon names changed", and that turned out fine: all 40 names survive, and a missing one would have been a compile error anyway. The two real changes were ones no compiler reports: the file format (no more .ttf) and the line height written inside the file, which quietly made every icon 4% bigger. I found the second one only because I drew the icons with the old and the new file through the same loader the editor uses and compared the boxes in numbers, not by eye: one pixel on a 14-pixel icon is easy to miss in a screenshot and easy to see in a table.

From the job sheet TEST-102-fontawesome.md (task 102).
