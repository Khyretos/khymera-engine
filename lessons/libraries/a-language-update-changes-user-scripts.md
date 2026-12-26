---
id: libraries/a-language-update-changes-user-scripts
title: A library can change a rule of the language users write
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [lua, lua 5.5, checker, parser, scripts]
what: Lua 5.5 made the loop variable read-only and added new syntax; the checker's own parser stopped at it.
why: Two parsers of one language must agree, or a correct script is reported wrong.
how: Write the new syntax once and make both parsers read it; Lua's verdict wins when they disagree.
source: job sheet TEST-102-lua.md
---

## Lesson (tested in the cloud)

A library can change a rule of the language your users write in. Lua 5.5 made the loop variable read-only: the old script is not wrong at runtime, it no longer loads at all. The engine has two parsers for Lua (Lua's own, and the checker's), and after an update they must still agree. The test for that is to write the new syntax once and make both read it: Lua accepted `global function f(...args)`, the checker's parser stopped at it until it was taught. The engine already had the safety net for this case (Lua's verdict wins and the checker says "the checker can't read this"), so nobody would have been told a correct script is wrong; the patch makes the checker useful on new scripts again.

From the job sheet TEST-102-lua.md (task 102).
