---
id: editor/a-double-click-opens-the-collider-editor-when-colliders-show
title: "A double-click opens the collider editor when colliders show; the menu names it"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G922]
tags: [editor, physics, colliders, discoverability]
what: "The Physics section could make a model solid and edit its parts, but nothing in the scene view led there: a double-click on a model always opened the Assets view, and the right-click menu had no collider entry. Kees: \"These should be easy to do... I just have no indication of how to do that.\""
why: "Kees 19 Dec 16:24 NL: click, Inspector, make physical, and a double-click collider editor."
how: "EditorModule::editColliders picks the collider part under the click (its box hit in the part's own space), opens the Inspector and reveals Physics; a model with none says how to make it solid. Double-click calls it while colliders are shown (else the Assets view, as before); right-click > Edit colliders always does."
purpose: "From the scene view, one obvious step reaches a model's colliders and their handles."
proof: [engine/src/modules/EditorInteractUi.cpp, engine/src/modules/EditorViewport.cpp]
source: "EDITOR, Kees 19 Dec"
---

## How to check it

proof-recipe.md "Edit colliders" (item 12).
