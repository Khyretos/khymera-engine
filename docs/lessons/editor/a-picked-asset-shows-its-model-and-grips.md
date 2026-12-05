---
id: editor/a-picked-asset-shows-its-model-and-grips
title: "A picked asset shows its model and grips in the Asset panel"
area: editor
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assets, asset panel, grip, grab point, interactions, prop]
what: "Kees, 4 Dec (E10): selecting a prop in the asset viewer should show its 3D model with the grip settings editable right there, not only in Inspector > Interactions."
why: "A click in the asset list only marked the row for Place; the Asset panel (forward, up, grips, use) worked only on a model already picked in the scene."
how: "In the Assets view a click on a model that is in the scene picks that copy: the Asset panel shows it with its axes and grips at once. A model not in the scene shows its picture and Put one in the scene to set it up (placed in the middle of the view and picked; Ctrl+Z takes it away, the settings stay with the model)."
---
Holding an item: player.hold(model) puts it in the player's hands at its first grab point; for any other character (the
inspector with a clipboard) slots.attach(character, "hand_r", item) after a slot is added on its hand (slots.add).
