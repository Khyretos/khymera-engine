---
id: libraries/compare-the-output-not-screenshots
title: For text-in, positions-out libraries compare the output
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [harfbuzz, spirv-cross, text shaping, shaders, diff]
what: HarfBuzz and SPIRV-Cross updates were checked by comparing what they produce for every input.
why: Screenshots catch a black screen, not a small change in one script or one shader of 167.
how: "Feed every font and script (or every engine shader) through old and new versions and diff the results: 334 shader files, zero differences, two minutes, no GPU."
source: job sheet TEST-102-harfbuzz.md
---

## Lesson (tested in the cloud)

Same idea as the shader translator one step earlier, and it paid off again: HarfBuzz is "text in, glyph positions out", so I compared the positions, not screenshots. What made it worth more than a test of our own code: the engine's tests check two words (one Hindi, one Thai). The comparison covers 15 scripts and all 25 fonts in two minutes, and it would have caught a change in any one of them. Building both versions of the library side by side took one command each, because it is a single file to compile. A check you can run before the real build even starts is the cheapest check there is.

From the job sheet TEST-102-harfbuzz.md (task 102).
