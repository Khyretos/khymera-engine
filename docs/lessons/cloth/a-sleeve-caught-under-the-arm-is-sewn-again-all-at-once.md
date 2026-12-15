---
id: cloth/a-sleeve-caught-under-the-arm-is-sewn-again-all-at-once
title: "A sleeve caught under a thin arm is sewn again with every seam at once"
area: cloth
kind: fix
status: queued
date: 2026-12-15
tasks: [G717]
tags: [garment, sewing, sleeve, ubc]
what: "Shoulders-first sewing (the default) left the UBC woman's sleeve seam open under her thin arm (107 mm); every seam at once closed it to 7.5 mm. The art tool retried by hand outside the engine."
why: "Top-down closes the shoulder first, so the sleeve's underside is pulled shut last, round an arm thin enough to slip between the panels."
how: "sewGarment: when a top-down sewing leaves a stitch wider than maxOpenGap, it sews the same flat panels again with every seam at once and keeps the tighter result (SewOptions::retryAllAtOnce, default on; sewnAllAtOnce reports which). widestStitch() measures it. Test Garment.AnOpenTopDownSewingIsSewnAgainAllAtOnce. [theory: not built]"
purpose: "A workaround a tool keeps outside the engine belongs in the engine, so every game gets it."
proof: [engine/src/Garment.cpp, tests/test_garment.cpp]
source: "art thread UBC outfit test 13 Dec"
related: []
---

## How to check it

Sew the UBC female's shirt: the sleeve seam under the arm is closed (under 20 mm) without the art tool's own retry.

## Lesson

When one order of closing seams fails, try the other and keep the better one: two sewings cost less than a broken garment.
