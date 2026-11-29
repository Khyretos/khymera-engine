# Physics

Every box and ball a script makes is a rigid body in Jolt: it has mass,
it falls, it bounces, it pushes other things. The settings on
`physics.box` and `physics.sphere` decide how, and the same world is
there from C++ as `khy::RigidWorld`.

## Bounce and friction, side by side

Front row: balls from no bounce (`bounce = 0`) to very bouncy (0.9). Back
row: boxes given the same shove, from icy (`friction = 0.02`) to grippy
(0.82), sliding different distances. **R** drops them again.

![Balls bouncing and boxes sliding](media/bounce.jpg)

```lua title="bounce.lua"
--8<-- "docs/cookbook/recipes/bounce.lua"
```

[Download bounce.lua](recipes/bounce.lua){ .md-button }

| Setting | Means | Default |
|---|---|---|
| `density` | kg per cubic metre: how heavy for its size (water is 1000, wood ~500, steel ~8000) | 500 |
| `bounce` | 0 = lands dead, 1 = bounces back as high as it fell | 0.1 |
| `friction` | 0 = ice, 1 = rubber; the lower of the two touching surfaces wins | 0.6 |
| `static` | never moves: floors, walls, platforms | false |
| `velocity` | starting velocity, m/s | 0 |
| `material` | a sound material, for impact sounds ([Sound](audio.md)) | none |

## Invisible walls and glass

Six balls bounce around a pen they can never leave: its four walls and
lid are there for physics but not drawn (`visible = false`). Beside it, a
clear glass box and a milky glass ball (`glass = true`, `cloudy`). **H**
shows the invisible walls, faintly, the way you'd check them while
building a level.

![Balls in an invisible pen, a glass box and a glass ball](media/walls.jpg)

```lua title="walls.lua"
--8<-- "docs/cookbook/recipes/walls.lua"
```

[Download walls.lua](recipes/walls.lua){ .md-button }

| Setting | Means | Default |
|---|---|---|
| `visible` | false: it collides but isn't drawn and casts no shadow (walls that keep a ball on its court, a stair ramp) | true |
| `glass` | true: see-through, what's behind is tinted by `color` | false |
| `cloudy` | glass only: 0 = clear, 1 = milky | 0 |

In multiplayer the look travels with the body, so every player sees the
same glass and nobody sees the walls. `physics.showHidden(true)` only
shows them on your own screen.

## Bullets through a container

`bullet.fire` flies a shot through everything in its way at once and says what happened at each wall: what it
is made of, how fast it came in and went out. A container of 2 mm steel lets a pistol round through both walls,
slower each time; a slanted shot loses more (more steel in the way), a rifle round hardly notices, an airsoft BB
stops in the first wall and nothing gets through concrete. Say what a body is made of with `bullet.made(body, id)`;
how each material takes bullets is in the shared table ([Materials](../MATERIALS.md): `bullet_limit`,
`bullet_resistance`, `ricochet`), so a game makes armour with one line:
`materials.define { armour = { like = "steel", bullet_limit = 50000 } }`.

![Shots through a steel container, a cardboard box and a concrete block](media/bullets.jpg)

```lua title="bullets.lua"
--8<-- "docs/cookbook/recipes/bullets.lua"
```

[Download bullets.lua](recipes/bullets.lua){ .md-button }

## Things that really break

With FEMFX (the `everything` preset, [Install and build](../BUILDING.md)),
`breakable.box` makes objects that bend, crack and shatter for real, into
pieces that are bodies of their own. **F** throws an iron ball at what
you're looking at.

```lua title="glass.lua"
--8<-- "docs/cookbook/recipes/glass.lua"
```

[Download glass.lua](recipes/glass.lua){ .md-button }

Materials (`glass`, `stone`, `wood`, `ice`, `iron`) set how much force it
takes and how it comes apart; `pattern` overrides the pattern
(`shards`, `voronoi`, `splinters`, `radial`). [Tutorial 2](../tutorials/02-break-things.md)
builds a whole shooting gallery of them; [Physics bridge](../PHYSICS_BRIDGE.md)
explains how the pieces hand over to Jolt.

## Buildings that carry their weight

`breakable.structure` builds something out of boxes (columns, slabs, a
steel frame) that holds itself up: blow out a column and the slab over it
comes down; blow a hole in a framed wall and the stone next to the steel
stays stuck to it. **B**, **N** and **M** in the recipe. Works without
FEMFX.

```lua title="collapse.lua"
--8<-- "docs/cookbook/recipes/collapse.lua"
```

[Download collapse.lua](recipes/collapse.lua){ .md-button }

`material` is `stone`, `concrete`, `brick`, `wood`, `steel` or `glass`;
`chunk` is the piece size (leave it out for a part that stays whole, like
a beam). [Breakables](../BREAKABLES.md) "Weight and supports" explains
how the weight is worked out.

## Physics from C++

`khy::RigidWorld` (`engine/include/khy/RigidWorld.h`) is what the Lua
`physics` table calls. The cookbook's `games/cookbook/src/PhysicsRecipes.h`
has the two things every game does with it, and the unit test
`Cookbook.CrateLandsWhereTheRaySaysTheGroundIs` runs them in a world of
their own:

```cpp title="games/cookbook/src/PhysicsRecipes.h"
--8<-- "games/cookbook/src/PhysicsRecipes.h:crate"
```

```cpp title="games/cookbook/src/PhysicsRecipes.h"
--8<-- "games/cookbook/src/PhysicsRecipes.h:ground"
```

In a game, the world belongs to `RigidBodyModule`
(`app.getModule<khy::RigidBodyModule>()->world()`), which steps it at 60
Hz and draws script bodies. Contacts come out of `frameContacts()` each
frame; the character controller (`addCharacter`) is what
[`Locomotion`](../MOVEMENT.md) drives. For a whole world of your own
(a server, a test, a tool), make a `RigidWorld` and call `step()`
yourself, as the test does.

## Other physics

- **Jiggle** (`khy::JiggleRig`): soft parts on a skeleton.
  [Jiggle physics](../JIGGLE.md).
- **Ragdolls** on Jolt and FEMFX. [Ragdolls](../RAGDOLLS.md).
- **Water**: an ocean with buoyancy (`sea_demo`), particle liquids and
  things that melt (`melt_demo`).
- **Performance**: how many bodies a single core can take, and what to
  do about it. [Optimization](../OPTIMIZATION.md).

Next: [sound](audio.md).
