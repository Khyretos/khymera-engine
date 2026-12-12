---
id: editor/code-view-has-its-own-zoom
title: "Ctrl+plus in the code grew the whole editor"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G546]
tags: [editor, code]
kees: "I press control plus and the whole UI is scaled; I would like a code editor toolbar where you can just scale things in there."
what: "Zooming while reading code scaled every panel, menu and button."
why: "Ctrl+= / Ctrl+- were only the editor-wide text zoom."
how: "The Code view has its own text size (- 100% + at the right of its tab bar, kept in the settings, 50% to 300%); Ctrl+= / Ctrl+- / Ctrl+0 and Ctrl+wheel change it while the Code view is open."
purpose: "Code can be made bigger without the rest of the editor changing."
---
Proof: the Code view on _data.lua before (Ctrl+= grew every panel) and after (only the code grew, 130%), same base.
