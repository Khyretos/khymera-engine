# decal

Marks laid onto surfaces - scorches, splats, cracks, holes, puddles, footprints.

Decals projected onto whatever is under them (ENG-F12, khy/Decals.h). Built-in textures, or the game's own assets/decals/<name>.png.

## decal.clear()

Removes every decal.

Takes every decal away at once (all of them, whoever placed them).

## decal.count() -> n

How many decals are on surfaces now.

The number of decals in the world now.
- returns `n` (integer): Decals placed

## decal.place(texture, pos, opts?) -> id, reason

Lays a decal at pos; returns its id, or nil and why (an unknown texture).

Projects a decal onto the surfaces around pos, along normal. With life > 0 it fades out by itself.
- `texture` (string): scorch, splat, crack, hole, puddle, footprint, or a name for assets/decals/<name>.png in the game's folder (then the packs)
- `pos` (Vec): Where on the surface
- `opts` (table, optional): How it looks
- returns `id` (integer|nil): For decal.remove
- returns `reason` (string|nil): When the texture doesn't exist

```lua
decal.place("scorch", hit.pos, {normal = hit.normal, size = 1.5, life = 20})
```

## decal.prepare(...) -> ready

Makes decal textures now (while loading), so the first decal of each costs no frame.

The decal textures, and each named one's layer, are made on first use otherwise: each waits for the GPU inside that frame (the world builder's first fill took 53 ms with its first scorch mark). Call it at the start with the textures the game will place.
- `...` (string): Built-in names or assets/decals/<name>.png names, as decal.place takes
- returns `ready` (integer): How many of them exist and are ready

```lua
decal.prepare("scorch", "crack")
```

## decal.remove(id) -> removed

Removes one decal; true if it was there.

Takes one decal away.
- `id` (integer): From decal.place
- returns `removed` (boolean): False if there was no such decal

## decal.textures() -> names

The names of the built-in decal textures.

The built-in texture names (scorch, splat, crack, hole, puddle, footprint). A game's own assets/decals/*.png are not listed.
- returns `names` (string[]): Built-in textures
