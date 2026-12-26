---
id: editor/prefab-part-rows-come-from-a-description
title: "G696: a prefab part's rows come from a description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, prefabs, parts, inspector]
what: "The Inspector's Prefab section wrote the picked part's rows by hand per kind (place, turn, a light's colour/intensity/range/shadows, the asset, scale or volume, name), with one shared asset box whose label and tip changed by kind."
why: "khy::prefab::Part was never described in khy/EngineKinds.h."
how: "parts::prefabPartKind() describes place, turn, colour, intensity, range, shadows, effect / sound / model / prefab (one field each for the part's asset, so each has its own label and tip), scale, volume and name; prefabPartValue / setPrefabPartValue read and write a Part kept to the ranges; prefabPartUsesField says which rows each kind has. The Inspector loops over the description: numbers, colour and switch with drawDescribedValue, the asset and name as Enter-applies text (a model loads once, not per letter; a name stays unique), the prefab part as a list of the library's other prefabs. A place or turn only moves the part; anything else makes the copies again, as before."
purpose: "Everything the editor edits is described once (docs/PARTS.md); G696's list is done."
---
Proof: test EngineKinds.APrefabPartsRowsAreDescribedAndFollowItsKind; Inspector picture of a torch prefab copy with its light, origin and sound parts picked in turn, before and after on one build; dragging the light's Range and typing a new Name with Enter work as before (one undo step each).
