# materials

The shared materials (stone, brick, wood, steel ...) that structures, breakables and sounds read.

One table of materials for every script and the engine (khy/MaterialLibrary.h, docs/MATERIALS.md):
how heavy and strong each is, how it breaks, its colour and look, its sound and particles. Twelve
are built in; a game adds its own or changes them with materials.define.


## materials.define(materials) -> ok, why

Adds materials or changes them, for every script and the engine.

Each key is a material id and its value the fields to set (those of materials.get); `like = "brick"`
starts from another material's numbers. A material that exists is changed in place. texture puts a picture (in
the game's or a pack's folder) on the outer faces of everything breakable made of it, texture_size metres a
repeat; a "like" variant with its own color is painted that colour. What the editor's "Made of" section chooses
(material_looks.json) wins.

- `materials` (table): { id = { label = ..., density = ..., breaks = ..., like = "brick" }, ... }
- returns `ok` (boolean): true when every material was taken
- returns `why` (string): What is wrong, when one was refused

## materials.get(id) -> material

Reads one material's numbers and names; nil when there is no such material.

The fields: id, label, about, sign (the short text the destruction demo shows), density,
compression, tension, shear, hit_strength, young, poisson, crush_energy, breaks, cell_spread, piece,
grain, dent, stretch, crease, fold_give, shell, bullet_resistance, bullet_limit, ricochet, crack_strength, crack_run,
tear_strain, contact_time, bend_strength, rubble_friction, rubble_bounce, rubble_spin_loss, rubble_weight, color, texture, texture_size, texture_tint, metallic, roughness,
sound, particles and indestructible.

- `id` (string): The material, such as "brick"
- returns `material` (table): Its fields, or nil

## materials.impact(id, blow) -> response

What one blow does to a material - none, chip, break, shatter, dent or tear - and how big.

By the physics research's rule (docs/MATERIALS.md): bending ones (steel, aluminium, cardboard) dent
sqrt(2 E / (pi x tension x thickness)) deep and tear past tear_strain; brittle ones (glass, brick, concrete) go by
the force (impulse / contact_time) against crack_strength x thickness. A few nanoseconds.

- `id` (string): The material
- `blow` (table): What hits and what is hit
- returns `response` (table|nil): {kind, radius, depth, energy, force}; nil for an unknown material

```lua
local r = materials.impact("steel", { mass = 0.16, radius = 0.036, speed = 30, thickness = 0.002 }) -- a dent 9 cm wide
```

## materials.names() -> names

Every material's id, the built-in ones first.

The list is new each call; change it freely.
- returns `names` (string[]): {"stone", "concrete", ...}

## materials.of(asset) -> material

What a prop is made of, from its asset name or the editor's choice.

The material id for a model asset: the one chosen in the editor (the Inspector's Material row,
prop_materials.json), else what its name says (CardboardBox is cardboard, Pipe_Concrete concrete). The id may
not be a material yet (materials.get says).

- `asset` (string): The asset, such as "POLYGON_Construction/SM_Prop_Cone_01"
- returns `material` (string|nil): A material id, or nil when the name doesn't say

```lua
local made = materials.of("POLYGON_Construction/SM_Prop_Cone_01") -- "plastic"
```

## materials.styles() -> styles

The picture style rules set so far, by pattern.

As materials.stylize takes them.
- returns `styles` (table): {pattern = {strength, soften, levels, step_softness, saturation, tint, tint_amount}}

```lua
for pattern, s in pairs(materials.styles()) do print(pattern, s.levels) end
```

## materials.stylize(pattern, style)

Makes matching colour pictures flatter and more cartoony when they load.

Photo textures (CC0 scans) made to sit with low-poly art (khy/TextureStyle.h): an edge-keeping smooth, brightness
in a few soft steps, more colour and a pull toward a palette tint, mixed with the original by strength. Done once
as each picture loads, so it costs nothing per frame and works on models, breakables, terrain and the GL tier.
pattern is a picture path with * for any run of characters ("*" every picture, "*/ground/*"), or a material id
(that material's texture). The most specific pattern wins. Call it before the pictures load (the top of a
script); nil as the style removes the rule. A game's texture_styles.json holds the same rules as data.

- `pattern` (string): A path pattern, or a material id
- `style` (table|nil): The look; nil removes the rule

```lua
materials.stylize("*/ground/*", { levels = 4, soften = 0.6, saturation = 1.25 })
```
