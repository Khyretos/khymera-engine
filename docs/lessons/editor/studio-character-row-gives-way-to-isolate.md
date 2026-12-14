---
id: editor/studio-character-row-gives-way-to-isolate
title: "G351: the Studio's Isolate button was cut at the column edge in a 1200 px window"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G351]
tags: [editor, layout, narrow]
what: "BUILD on 15ad44dee, 1200 px window: with the library stacked above, the Studio's first row (character list + Isolate) still ran past the column; Isolate was cut. Tabs showed 'Hold...' and Interactions behind scroll arrows (fixed by the G754 icon tabs patch, merged after this)."
why: "The character list was always 13 em wide and Isolate always went on its line."
how: "EditorStudioUi: the list shrinks to the room left by Isolate (8 to 13 em); Isolate uses sameLineIfFits and wraps below it when even 8 em doesn't leave room."
purpose: "Every Studio control is whole and clickable in a narrow window."
---
Proof: Studio at KHY_WINDOW=1200x1000: Isolate whole on the first row, four icon tabs with no scroll arrows.
