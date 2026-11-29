---
id: lighting/posterise-after-smoothing
title: Smooth a texture before its brightness is cut into steps
area: lighting
kind: technique
status: open
date: 2026-11-29
tasks: [224]
tags: [toon, cel, posterise, kuwahara, texture style]
what: Steps laid on a grainy area whose brightness sits near a step's edge turn its grain into flecks.
why: The step edge amplifies small brightness changes (a soft step of width w multiplies noise by about 1/w).
how: kke::stylizeImage smooths first (Kuwahara, radius = soften x size / 64), then steps; keep soften high enough for the picture's size.
source: tests/test_texture_style.cpp
---

In the first test a 256 px dirt picture (luma 0.354, a step edge at 0.375) kept its grain spread at 18 after
styling: the 2 px smooth took it to 7.6, then the step edge blew it back up. A 1K picture at soften 0.5 smooths with
8 px and is fine. Tune soften up, not the step softness, when a styled texture looks speckled.
