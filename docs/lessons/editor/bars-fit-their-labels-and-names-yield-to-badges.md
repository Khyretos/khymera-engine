---
id: editor/bars-fit-their-labels-and-names-yield-to-badges
title: "Bars fit their labels, names yield to badges, an empty tab says what it needs"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G829, G830, G831, G794]
tags: [editor, performance, clip viewer, studio, narrow]
what: "Performance > Modules cut '0.20 / 426.00 ms' to '.20 / 426.00 ms'; a narrow Clip Viewer drew the link icon and count over clip names; the Studio Holding tab was blank with no character; the narrow clip list showed 6 names, not 9."
why: "Progress bars were a fixed 120 px. Clip names were drawn before their badges at full length. Hold in hand returned early without a skeleton. The 9-row room counted the filter box, two headings and Look again."
how: "StatsModule bars as wide as the widest label of their list. Clip names are cut with '...' to the room left of the badges. Holding shows a hint with no character (Items still show). The list's room is 9 names plus 3.5 lines; a loaded clip's timeline keeps 6 lines."
purpose: "Text that can grow gets its room measured, and a panel with nothing to show says why."
---
Windows 1b71ea8cb checks (proof-progress windows c 9f0c6592f).
