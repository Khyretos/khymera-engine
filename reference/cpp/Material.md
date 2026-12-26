# khy/Material.h

Credit: see pbr_common.glsl.

- `struct Material`: Density in particular ties directly into the original ask this was built for: wood, iron, and rubber should behave differently under identical impacts because their density/stiffness/toughness genuinely differ, not because a game script hand-picks different behavior per object. Reasonable real-world-ish starting values given as defaults; treat them as a starting point to tune, not a physically exact model.
