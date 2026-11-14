---
id: libraries/list-every-reader-when-a-value-moves
title: When a value changes its home, list every reader and writer
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [fsr, shaders, port, pixel diff]
what: A half-ported FSR shader still compiled and ran; only a pixel-by-pixel comparison showed 18 white pixels.
why: A shader port that is almost right gives no error and no validation message.
how: List every pass that reads or writes the moved value, compare frames pixel by pixel against the old build, and make the shader generator refuse to build when a pass misses the binding.
source: job sheet TEST-102-fidelityfx.md
---

## Lesson (tested in the cloud)

A shader that is "almost ported" still compiles and still runs. AMD moved one number (how strongly a pixel must be filled in) out of the picture's alpha into its own image. I ported that in two of the three passes that use it. No error, no validation message, the frame looked right at a glance. Only a pixel-by-pixel comparison against the old build showed 18 pure white pixels around the character. The third pass was still reading the old alpha, which is now always 1. Two things came out of it: when a value changes its home, list every reader and writer first (AMD's HLSL diff had all three, I had to look), and turn the finding into a check that cannot be skipped: the shader generator now refuses to build when one of the three passes does not bind the mask. I broke it on purpose to see the build stop, and it did.

From the job sheet TEST-102-fidelityfx.md (task 102).
