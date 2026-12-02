---
id: performance/vrs-keeps-edges-at-full-rate
title: "Variable-rate shading keeps edges and colour ramps sharp"
area: performance
kind: fix
status: queued
date: 2026-12-02
tasks: [rule]
tags: [vrs, shading rate, adaptive, edge, silhouette, cloth, silk, blocks, sawtooth]
what: "Kontact's silk showed a sawtooth along its rim and blocky shading along its folds; with KHY_VRS=0 the edge was smooth, contact shadows off changed nothing. The adaptive rate used the mean brightness step over each 8 x 8 tile, so one rim across a flat tile kept the mean low and the tile shaded 2 x 2 or 4 x 4. Red silk on grey is nearly one brightness, so the step hardly counted."
why: "Coarse shading on an edge repeats one colour over 2 to 4 pixels across a line the eye follows, and reads as a jagged edge. A mean over a tile cannot see one line in it."
how: "shadingrate::tileShape (shading_rate.comp and its CPU reference): the tile in 2 x 2 blocks of perceivedColour (each channel squeezed as perceivedLuma squeezes brightness, so a colour edge at one brightness counts). An edge: its two halves edgeStep/2 apart (0.03), or two neighbouring blocks edgeStep apart (0.06): full rate. A ramp: per axis 2 (4) wide only while 2 (4) times its gradient (halves apart over half the tile) stays under blockStep (0.016). Texture goes back and forth, its halves and blocks stay close: it shades as coarse as the mean allows, as before. Round 1 took the strongest single step and round 2 capped ramps on it: the silk was clean (PC, n68) but Crazy Brawl's grass counted as edges, its field shaded 0.30 -> 0.59 -> 0.785."
purpose: "Every game with graphics.shadingRate adaptive or both: silhouettes, rims, folds and highlights stay sharp; the saving comes from the flat insides."
kees: "(jagged cloth edges, Kontact fabrics, 2026-12-02)"
source: "The edge test of Gears 5's tier 2 VRS: Jacques van Rhyn, Moving Gears to Tier 2 Variable Rate Shading, Microsoft DirectX developer blog, 2020. Stills from BUILD with KHY_VRS=0 and contact shadows off, 2026-12-02."
settings:
  - name: shadingrate::edgeStep()
    default: "0.06"
    range: perceived 0..1 per channel
    does: the tile's halves half this apart, or two of its 2 x 2 blocks this apart, keep it at full rate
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
colours from the stills, the rim anywhere across the tile),
ASoftRampIsNotShadedInBands, TextureIsNeitherAnEdgeNorARamp.

Simulated on stills (tools: the rules in Python over VRS-off pictures, one
shade per block, 8 x 8 tiles, strength 1), shaded share old / single-step
edge + ramp cap / shape:

| still | old | single steps | shape |
|---|---|---|---|
| Kontact silk | 0.070 | 0.186 | 0.115 |
| textured terrain | 0.125 | 0.632 | 0.237 |
| terrain close-up | 0.196 | 0.571 | 0.457 |

The silk's rim and fold look the same as with single steps in the simulated
crop. Rounds 1 and 2 confirmed on the PC (n68: rim clean, fold blocks nearly
gone). The shape rule is [theory] until the PC shows the silk still and the
Crazy Brawl field's share (KHY_VRS_STATS=1 logs it) and frame time.
