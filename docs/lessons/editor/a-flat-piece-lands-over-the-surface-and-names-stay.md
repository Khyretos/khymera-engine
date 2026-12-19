---
id: editor/a-flat-piece-lands-over-the-surface-and-names-stay
title: "A placed tile lands 2 cm over the surface; body numbers stay; plans pick breakables"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, placing, bodies, blueprint, usability]
what: "A road tile placed on the road's box sat in its top face and vanished (z-fight); deleting a body renumbered the others (numbers came from counting the bodies still in the world); a click on a breakable's piece in the Blueprint plans picked nothing (pieces have no row of their own)."
why: "Tester usability log 19 Dec rows 14, 39, 48 (editor-usability-1219.md)."
how: "placeAsset lifts a flat piece (under 15 cm high, over 30 cm wide) 2 cm and says where it went; buildOutline gives each body a number once (m_bodyNumber); the plan pick maps a piece's body to its breakable's row (bodyBreakable, breakableObject)."
purpose: "What you place shows, what you delete leaves the rest as they were named, and what you see you can click."
proof: [engine/src/modules/EditorBuilderUi.cpp, engine/src/modules/EditorModule.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Click fails batch 2".
