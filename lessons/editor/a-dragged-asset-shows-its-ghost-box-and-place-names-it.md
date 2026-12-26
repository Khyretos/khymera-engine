---
id: editor/a-dragged-asset-shows-its-ghost-box-and-place-names-it
title: "A dragged asset shows its ghost box, and Place names the picked model"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G921]
tags: [editor, assets, placing, usability]
what: "Dragging a sign's thumbnail dropped a 37 m dirt ramp, and Place put down the sign picked before instead of the road tile just clicked: nothing showed which asset, or how big, until it had landed."
why: "LIST tier-1 row G921; tester usability log 19 Dec rows 21 and 28."
how: "builderOverlay measures the dragged asset once (a copy spawned and removed at once, its instanceBounds) and draws its box with the bottom on the landing spot, plus its size in metres. The Place button reads Place <model name> with a ###placePicked id."
purpose: "You see what you are about to put down, and its size, before it lands."
proof: [engine/src/modules/EditorBuilderUi.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Ghost box while dragging an asset (G921)".
