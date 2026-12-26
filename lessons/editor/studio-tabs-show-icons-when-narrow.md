---
id: editor/studio-tabs-show-icons-when-narrow
title: "G754: the Studio's tab row showed \"Cl\" between scroll arrows at 1280 x 720"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G754]
tags: [editor, layout, narrow, tabs]
what: "BUILD on 18d740028 at 1280x720: the Animation Studio's toolbar wrapped (G754), but its Clips/Holding/Object/Interactions tab row in the narrow player column showed one clipped label, \"Cl\", and the Clipping toggle sat past the edge."
why: "The tab labels were icon plus name at any width, and the Clipping toggle always went on the Bones toggle's line."
how: "EditorStudioUi: when the four names don't fit the column the tabs show their icons only (the name stays in each tooltip); the Clipping toggle uses sameLineIfFits."
purpose: "Every Studio tab can be told apart and clicked in a narrow window."
---
Proof: Studio at KHY_WINDOW=1280x720: four icon tabs, no scroll arrows; at 1920x1080 the names are back.
