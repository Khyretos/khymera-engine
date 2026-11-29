---
id: editor/lod-panel-shows-levels-live
title: LOD panel - the levels of detail live, with each copy's level written over it
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [125, 158]
tags: [editor, lod, levels of detail, impostors, bias, cross-fade, performance]
what: The automatic levels of detail could only be tuned in the settings file and checked with KHY_LOD_DUMP, so nobody could see which copy dropped to which level or what a bias change did.
why: "Kees: every effect tunable, every setting visible in the editor; performance is key, so what LOD saves must be plain to see."
how: "EditorLodUi.cpp reads only ModelModule's public LOD calls: setAutoLod, setLodBias, setLodFade, setImpostors (live switches), lodInstancesLastFrame, lodTrianglesSavedLastFrame, lodFadingNow, impostorsLastFrame (last frame), lodOf per instance (a histogram twice a second, and a label over each copy below full detail in the scene view, at most 1500). Palette Drop Detail Sooner sets bias 0.25 and turns the labels on."
purpose: See and tune what levels of detail do to a scene while it runs, without touching the LOD code.
settings:
  - name: bias
    default: 1.0
    range: "0.25 .. 4 (graphics.lodBias)"
    does: above 1 keeps detail further away, below 1 drops it sooner
  - name: cross-fade
    default: 0.25 s
    range: "0 .. 1 s (graphics.lodFade)"
    does: how long a copy is drawn at both levels when it switches
  - name: labels
    default: 1500
    range: "EditorLodUi.cpp kMostLabels"
    does: most level labels written in the scene view at once
proof: [showcase/editor/task158-lod/]
---

## What happened

Levels of detail were on by default and worked, but the editor showed
nothing about them: which copies were simpler, how many triangles that
saved, or what moving the bias did.

## The fix

`engine/src/modules/EditorLodUi.cpp` (the panel and its scene-view labels),
View > Levels of Detail, a button on a picked model, palette **Levels of
Detail: Drop Detail Sooner**. Only public `ModelModule` calls: the LOD and
simplify code was not changed (another round was changing it at the same
time).

## How to check it

`EditorLod.LevelNamesSayFullLevelOrCard` and
`EditorLod.HistogramCountsEveryCopyOnceClampedToTheCard`. By hand:
`./khy demo dungeon_demo` with the editor, palette "Drop Detail Sooner":
far walls get green L1 / lime L2 labels and the bars fill; Defaults puts the
bias back.

## Lesson

A tuning panel for an engine system can be built on its public counters
alone. Keep the counts off the per-frame path (twice a second) and cap
per-object labels, so the panel never costs what it measures.
