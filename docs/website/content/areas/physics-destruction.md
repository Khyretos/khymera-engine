---
title: Physics and destruction
description: Jolt rigid bodies, real fracture, materials that break their own way, cloth, ropes, liquids and soft bodies.
weight: 20
---
**What works in 0.1.0**

- Rigid bodies, vehicles and a character controller on Jolt Physics.
- Things really break: glass shatters, wood splinters, stone crumbles, metal dents and stays dented. A hard hit cuts where it lands, not along lines made in advance.
- Weight and supports: columns and frames hold up what is on them, and collapse when they can't.
- Ropes and chains, cloth and garments that settle on a body, jelly and soft bodies, liquids that carry heat, and solids that melt.
- Breakables, bodies and joints from Lua as well as C++.

<div class="gallery">

{{< shot src="media/alpha/220-autofire-49e3e11e1.webp" video="media/alpha/220-autofire-49e3e11e1.mp4" caption="The material range: concrete, wood, steel, glass and aluminium each break their own way." >}}

{{< shot src="media/alpha/G780-49e3e11e1-side-before-after-2-12s.webp" caption="A cardboard wall that folds and tears instead of vanishing." >}}

</div>

**Try it:** the destruction demo, the ropes demo, the cloth demo, the jiggle demo and the melt demo. Read more on [Things really break](/features/destruction/), [Liquids, melting and oceans](/features/simulation/) and in the manual's [breakables guide](/docs/BREAKABLES.html).

**Still rough**

- Clothes worn in layers can still poke through each other at the waist, and trousers are not finished.
- A broken splinter can now and then rest standing on its point.
- The engine's newer impact model (hollow parts, cracks sized by the hit) is planned for after the alpha.
