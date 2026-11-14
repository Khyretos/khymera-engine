---
id: testing/test-a-scripted-action-alone
title: When a scripted action does nothing, test it alone in a tiny scene
area: testing
kind: method
status: merged
date: 2026-11-13
tasks: [133c]
tags: [scripts, tour, blast, crates]
what: The tour's strike at the crates did nothing; the blast was fine, the character faced the wrong way.
why: A 40-minute rerender per guess is slow.
how: "Run the action alone in a 200-frame script: it splits 'the call is weak' from 'the script aimed it wrong' in minutes."
source: job sheet TEST-133c.md
---

## Lesson (tested)

The tour's strike at the crates did nothing in the first cloud run. Instead of guessing at the strength, a 200-frame script on the starter game blasted the same three wood crates: the old numbers already broke 110 bonds. So the blast was fine and the tour was striking the air behind the character, still facing the way it had walked. One "turn to the crates" step fixed it (next run: both piles in splinters). Lesson: when a scripted action seems to do nothing, test the action alone in a tiny scene first; it splits "the engine call is weak" from "the script aimed it wrong" in minutes, not a 40-minute rerender.

From the job sheet TEST-133c.md (task 133c).
