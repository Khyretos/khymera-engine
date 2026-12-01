---
id: cloth/satin-ties-are-too-fine-to-draw
title: "Satin's ties are too fine to draw: silk showed a grid of bright dots"
area: cloth
kind: fix
status: open
date: 2026-12-01
tasks: [G246]
tags: [cloth, shader, silk, satin, weave, aliasing]
what: "Silk over the cloth demo's tub showed a grid of white dots wherever the sheet caught the light, in both cloth modes (wrap and real faces)."
why: "cloth.frag drew satin's weave cell by cell: at silk's 140 threads a metre each cell is 7 mm, and one cell in five is a weft tie whose thread gloss turns the other way, so each tie lit up as its own dot. The weave also faded out only at 0.75 threads a pixel, past the Nyquist limit of 0.5."
how: "Satin and silk (weave 2) draw no ties: the floats lie side by side with their gloss along them, the way satin looks. Every weave now fades to its average by half a thread a pixel (smoothstep 0.2..0.5 of the footprint) instead of 0.35..0.75: frequency clamping (Ebert et al., Texturing and Modeling, ch. 2)."
purpose: "Glossy fabrics stay smooth and glossy at any distance; woven ones keep their pattern only where it can be drawn."
proof: [engine/shaders/cloth.frag]
source: "RIL film ril-cloth-tub-before-after (2026-12-01), coordinator report"
related: []
---

Seen: the tub at 1.6 m (KHY_CLOTH_VIEW=0,0.4,2.2,1.6,-0.5,0, Fabrics scene) before and after, 1280x720 software-drawn: the dots are gone. Left: the sheet's front fold shows its triangles (smooth normals across a sharp fold), a separate thing. [theory] until a PC look.
