# Things made of parts

A **thing** is a name and a bag of **parts**. A part is one *kind* of something: a **model**, a **light**, a **zone** (trigger
area), a **body**, some script **state**, a **transform** (where it is). Every kind describes its fields **once** (name, type,
range, default, tooltip, how it is sent over the network) and everything else reads that description:

| Reads the description | What it gets for free |
|---|---|
| The editor's **Things** panel | an inspector for every part, with ranges, tooltips, units and undo |
| `things.json` (save and load) | one generic writer and reader, a round trip test over every kind |
| The network (`khy/PartSync.h`) | which fields are sent, how many bits, only what changed |
| The Lua index (`thing.kinds()`) | the fields of every kind, with their tips |

Code: `khy/Parts.h` (kinds, things, parts, queries, JSON), `khy/PartSync.h` (the network side), `khy/ScriptParts.h` (the Lua
`thing.*` table and the real objects). Heavy systems (crowds, cloth, physics) keep their own storage; parts are the thin
layer that says what a thing is.

## The kinds the engine describes
| Kind | Fields | Makes |
|---|---|---|
| `transform` | pos, yaw, scale | nothing: the others follow it |
| `model` | asset, tint, visible | a model standing at the transform |
| `light` | color, intensity, range, shadows | a point light at the transform |
| `zone` | shape, size, radius, height, who, enabled | a trigger area at the transform (it fires the usual hooks, and is a wire thing named like the thing: docs/WIRES.md) |
| `body` | shape, size, mass, static | a real physics body at the transform part (box, sphere, capsule); changing shape, size or mass makes it again, moving the thing moves it |
| `state` | any field you set | script state, kept and sent with the thing (an *open* kind) |

A game adds its own from Lua, with no C++:
```lua
thing.register{ name = "flammable", tip = "Burns when touched by fire.",
  fields = { {name = "burn", type = "float", default = 0, min = 0, max = 1, sync = 8, tip = "0 safe, 1 on fire"} } }
```

## Mixing parts while the game runs
```lua
local door = thing.create{name = "door", parts = {transform = {pos = Vec(0, 1, 4)}, zone = {size = Vec(2, 2, 2), who = "player"}}}
thing.add(door, "flammable")                                  -- now the door burns too
thing.add(door, "state", {line = "Locked. We need a key."})   -- and talks
thing.set(door, "flammable", "burn", 1)
for _, id in ipairs(thing.query{"flammable", "zone"}) do ... end   -- everything that has both parts
thing.remove(door, "flammable")
```
`docs/cookbook/recipes/parts_kinds.lua` builds three kinds of object this way. The test `ScriptParts.TheCookbookRecipeBuildsItsThreeKindsFromParts` runs that file as it stands, and
`Parts.TenThousandThingsAreQueriedFast` times a query over 10,000 things (about 0.2 ms in the cloud, against a 16.7 ms frame).

## Saving: `things.json`
The Things panel's Save (Ctrl+S too) writes every thing and part to `<game>/scripts/things.json`; it loads again with the
game (the real lights, zones and models are made from it). One thing can be edited by hand: the file is plain JSON with a
part per kind and a field per name; a value outside its range is clamped, a field the kind does not know is left out.

## Online
`parts::Sync` remembers what the other side has. `encode(store)` writes what changed since the last call (everything the
first time) and `Sync::decode(bytes, guest)` applies it; floats are quantised over their range with the field's `sync`
bits, so a position with range ±4096 m in 20 bits arrives within 4 mm. A thing with a transform, model, body, state and zone is
about 100 bytes the first time (30 of them the model's asset name) and 14 bytes when it moves. Nothing in the game's modules sends anything: a new kind is
multiplayer from its description. Not synced: fields with `sync = 0` (they keep the default on the other side), removal
of an open field (set it to a value instead).

## The engine's objects
The engine's own objects are described the same way (`khy/EngineKinds.h`): lights (`parts::lightKind()`), placed
models (`placedModelKind()`), the game camera (`cameraKind()`), the scene's mood (`moodKind()`: sky, exposure, sun,
fill light, fog, colour grade), physics bodies (`bodyKind()`), the scene's exposure, tone curve and ambient colour (`sceneToneKind()`, live only), a material's look on breakables (`materialLookKind()`: texture, size, tint; a change is one field of a `MaterialLook` for `ScriptModule::setMaterialLook`), a model file's numbers (`modelFileKind()`: meshes, triangles, materials, bones, clips, read
only through `modelFileValue`), a trigger area (`zoneKind()`: shape, position, size, turn in degrees, radius, height, who counts; `zoneValue` / `setZoneValue`, and `zoneUsesField` says which rows its shape has; the Zones panel draws its rows from it), a wire (`wireKind()`: under When the thing that fires and its output, under Send the thing it drives, its input, argument, delay and once; `wireValue` / `setWireValue`; the Wires panel draws its rows from it and offers the running game's names as lists), a prefab's part (`prefabPartKind()`: place, turn, a light's colour, intensity, range and shadows, an effect, sound, model or prefab field each for what the part is, scale, volume, name; `prefabPartValue` / `setPrefabPartValue`, and `prefabPartUsesField` says which rows a kind of part has), the light probe grid (`probeGridKind()`), light portals
(`portalKind()`) and shared materials (`materialKind()`). The editor's Inspector makes their rows from that description
(`editor::fieldProp`): the label, tip, kind (a Float in `deg` is an angle, a Vec3 in `dir` a direction, a Colour past 1
a bright light colour, an Enum a list to pick from), range, unit, drag step and reset arrow (the field's default) all
come from it. A field may name its `group` (the section it goes under) and a `label` (the name shown). The values stay
where the engine keeps them: `parts::lightValue` / `setLightValue`, `cameraValue` / `setCameraValue`, `moodValue` /
`setMoodValue`, `portalValue` / `setPortalValue` and `materialValue` / `setMaterialValue` read and write by field name,
kept to the field's range. A body's state (how it moves, centre, size, velocity, spin, mass) and the probe grid are the
engine's to change, so `bodyValue` and `probeGridValue` only read them; `setBodySurfaceValue` changes a body's friction,
bounce, surface number and collision layer. The layer is a number 0 to 31 in the description; the Inspector shows it as a
list of the game's layer names (`bodyLayerChoice`, Game settings > Collision layers), and "Collides with" names the
layers the body bumps into (`layerListText`; read only, the script's `physics.box{collidesWith = ...}` or a prefab says it).

Where a reset arrow goes back to something other than the field's default, the Inspector says so: a mood's rows go back
to the mood as its file had it, and lights, bodies and materials have none (their start is the script's or the
materials file's, not the engine's).

## Not yet
Nothing from G696's list: the Inspector rows it named (collision layers, the model file's numbers, the tone curve, the
ambient colour, the material pictures, a prefab's parts) and the Zones and Wires panels' rows come from descriptions now.
A panel drawing described rows names its kind in tools/editor/gen_search_index.py (DESCRIBED), so editor search finds them. The Things panel is generic and draws every kind from its description.
