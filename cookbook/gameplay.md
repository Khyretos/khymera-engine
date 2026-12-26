# Gameplay

Five recipes that turn a level into a game: something that reacts to
where you are, something you can do to the world, and a round with a goal,
a clock and a result.

## Trigger zones and doors

A zone is a box (or a sphere or a capsule) in space that tells you when
something steps in and when it steps out: `zone.add` with an `onEnter` and an
`onLeave` function, no test each frame. Here the green square opens a door;
stepping off shuts it two seconds later. ([All about zones](../ZONES.md).)

![A green pad in front of a closed wooden door](media/zone_door.jpg)

```lua title="zone_door.lua"
--8<-- "docs/cookbook/recipes/zone_door.lua"
```

[Download zone_door.lua](recipes/zone_door.lua){ .md-button }

The same shape works for checkpoints (save where they are), traps (start
a timer), shops and cutscenes (switch the camera). `timer.Create` with a
name is what makes "shut it later, unless they come back" work: stepping
back in removes the pending timer by its name.

## A door wired to a button

A named zone is something you can wire: it fires `onEnter` and `onLeave`. A thing made with `wire.thing` has inputs
that do something. `wire.on(thing, output, function)` joins them; the editor's Wires panel does the same without code and
saves it in `wires.json`. ([All about wires](../WIRES.md).)

```lua title="wire_door.lua"
--8<-- "docs/cookbook/recipes/wire_door.lua"
```

[Download wire_door.lua](recipes/wire_door.lua){ .md-button }

## Playing a blockout level

Block a room out in the editor's Level panel (or import a TrenchBroom map), save it, and build it in a script: every brush
becomes a static box and the player starts on the player start. `blockout.problems` says what is wrong with it first.
([All about levels](../LEVEL.md).)

```lua title="level_play.lua"
--8<-- "docs/cookbook/recipes/level_play.lua"
```

[Download level_play.lua](recipes/level_play.lua){ .md-button }

## Trying a thing's interaction

The Animation Studio's **Interaction scene** button makes a scene with the thing and the start in front of it. Play there
with this script in the game: next to any thing with interactions, 1-3 play its own animations, M runs its parts' motions,
B tries one blow of each impact point on stone and P lists its key poses. ([The Animation Studio](../EDITOR.md#the-animation-studio-g157).)

```lua title="interaction_try.lua"
--8<-- "docs/cookbook/recipes/interaction_try.lua"
```

[Download interaction_try.lua](recipes/interaction_try.lua){ .md-button }

## Objects made from parts

A thing is a name and parts: a model, a light, a trigger area, a body, some state, or a kind you describe yourself with
`thing.register`. Add and remove parts while the game runs (a door that is also flammable and talks) and ask for everything
that has certain parts with `thing.query`. ([All about parts](../PARTS.md).)

```lua title="parts_kinds.lua"
--8<-- "docs/cookbook/recipes/parts_kinds.lua"
```

[Download parts_kinds.lua](recipes/parts_kinds.lua){ .md-button }

## Shooting with rays

A ray is a line tested against the world: where it hits, what it hits,
and the surface's direction there. `physics.raycast(from, direction,
distance)` from the camera along `camera.forward()` is "what am I looking
at?". Click (the standard `fire` action) to knock crates off the wall.

![A wall of crates](media/shooter.jpg)

```lua title="shooter.lua"
--8<-- "docs/cookbook/recipes/shooter.lua"
```

[Download shooter.lua](recipes/shooter.lua){ .md-button }

- `physics.impulse(id, push, point)` pushes at a point, so a crate hit at
  the corner spins. Its size is momentum (mass × m/s), so heavy things
  move less.
- The hit also tells you `hit.normal` (which way the surface faces, for
  bullet holes and ricochets), `hit.distance` and `hit.material` (for the
  right sound).
- Rays are cheap; line-of-sight checks for enemies are the same call from
  their eyes to the player.

## Explosions

An explosion is a loop over what's near: push each thing away from the
centre, harder the closer it is. **B** blows up the heap; a new one comes
three seconds later.

![Crates and balls flying apart](media/explosion.jpg)

```lua title="explosion.lua"
--8<-- "docs/cookbook/recipes/explosion.lua"
```

[Download explosion.lua](recipes/explosion.lua){ .md-button }

`if view then ... end` is how a script uses something only some games
have: tables exist only when the game has the module that provides them
(there's no `audio` without an AudioModule, no `view` outside the
cookbook game), and a missing table is `nil`.

## Lamps

A lamp is a point light a script places with `light.point`; it lights
what is within its `range` and fades out towards the edge; up to 15
lamps besides the sun, the first 4 that ask can cast shadows; here a
warm lamp lights a pillar and eight coloured ones circle it, **L**
switches the ring.

![Coloured lamps circling a white pillar](media/lamps.jpg)

```lua title="lamps.lua"
--8<-- "docs/cookbook/recipes/lamps.lua"
```

[Download lamps.lua](recipes/lamps.lua){ .md-button }

`light.set` changes any of colour, intensity, range and shadows later, `on = false` switches a lamp off but keeps it, and everything a script placed goes away when the script is reloaded or stops.

## Ray-traced shadows, side by side

Shadows of the sun and the moon in every mode, one after another on the
same scene: the shadow maps alone, then rays with the GPU's ray query
(`classic`, `khy`) and with the engine's own BVH in a compute shader
(`classic_software`, `khy_software`, which also runs on GPUs without ray
query). With `KHY_SHADOW_RAY_TIMING=1` each step logs what the shadow pass
cost on the GPU. `rays.shadows(name)` switches, `rays.info()` says what
runs.

![Software ray-traced shadows by sun and by moon](media/rays.jpg)

```lua title="rays.lua"
--8<-- "docs/cookbook/recipes/rays.lua"
```

[Download rays.lua](recipes/rays.lua){ .md-button }

## Shading less where nobody looks

Variable-rate shading: on GPUs that have it (RDNA 2 and newer, Turing and
newer, Arc) the 3D pass runs its pixel shaders once per 2x2 or 4x4 pixels
where it won't be seen, and once per pixel everywhere else. `foveated` keeps
the middle of each view sharp (or wherever `gaze` says the player looks),
`adaptive` shades flat parts of the picture (sky, a plain wall, shadow)
coarser, `both` does both. The recipe steps through the modes and logs how
much shading work each one leaves. Players can turn it down or off in
Settings; elsewhere it is simply off ([RENDERING_PRINCIPLES.md](../RENDERING_PRINCIPLES.md)).

```lua title="shading_rate.lua"
--8<-- "docs/cookbook/recipes/shading_rate.lua"
```

[Download shading_rate.lua](recipes/shading_rate.lua){ .md-button }

## Far things drawn simpler

Eight mannequins in a line that runs away from the camera, each farther than the one before. The engine gives the far
ones simpler meshes by itself (levels of detail, [LOD.md](../LOD.md)); the script only reads which level each one is at
and what it saved. F turns the cross-fade between levels on (0.3 s) or off (the default: the switch is at once), B
steps the detail distance through 1, 2 and 4.

![A line of mannequins walking away; the far ones drawn with fewer triangles](media/levels_of_detail.jpg)

```lua title="levels_of_detail.lua"
--8<-- "docs/cookbook/recipes/levels_of_detail.lua"
```

[Download levels_of_detail.lua](recipes/levels_of_detail.lua){ .md-button }

## Mist that moves out of your way

Low mist lies over the ground and reacts. Walk into it and it parts
round you; run and it swirls in a wake behind you; swing and the rush of
air throws it aside into a bank that rolls back; a breeze rolls it
along. `mist.set{...}` turns it on, `mist.push(pos, radius, velocity)` is
"something is here this frame", `mist.gust(pos, dir, strength, radius)`
is a burst of air once (an attack, a throw, a landing, a blast),
`mist.wind(x, z)` the breeze it drifts with (the weather's by default),
and `mist.at(pos)` tells a game how hidden a spot is. How it works, and
why it is cheap, is in
[RENDERING_PRINCIPLES.md](../RENDERING_PRINCIPLES.md#ground-mist). It
needs the Vulkan renderer.

Push where the thing is, not where the camera is. A push only counts
inside the mist (its thickness plus the push's radius above the ground),
and a third-person camera floats above that, so the recipe asks the game
for the character (`player.position()`) and, in a game without one, takes
the point the camera looks at. `mist.info().pushes` is how many of the
last frame's pushes reached the mist: the recipe prints it once a second
and warns when it stays 0. On hills, `mist.ground(true)` lays the mist on
the script's terrain, and `mist.at(pos)` gives the ground's height there
as its second result. To walk through it in a finished scene, run
khy_demo and pick Weather: Mist in the pause menu.

```lua title="mist.lua"
--8<-- "docs/cookbook/recipes/mist.lua"
```

[Download mist.lua](recipes/mist.lua){ .md-button }

## A living sky

Twinkling stars of every brightness and colour, the Milky Way, a shooting
star now and then, and clouds that roll and change shape, light up by sun
and by moon and drop shadows that drift over the ground. The recipe walks
through a fair day, a sunset, a clear night, moonlit clouds and a storm.
`sky.twinkle`, `sky.cloudLight`, `sky.cloudShadows` and the other `sky.*`
numbers turn each part down or off ([MOODS.md](../MOODS.md#a-living-sky)).

```lua title="living_sky.lua"
--8<-- "docs/cookbook/recipes/living_sky.lua"
```

[Download living_sky.lua](recipes/living_sky.lua){ .md-button }

`VOLUME = 1` as its first line draws the same skies with volumetric clouds:
heaped and lit in 3D, with shadows from the same shapes. The flat layer stays
the default; a game picks with `sky.cloudVolume`.

## Natural light, every way

One courtyard under drifting volumetric clouds, lit each way the engine can:
the sky's light alone, baked light probes (bounce light from the walls),
then probes with hardware ray-traced shadows and with our software rays, all
by day under the sun and again by night under the moon. Each step logs the
shadow pass's GPU time and the frame rate. `probes.show(false)` turns the
probes off without throwing the bake away, to compare the two.

```lua title="natural_light.lua"
--8<-- "docs/cookbook/recipes/natural_light.lua"
```

[Download natural_light.lua](recipes/natural_light.lua){ .md-button }

## Instant bounce light

A room lit by what bounces in through its door and off its walls, a lamp
that walks along it and switches on and off, and the sun going round fast.
With `instant = true` the probes relight in full every frame from the
surface patches their rays found once, so the red wall's glow follows the
lamp at once; `MODE = "live"` as the first line shows the live slices
catching up instead. Every two seconds it logs what the probes cost.

```lua title="instant_bounce.lua"
--8<-- "docs/cookbook/recipes/instant_bounce.lua"
```

[Download instant_bounce.lua](recipes/instant_bounce.lua){ .md-button }

## Effects

Fire, smoke, sparks, explosions, rain and about twenty more are ready
by name (`fx.names()` lists them, [the particle effects
page](../PARTICLE_EFFECTS.md) shows each). `fx.play` fires one once,
`fx.start` keeps one going until `fx.stop` and `fx.move` takes it along,
and `fx.define` adds your own from a Lua table; here a campfire burns on
a stone, **F** throws fireworks, and a puff of your own drifts in the
wind.

![A campfire burning on a stone and a grey puff drifting beside it](media/effects.jpg)

```lua title="effects.lua"
--8<-- "docs/cookbook/recipes/effects.lua"
```

[Download effects.lua](recipes/effects.lua){ .md-button }

Options for `play`, `start` and `move`: `normal` (which way a burst
sprays), `velocity` (of what it comes off), `scale` (2 = twice as big)
and `floor` (the ground's height: sparks bounce there). A script's
effects stop emitting when it is reloaded or stops; what is already in
the air finishes.

## A whole round

Everything together: a goal (knock the pillars over), a clock, a HUD, a
win and a lose, a best time that's still there tomorrow, and a button to
play again.

![Red pillars, with the time and score in the corner](media/round.jpg)

```lua title="round.lua"
--8<-- "docs/cookbook/recipes/round.lua"
```

[Download round.lua](recipes/round.lua){ .md-button }

- **The HUD** is an RmlUi document: HTML-like markup with CSS-like styles.
  `ui.text(doc, id, text)` changes what an element says, `ui.class` adds
  or removes a class (here `hidden`, to show the button), and
  `ui.onClick(doc, id, fn)` runs `fn` when it's clicked. `pointer-events:
  none` on the body lets clicks go through to the game, except on the
  button. Press Esc to free the mouse and click it.
- **Saving**: `store.save(name, value)` and `store.load(name)` keep
  numbers, text and tables between sessions, in a small database next to
  the game ([Saving](../SCRIPTING.md#saving)).
- **Win or lose** is checked once per frame, and `playing` stops the
  round from ending twice.

[Tutorial 3](../tutorials/03-pickups.md) builds a coin pickup with a
score HUD step by step, and `games/first_lua_game/` is a complete small
game in one Lua file ([its walkthrough](../../games/first_lua_game/README.md)).

Next: [algorithms](algorithms.md).
