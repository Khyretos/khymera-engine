---
id: performance/vrs-keeps-edges-at-full-rate
title: "Variable-rate shading keeps edges and colour ramps sharp"
area: performance
kind: fix
status: queued
date: 2026-12-02
tasks: [rule]
tags: [vrs, shading rate, adaptive, edge, silhouette, cloth, silk, blocks, sawtooth]
what: "Kontact's silk on the fabric table showed a sawtooth along its rim and blocky shading along its folds. With KHY_VRS=0 the edge was smooth; contact shadows off changed nothing. The adaptive rate took the mean brightness step over each 8 x 8 tile: one rim across an otherwise flat tile kept the mean low, so the tile shaded 2 x 2 or 4 x 4. Red silk on the grey floor is nearly one brightness (linear luma 0.135 against 0.127), so even the step itself hardly counted."
why: "Coarse shading on an edge repeats one colour over 2 to 4 pixels across a line the eye follows, and reads as a jagged edge. A mean over a tile cannot see one line in it."
how: "Round 1, edges: shading_rate.comp (and the reference shadingrate::adaptiveRate with maxStep): besides the mean, the strongest single step touching the tile (inside it and across its one-pixel border, so a line on the tile's border keeps both sides sharp), in any colour channel (perceivedColour: each channel squeezed as perceivedLuma squeezes brightness). A step of edgeStep() (0.06) or more keeps the tile at full rate whatever the strength. Round 2, ramps (the PC still after round 1: the rim clean, 8 px patches left on the fold going from white to red): a block 2 or 4 wide shows 2 or 4 times its neighbours' step as a band, so per axis a tile shades 2 (4) wide only while 2 (4) times its strongest colour step stays under blockStep() (0.016). Skies and flat walls still shade 4 x 4."
purpose: "Every game with graphics.shadingRate adaptive or both: silhouettes, rims, folds and highlights stay sharp; the saving comes from the flat insides."
kees: "(jagged cloth edges, Kontact fabrics, 2026-12-02)"
source: "The edge test of Gears 5's tier 2 VRS: Jacques van Rhyn, Moving Gears to Tier 2 Variable Rate Shading, Microsoft DirectX developer blog, 2020. Stills from BUILD with KHY_VRS=0 and contact shadows off, 2026-12-02."
settings:
  - name: shadingrate::edgeStep()
    default: "0.06"
    range: perceived 0..1 per channel
    does: a single neighbour step this big keeps the tile at full rate
  - name: shadingrate::blockStep()
    default: "0.016"
    range: perceived 0..1 per channel
    does: an axis shades 2 (4) wide only while 2 (4) times its strongest step stays under this
related: [performance/vrs-leaves-blended-and-see-through-draws-alone, performance/variable-rate-shading]
---

## Lesson

A coarse-shading decision per tile must look at the tile's strongest edge,
not only its average, and at colour, not only brightness: a silhouette is
often a colour change at one brightness.

## Proof

tests/test_shading_rate.cpp AnEdgeKeepsItsTileAtFullRate (the silk and floor
colours from the stills: mean step under a quarter of the threshold, colour
step over three times edgeStep, full rate at strength 0.5 and 1) and
ASoftRampIsNotShadedInBands (white to red over 30 pixels: 2 wide at most
across it, 4 along it; over 10 pixels full across; a sky still 4 x 4).
Round 1 confirmed on the PC (BUILD, 2026-12-02: the rim a clean line). Round 2 [theory]
until the PC shows the fold without patches, and the
shaded share on a flat scene stays near what it was.
