---
id: editor/collider-parts-asset-view-and-two-word-filters
title: "Collider parts pick first, View asset shows the clicked model, filters take words"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G922]
tags: [editor, colliders, picking, assets, filter]
what: "While a bush's colliders were edited, a part moved 2.5 m aside lost a click to the next bush standing there. With colliders off, a double-click on the bush opened the Asset studio on the road tile last clicked in the Assets panel. Two-word asset filters (\"road 01\") found nothing."
why: "Shadow-desktop proof of G922 on f6489df32, 20 Dec (SEEN)."
how: "The click went through pickAt first, which takes the nearest model's box; the edited model's parts were only asked on a double-click of that same model. While colliders are shown and a part of the picked model is being edited, the click now asks colliderPartAt (the ray against each Body shape in its own space, split out of editColliders) first and keeps the pick on that model. View asset only opened the Assets view, whose studio shows m_assetPickedPath, the browser's last click: viewAssetOf(instance) sets that pick to the model's own file (and its catalog row) for the double-click, right-click > View asset and the tree row's double-click. matchesEveryWord (EditorEdits) splits the filter at spaces and wants every word somewhere in name, pack and kind."
purpose: "A click lands on what is under the mouse in the mode the person is in, and every view opened from a thing shows that thing."
proof: [engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorInteractUi.cpp, engine/src/modules/EditorBuilderUi.cpp, engine/src/modules/EditorShellUi.cpp, engine/src/EditorEdits.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

EditorEdits.AFilterFindsEveryWordInAnyOrder passes. In the editor (scratch copy): colliders shown, Edit colliders on a bush, + Box, move the new part onto the next bush, click it: the new part stays picked with its handles. Colliders off, click a road tile in Assets, then double-click a bush in the view: the Asset studio shows the bush. Filter "road 01": SM_Env_Road_01 is listed. Not run here.

## The lesson

A view opened "on" something must be told which thing; a panel that keeps its own last pick shows that instead.
