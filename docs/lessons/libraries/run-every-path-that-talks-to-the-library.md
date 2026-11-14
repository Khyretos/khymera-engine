---
id: libraries/run-every-path-that-talks-to-the-library
title: After a UI library update run every code path that talks to it
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [imgui, editor, screenshots, font texture]
what: ImGui 1.93 passed compile and unit tests but drew black boxes on a hand-made draw path and had a helper that called itself.
why: A library update can pass every test and still be broken on screen.
how: "Run each code path that talks to the library: the screenshot script covers ten panels, the readout alone and both renderers."
source: job sheet TEST-102-imgui.md
---

## Lesson (tested here)

A library update can pass every compile and every unit test and still be broken on screen. Here two things only showed when the program ran: a helper that called itself, and a draw path that skipped a new duty (ImGui 1.92 backends upload the font texture from a list in the draw data; a hand-made draw data without that list draws black boxes). The fix for the class of problem is the same both times: after a library update, run each code path that talks to the library, not just the main one. The screenshot script is that list for ImGui: ten panels, the readout alone, both renderers.

From the job sheet TEST-102-imgui.md (task 102).
