---
id: editor/components-row-wraps-when-narrow
title: "Inspector Components row wraps its buttons instead of cutting the last one off"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G779, G103]
tags: [editor, inspector, narrow, buttons]
what: "At 1920x1080 the Inspector's Components row cut 'Shape code (C++)' off at the right edge ('Shape o...')."
why: "Add component, Open source and Shape code sat on one row with plain sameLine, whatever the Inspector's width."
how: "EditorAddUi: Open source and Shape code (C++) use sameLineIfFits with their own button widths, so a narrow Inspector puts them on the next row."
purpose: "No Inspector button is cut off at any window size."
---
Found in the G103 run on 179adf965 (PC). Same family as the other sameLineIfFits fixes (G351, G754, G169).
