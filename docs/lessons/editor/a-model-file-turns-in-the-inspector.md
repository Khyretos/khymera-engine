---
id: editor/a-model-file-turns-in-the-inspector
title: "A model file's preview in the Inspector turns with the mouse"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G350]
tags: [editor, inspector, model, preview, thumbnail, turntable]
what: "Kees 6 Dec: a model file (a magnet .obj) showed a flat icon in the Inspector, and he expected a 3D preview he could turn with the mouse."
why: "A model you cannot turn hides its back and its sides; a failed picture that shows only an icon hides why."
how: "ThumbnailModule::turntable(path, options, yaw, pitch) keeps one model loaded and draws it in the thumbnail studio whenever the angle changes. The Inspector drags it round and tips it; a double-click shows the front. A file with no picture says why."
purpose: "Any model file can be looked at from every side without placing it."
---
Code: engine/src/modules/ThumbnailModule.cpp (turntable, dropTurn, prepass step 5), EditorFilesUi.cpp (fileInspector).
The turntable draws into its own 512 px target (m_turnGpu), apart from the 128 px atlas of small thumbnails.
