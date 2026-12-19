---
id: editor/the-plans-button-is-named-and-a-house-menu-leads-to-it
title: "The plans button says Plans / colliders, and a house's tree menu leads to it"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G923]
tags: [editor, toolbar, scene-tree, usability]
what: "The blueprint layout was the tester's best view for houses, but it was an unlabelled toolbar icon, and nothing in a house's Scene tree menu pointed to it."
why: "LIST row G923 rest; tester usability log 19 Dec row 47."
how: "The toolbar button shows the text Plans / colliders (sameLineIfFits). The Scene tree menu of a model or breakable has See inside (cut away) and See inside on the plans, as the view's menu has."
purpose: "A view that helps can be found by someone who never read the docs."
proof: [engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorShellUi.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Plans / colliders label, See inside in the tree (G923)".
