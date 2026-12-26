---
id: world/every-demo-figure-stands-on-ground
title: "Every figure in a demo stands on a ground, never in the open sky"
area: world
kind: fix
status: queued
date: 2026-12-06
tasks: [G264, G253]
tags: [demo, ground, floor, retarget, sky, animation]
what: "Kees's demo review asked for the retarget proof to get a ground plane. Its rows of retargeted figures stood at the world's middle with nothing under them; once the animation tools moved in beside them, only that patch had a floor."
why: "Each module drew its own floor round itself. The retarget rows had none, so they walked on air against the sky."
how: "AnimDemoModule's floor now reaches from the world's middle to its own patch (the box covering both), so the rows and the animation tools share one ground."
purpose: "A demo shows a world people recognise: feet on a floor, the sky above, never figures in a void."
---
Not yet seen on the PC; needs a shot of retarget_proof from its start view showing the rows on the floor.
