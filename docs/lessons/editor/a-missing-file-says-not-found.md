---
id: editor/a-missing-file-says-not-found
title: "A missing sky picture says not found and its path, not unknown reason"
area: editor
kind: fix
status: queued
date: 2026-12-15
tasks: [G709]
tags: [problems, sky, errors, files]
what: "Row 158 audit: the Problems panel said \"can't read sky image ... (unknown reason)\" when the file was simply missing."
why: "SkyImage::load asked stb for its failure reason, but a file that could not be read never reached stb, so it had none."
how: "SkyImage::load reads the bytes itself: missing says \"sky image not found: '<path>'\", an empty file says so, a file that would not open gives the reader's reason, and stb's reason only comes when it could not decode the bytes. Test Sky.AMissingSkyImageSaysNotFoundAndItsPath. [theory: not built]"
purpose: "An error names what is wrong in words the author can act on, and where."
proof: [engine/src/Sky.cpp, tests/test_sky.cpp]
source: "row 158 audit partial on 2267162eb/b10a04365, fault 7"
related: []
---

## How to check it

Point a mood's sky picture at a file that does not exist: Problems says "sky image not found:" and the path.

## Lesson

Ask a library for its reason only when the library was the one that failed.
