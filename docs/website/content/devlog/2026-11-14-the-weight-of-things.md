---
title: "12-14 November: the weight of things"
date: 2026-11-14
description: "Walls that break where they are hit, a jackhammer street at 60 fps, cloth, water and mist."
---
![A wrecking ball: the old fracture and the new one](/media/devlog/crane-compare.jpg)

- **Real fracture.** A hard hit cuts a wall where it lands, instead of along lines decided beforehand.
- **A jackhammer street** full of loose stones that settles instead of jittering.

![The jackhammer street, before and after](/media/devlog/street-before-after.jpg)

- **Faster physics:** cloth, water and debris work spread over the processor and the GPU.
- **Ground mist** that reacts to whoever walks through it, and a town that lights itself at night.

![Walking through reacting ground mist](/media/devlog/ground-mist-walk.jpg)

- **[proven]** The jackhammer street held 60 fps on the development PC; older hardware will do less.
- **[proven]** 2,693 automated tests passed on 13 November.
- **[theory]** The cloth was better but not finished: some clipping and bubbling remained.

**Credits:** Müller, Chentanez and Kim, "Real Time Dynamic Fracture with Volumetric Approximate Convex
Decompositions" (SIGGRAPH 2013), written anew.
