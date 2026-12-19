---
id: editor/zones-panel-rows-come-from-a-description
title: "G696: the Zones panel's rows come from the zone's description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, zones, parts, panels]
what: "The Zones panel wrote each row by hand (shape list, position, size, turn, radius, height, counts), with its own ranges, drag steps and the degrees/radians conversion typed inline."
why: "khy::ZoneDesc was never described in khy/EngineKinds.h, and the Things panel's field drawer was private to its file."
how: "parts::zoneKind() describes shape (box, sphere, capsule), position, size, turn (degrees), radius, height and who counts; zoneValue / setZoneValue read and write a ZoneDesc kept to the ranges, zoneUsesField says which rows a shape has. The Things panel's drawer is now shared (EditorFieldRow.h: drawDescribedField with its own name column, drawDescribedValue for a ui::prop row; label and drag step from the description); the Zones panel keeps its props table and draws every value with drawDescribedValue; a script's zone keeps its filter, so that row is greyed. tools/editor/gen_search_index.py reads the described labels and tips (DESCRIBED), so editor search still finds Turn, Size and Counts."
purpose: "Everything the editor edits is described once (docs/PARTS.md), and a new zone field shows in the panel without a hand-written row."
---
Proof: test EngineKinds.AZonesRowsAreDescribedAndFollowItsShape; Zones panel picture of a box, a sphere and a capsule zone before and after on one build (same rows, same values), and a drag of Turn and Size moving the zone's lines in the scene view as before.
