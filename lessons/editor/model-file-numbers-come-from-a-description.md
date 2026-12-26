---
id: editor/model-file-numbers-come-from-a-description
title: "G696: the Inspector's Model file numbers come from a description"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G696]
tags: [editor, inspector, parts, models]
what: "The Inspector's Model file section (meshes, triangles, materials, bones, clips) was five hand-written rows that no other tool could read."
why: "The engine's objects were described in khy/EngineKinds.h one by one (G627); a model file's numbers never got a description."
how: "parts::modelFileKind() describes the five numbers (labels and tips as the rows had them) and modelFileValue(model, field) reads them from a ModelData (0 when it is not loaded). The Inspector makes the rows with describedProps, read only, \"Comes from the model file.\""
purpose: "Everything the editor shows is described once (docs/PARTS.md), so the docs, tests and other tools read the same numbers."
---
Proof: test EngineKinds.AModelFilesNumbersAreDescribedAndReadOnly; Inspector picture of a placed model's Model file section before and after on one build (same rows, same numbers).
