---
id: editor/editor-read-every-project-file-each-frame
title: "The editor read every project.json several times a frame to find its own project"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [rule]
tags: [editor, performance, allocations, projects, scene-tree]
what: "Editor.renderUi made 7651 allocations (2.1 MB) a frame in voxel_demo on the PC, 7831 (2.7 MB) in the cloud: more than every other module together."
why: "currentProjectFolder() without KHY_PROJECT_DIR lists every project (reads and parses each project.json) and source control asks for it every frame. The rest: the scene tree built anew every frame, the Files list copied every row and ran filesystem::relative per row, and the mesh rows were copied twice."
how: "currentProjectFolder keeps its answer (made again if KHY_REPO or the programs folder change), gameFolder keeps its answer, the scene tree is built again only when its rows change, the Files list uses the folder's own rows, and the mesh rows are written over in place. Now 229 a frame (30 KB)."
purpose: "Anything the editor calls every frame must not touch the disk or parse files: keep the answer and work it out again only when what it depends on changes."
---
Measured with an LD_PRELOAD malloc stack sampler (every 7th malloc, addr2line -i on the RelWithDebInfo binary)
and the KHY_PROFILE capture's per-module allocation table, voxel_demo in the editor, frames 300 to 420.
