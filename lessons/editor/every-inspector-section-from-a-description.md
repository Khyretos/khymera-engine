---
id: editor/every-inspector-section-from-a-description
title: "Camera, mood, body, probe, portal and material rows were hand-written"
area: editor
kind: fix
status: queued
date: 2026-12-13
tasks: [G627, 99]
tags: [editor, inspector, parts]
what: "After the light and model, the Inspector's Camera, Look (mood), Physics body, Probes, Portal and Made of sections still had a hand-written row per value: about 50 rows with their tips, ranges and steps typed into the drawing code."
why: "Only the light and the placed model had a parts::KindDesc; the other engine objects had none to build rows from."
how: "khy/EngineKinds.h describes them (cameraKind, moodKind, bodyKind, probeGridKind, portalKind, materialKind) with read/write by field name through a small Binding table. EditorInspector builds each section with describedProps; read-only rows say why, mood rows reset to the mood file's values."
purpose: "One description per engine object gives the Inspector rows, ranges and tips; a new value is one line in EngineKinds.cpp."
---
Proof: tests EngineKinds.TheCameraMoodPortalAndMaterialAreReadAndWrittenByTheirDescriptions and
EngineKinds.ABodysStateIsReadOnlyAndItsSurfaceCanBeChanged, and before/after Inspector shots of each section on the
same build.

Trap: a material's rows now keep to the range its materials file allows (MaterialLibrary's parser), not the narrower
drag range the hand-written rows had, so a value typed in can always be saved.
