---
id: libraries/test-the-translation
title: For a translator library, test the translation
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [spirv-cross, opengl, shaders]
what: SPIRV-Cross took 21 months and 7000 changed lines.
why: Running the game catches a black screen, not one changed shader.
how: Translate every shader with old and new versions and diff the text.
source: job sheet TEST-102-vulkan.md
---

## Lesson (tested in the cloud)

For a translator, test the translation, not the program. SPIRV-Cross turns our shaders into OpenGL text. 21 months of changes went into it, 7000 changed lines. Running the game on OpenGL and looking would catch a black screen, but not a small change in one shader out of 167. So I wrote a 40-line program that feeds every engine shader through the old and the new version with our settings and writes the text out, then compared the two folders. Result: 334 files, zero differences. That is a stronger statement than any screenshot, it took two minutes to run, and it needs no GPU. When a library's whole job is "text in, text out", compare the text.

From the job sheet TEST-102-vulkan.md (task 102).
