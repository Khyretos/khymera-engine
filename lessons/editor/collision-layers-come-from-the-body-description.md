---
id: editor/collision-layers-come-from-the-body-description
title: "G696: the Inspector's collision layer rows come from the body's description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, inspector, parts, physics, layers]
what: "The Inspector wrote a physics body's Layer list and its Collides with line by hand, so the API index, the docs and any other tool reading the body's description never saw them."
why: "bodyKind (khy/EngineKinds.h) described only how a body moves and its surface; the layers were added to the Inspector later as hand-made rows."
how: "bodyKind now has layer (Int 0..31) and collidesWith (String, read only). bodyValue reads them (the game's layer names name the list), setBodySurfaceValue puts a body on one layer, bodyLayerChoice turns the layer field into the game's names for the list. The Inspector makes both rows with fieldProp / describedProps like the friction and bounce rows."
purpose: "Everything the editor edits is described once (docs/PARTS.md): a new tool, a test or the docs get the layers from the description."
---
Proof: test EngineKinds.ABodysCollisionLayersAreDescribedAndItsLayerCanBeChanged; Inspector picture of a physics body (Layer list with the game's names, Collides with line) before and after on one build.
