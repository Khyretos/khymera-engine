---
id: editor/inspector-rows-from-the-description
title: "Light and model Inspector rows were written twice by hand instead of described once"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [99]
tags: [editor, inspector, parts]
what: "The Inspector's Light rows (position, colour, strength, range, shadows) and a model's Placement/Transform rows were hand-written, each twice (placed by a script, made by C++), with the tips, ranges and steps copied between them."
why: "Parts (task 99) described game kinds once, but the engine's own objects had no description, so the Inspector could not be made from one."
how: "khy/EngineKinds.h describes the light and the placed model as parts::KindDesc (FieldDesc gained label, group, step). editor::fieldProp makes a Prop from a field; EditorInspector's describedProps builds the rows by field name; setLightValue writes a Light by name, kept to the field's range."
purpose: "One description per object gives the Inspector, its ranges and its tips; a new field is one line, not two hand-written rows."
---
Proof: tests EngineKinds.EveryLightFieldReadsAndWritesTheRealLight and EngineKinds.AnInspectorRowIsMadeFromAFieldDescription, and before/after Inspector shots of a light and a model on the same build (same rows, now with reset arrows from the defaults).
