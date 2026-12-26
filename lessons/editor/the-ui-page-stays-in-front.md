---
id: editor/the-ui-page-stays-in-front
title: "The UI tab's page stays in front of the panels docked in the middle"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G289]
tags: [editor, ui-tab, docking, z-order]
what: "A cloud picture of the UI tab showed the Problems panel (docked in the middle, it comes forward on a warning) drawn over the UI page, see-through, with the page's layers and frame under it."
why: "The UI tab's three windows had NoBringToFrontOnFocus, so any docked window in the middle stayed above them."
how: "The windows no longer carry that flag, as the Code and Graph pages already did: the page is in front while the UI view shows."
purpose: "The UI view shows the UI, never a panel half over it."
---
Code: engine/src/modules/EditorUiTab.cpp (colFlags). Pictures: editor-ui-tab-1206.png (before), editor-ui-tab-fixed-1206.png (after).
