# The world

Nine recipes about the place the game happens in: its water and its
weather, the light that comes in through a window, marks left on the
ground, a world too big to load at once, whole levels from files, a little
scene on a timeline, and the people in it, who talk to the player in their
own language.

## A pond with floating crates

`water.lake` makes a square of water with waves; `water.depth` says how far
under the surface a point is, waves included. That is all floating needs:
a push up that grows with how deep a crate is, and a little drag so it
settles instead of bouncing for ever. Climb the stone rim to wade in.

![Three crates bobbing in a pond with a stone rim](media/pond.jpg)

```lua title="pond.lua"
--8<-- "docs/cookbook/recipes/pond.lua"
```

[Download pond.lua](recipes/pond.lua){ .md-button }

The push is in `Tick`, the fixed physics step, so it is the same at any
frame rate. A boat is the same idea at four corners, which also makes it
rock. `water.height(x, z)` gives the surface itself, for a duck that sits
on it.

## The look of the level in one word

A mood sets the sky, the sun, fog, colour grading and ambient sound
together (`assets/moods/*.yaml`). **N** goes through every mood the game
has.

![The starter level under a stormy sky](media/moods.jpg)

```lua title="moods.lua"
--8<-- "docs/cookbook/recipes/moods.lua"
```

[Download moods.lua](recipes/moods.lua){ .md-button }

A mood includes its own time of day, so `mood.set` stops a running
`clock`. Rain and snow go on top of any mood with `weather.*`
([Scripting in Lua](../SCRIPTING.md)).

## Marks on the ground and walls

`decal.place` projects a texture onto whatever is under it: the ground, a
wall, a crate. **E** leaves a scorch mark where you look; footprints follow
you and fade after eight seconds.

![Footprints and a scorch mark on the floor](media/decals.jpg)

```lua title="decals.lua"
--8<-- "docs/cookbook/recipes/decals.lua"
```

[Download decals.lua](recipes/decals.lua){ .md-button }

| Option | Means | Default |
|---|---|---|
| `normal` | which way the surface faces (a ray's `hit.normal`) | up |
| `size` | metres across | 1 |
| `angle` | turn about the normal, radians | 0 |
| `life` | seconds before it starts to fade; 0 = stays | 0 |
| `fade` | seconds the fade takes | 1 |
| `opacity` | 0 to 1 | 1 |

## Surfaces made from nodes

Three looks built as material graphs ([MATERIAL_GRAPH.md](../MATERIAL_GRAPH.md)): bricks into a colour ramp, noise
into rust on steel, cells into mossy stone. `matgraph.bake` turns each into texture maps (colour, normal from height,
roughness, metallic) in the game's `materials/` folder and loads a ball and a cube wearing them; `save = true` also
writes the graph, so the editor's Node Graph tab opens it to change.

![A brick ball and cube, rusty steel and mossy stone, baked from material graphs](media/material_graph.jpg)

```lua title="material_graph.lua"
--8<-- "docs/cookbook/recipes/material_graph.lua"
```

[Download material_graph.lua](recipes/material_graph.lua){ .md-button }

## A room lit through its window

Sky light comes from everywhere, so a closed room would be as bright
inside as out. A light portal (`portal.add`) in the window tells the
renderer that the room sees the sky only through that hole: the floor in
front of the window is lit, the corners are dim.

![A dark hut with light falling in through its window](media/window_light.jpg)

```lua title="window_light.lua"
--8<-- "docs/cookbook/recipes/window_light.lua"
```

[Download window_light.lua](recipes/window_light.lua){ .md-button }

`portal.leak` is how much light gets in anyway, bounced round the room.
A door is a portal too; a cave mouth is one big one.

## A little scene on a timeline

A timeline is a clock with tracks of keyframes on it. Here a man walks to
a lamp post, the lamp warms up as he gets there, he reaches up to it and
walks home; it loops. The tracks give values (where he is, which way he
faces, how bright the lamp is), the clips start his animations, and the
events say when something happens. **T** pauses and plays it.

![A man by a lamp post on the starter level](media/stroll.jpg)

```lua title="stroll.lua"
--8<-- "docs/cookbook/recipes/stroll.lua"
```

[Download stroll.lua](recipes/stroll.lua){ .md-button }

`timeline.bind` is how a track's values reach the world: the timeline
doesn't know what a "man" is, it hands each value to your function. That
is what lets one timeline move a model, a light, a door or the music.
A key's `ease` shapes the stretch from that key to the next: `linear` (the
default), `smooth`, `in`, `out`, `inout` or `step`. Every field is in
[Timelines](../TIMELINE.md).

## A world bigger than memory

Cut the land into cells and load only the ones near the player. Jump the
starter level's low wall and walk out: the cells round you load (a patch of
ground, some standing stones and a tree) and the ones left behind unload.
Walk for ever in any direction; the game only ever holds what's round you.

![Standing stones and trees beyond the starter level's wall](media/endless_field.jpg)

```lua title="endless_field.lua"
--8<-- "docs/cookbook/recipes/endless_field.lua"
```

[Download endless_field.lua](recipes/endless_field.lua){ .md-button }

Three things make it work:

- **The same every visit.** A cell's stones come from a hash of its
  position, not from `math.random`, so they are where they were when you
  come back.
- **Two radii.** Cells load within `loadRadius` and unload only beyond
  `unloadRadius`; standing on a border doesn't load and unload every frame.
- **On the ground.** Each stone is placed with a ray down to whatever is
  there, so it stands on the ground instead of floating or sinking.

A load can also answer `"pending"` and finish later with `world.done`
(a scene loaded in the background), and `world.ready()` and
`world.progress()` drive a loading screen. See
[Streaming a big world](../SCENES.md).

## Whole levels from scene files

A scene is a file of placed models (`assets/scenes/*.scene.json`), made in the
sandbox editor. `scene.loadAsync` loads one in the background, so the game
never stops; **G** swaps it for the next. The shipped scenes are built from
Synty packs: without the packs installed they load empty and say how many
models they're missing.

![The farm scene north of the starter level](media/scenes.jpg)

```lua title="scenes.lua"
--8<-- "docs/cookbook/recipes/scenes.lua"
```

[Download scenes.lua](recipes/scenes.lua){ .md-button }

`scene.load` does the same while the frame waits, which is fine on a
loading screen. `scene.spawnPoint` is where the scene says the player
starts.

## In the player's language

Every word the player reads goes through the language they picked. **L**
goes through the languages the game has: captions, menu words and numbers
change, and Arabic and Hebrew are written right to left.

![A caption in Spanish](media/languages.jpg)

```lua title="languages.lua"
--8<-- "docs/cookbook/recipes/languages.lua"
```

[Download languages.lua](recipes/languages.lua){ .md-button }

A game's own words go in `locales/<code>.json` next to its `scripts/`
folder, and load by themselves:

```json
{ "language": "nl", "name": "Nederlands",
  "strings": {
    "coins": { "one": "{n} munt", "other": "{n} munten" },
    "greeting": "Hallo {name}!" } }
```

Then `loc.tr("greeting", {name = "Kees"})` is "Hallo Kees!" and
`loc.plural("coins", 3)` is "3 munten". An English sentence with no entry
is shown as it is, and `loc.missing()` lists what is left to translate.
Everything else is in [Localization](../LOCALIZATION.md).

## Someone who talks to you

A face is a set of blend shapes: a smile, a blink, a mouth for each vowel.
`face.say` moves the mouth through the vowels of a line (lip sync without
any audio), `face.expression` eases to a feeling, and she blinks by
herself. A caption shows the line. **F** asks for the next one.

![Mira, smiling, with a caption under her](media/talking_head.jpg)

```lua title="talking_head.lua"
--8<-- "docs/cookbook/recipes/talking_head.lua"
```

[Download talking_head.lua](recipes/talking_head.lua){ .md-button }

`face.expressions` says what a model's face can do. The engine knows the
VRM and VRoid names, Apple's ARKit shapes and the Oculus visemes, so most
characters made for faces work as they are. With a voice line, call
`face.level(inst, loudness)` every frame instead of `face.say`. See
[Facial animation](../FACIAL_ANIMATION.md).
