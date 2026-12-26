# shading

Variable-rate shading - shade less where the eye doesn't look (ENG-F06).

Variable-rate shading (khy/ShadingRate.h). The player's setting (graphics.shadingRate) always wins over what the game asks for.

## shading.rate(request?) -> now

Reads or asks for a shading-rate mode, strength and gaze point.

With a table, sets the game's request; fields left out keep their value. Always returns what is
used now: the player's setting over the request, and mode "off" where the GPU has no shading-rate
image (or on the GL tier). With stats = true the result also tells how much shading work is left
(two frames late).

- `request` (table, optional): What to ask for
- returns `now` (table): {available, mode, strength, gaze = {x, y}, tiles}; with stats on also shaded (share of pixel-shader work left, 1 = all), full, half and quarter (share of tiles at 1x1, up to 2x2, coarser)

```lua
local r = shading.rate{mode = "adaptive", strength = 0.5, stats = true}
if r.available and r.shaded then print("shading work left:", r.shaded) end
```

## shading.toon(opts?) -> toon

Cel shading - direct light in a few flat bands - for terrain, boxes and models.

khy::Lighting::Toon: a light's share on a surface (its angle times its shadow) drawn as `bands` flat steps
with soft edges instead of a smooth ramp, on the kinds of draw it is on for (terrain; boxes and breakables;
models and the rest). The sky's light stays soft. false turns it off. Pairs with materials.stylize for a
cartoony look.

- `opts` (table|boolean, optional): The bands, or false for off; nothing just reads it
- returns `toon` (table): {bands, softness, strength, terrain, boxes, models} as set now

```lua
shading.toon({ bands = 3, softness = 0.2, models = false })
```
