# Biomes: three landscapes on the engine's terrain

A camera flies through three landscapes, one after another:

| Key | Biome | Made of |
|---|---|---|
| 1 | **Meadow forest** | rolling hills worn by rain, a river of the engine's water, birches, meadow and fruit trees, bushes, wildflowers, mushrooms, grass |
| 2 | **Alpine valley** | ridged mountains, snow above 75 % of the relief, scree, a lake in the lowest hollow and a river running into the valley (the engine's water, `water.lake`, `water.river`), pines up to the tree line |
| 3 | **Arid desert** | sharp ridges and canyons, red rock on the slopes, sand, hardpan where it is wetter, a sulphur spring, cacti, dead trees, a rock arch |

Space holds the current biome: its flight plays again instead of moving on.
Esc (Start on a controller) pauses the flight and opens the shared pause menu
(docs/GAME_SHELL.md): Settings has the WATER sliders (shore foam, wet banks and
shallows, river flow speed) and the WEATHER ones, and they apply at once.

It is the ENG-F87 showcase, and it puts the terrain features to work together
(ENG-F76, F77, F79, F83; [docs/TERRAIN.md](../../docs/TERRAIN.md)):

1. `terrain.create`: the land from a seed (ridged for the mountains and the desert)
2. `terrain.erode`: rain wears valleys in and leaves fans of sediment
3. `terrain.river`: a channel down from a spring (meadow, alpine)
4. `terrain.biomes`: every sample painted by height, slope and moisture.
   The alpine snow and tree lines come from the relief erosion left
   (`heights()` in the script), not from fixed numbers.
5. `terrain.scatter`: each biome's models on its own layer, below the tree line,
   with trunks you bump into
6. `terrain.grass`: tufts bending in the wind near the camera's path
7. a mood and weather per biome, then `camera.path`. The script fills the
   flight in every 6 m and keeps it at least 3 m over the ground within 8 m,
   so the camera crosses ridges instead of going through them. The flight is
   worked out before the trees go in: where it flies low, `scatter`'s `clear`
   keeps a glade free of trees, so the camera doesn't go through the crowns.

All of it is [scripts/biomes.lua](scripts/biomes.lua); the C++ is the list of
modules. The script reloads while the game runs.

## Run it

```sh
cmake --build build --target biomes
./build/bin/games/biomes
KHY_ASSETS_DIR=~/Synty ./build/bin/games/biomes    # the NatureBiomes packs, when they are not in assets/synty
KHY_OPTION_BIOME=2 ./build/bin/games/biomes    # start in the alpine valley
tools/check_game biomes --frames 900 --shots 450:meadow.png --headless
```

## The packs

Synty's NatureBiomes packs in `assets/synty/` (never committed; see
[docs/ASSETS.md](../../docs/ASSETS.md)):

- `POLYGON_NatureBiomes_MeadowForest`
- `POLYGON_NatureBiomes_AlpineMountain`
- `POLYGON_NatureBiomes_AridDesert`

The three packs share names (each has its own `SM_Env_Rock_01`), so the
script loads every model as `Pack/Name`:
`models.load("POLYGON_NatureBiomes_AridDesert/SM_Env_Rock_01")`. Without a
pack the land, its paint and the grass are still there, and the log says
which pack is missing.

## The rendering modes side by side

`tools/compare_rendering.py` flies the same path through each biome once per
rendering mode, by day (the sun at 11:00) and by night (the moon at 23:00),
with the living sky's clouds drifting their shadows over the land:

| Mode | What draws the light |
|---|---|
| `shadow_map` | Shadow maps only: no rays, no GI (the cheapest) |
| `probes_gi` | Shadow maps, live light probes over the whole land (8 m apart), screen-space GI |
| `hw_khy` | Ray query: shadow rays past the shadow map's reach, ray-traced reflections |
| `hw_classic` | Ray query: a shadow ray for every pixel, ray-traced reflections |
| `sw_khy`, `sw_classic` | The same shadows from the compute BVH (ENG-F86), for GPUs without ray query; reflections stay screen-space |

Each run is its own process at a fixed 1/60 s a frame, so the three pictures
of a run show the same moments in every mode. The numbers are the frame's
own time and the GPU's (median, p95, mean, worst, from the flight's second
second on) and the slowest GPU passes, in `compare-out/results.md` and
`results.json`, with the size it really drew at. By default it runs inside
its own Xvfb (no window on the desktop); a driver that can't present there
(RADV) falls back to software, so on such a desktop use
`--display desktop`, and on Hyprland `--workspace 7` too (the window floats
at `--window`'s size on that workspace, unfocused):

```sh
cmake --build build --target biomes
tools/compare_rendering.py --quick          # the meadow, 8 s flights, about 2 minutes
tools/compare_rendering.py                  # 3 biomes x 2 lights x 6 modes
tools/compare_rendering.py --biomes 1,2 --view river   # the camera on a river's bank: the water in every mode
tools/compare_rendering.py --display desktop --workspace 7   # RADV on Hyprland
```

The script reads its switches with `khy.option` (`KHY_OPTION_BIOME`,
`_SECONDS`, `_HOUR`, `_WEATHER`, `_PROBES`, `_COMPARE`; docs/TEST_HARNESS.md),
so `KHY_OPTION_BIOME=2 ./build/bin/games/biomes` also starts in the alpine valley
and stays there.

Far trees (G464, off by default until the phone A/B): `KHY_OPTION_FARKIT=1` keeps the pack's trees only within
`KHY_OPTION_FARNEAR` metres (50) of the flight's path and grows the rest as the engine's own low-poly trees
(`terrain.treeKit`, at most `KHY_OPTION_FARTRIS` triangles each, 800), one per pack tree on its seed, as tall and wide as it,
in the pack's colours (`KHY_OPTION_FARLEAVES=r,g,b` overrides the leaves in every biome), lit by
`KHY_OPTION_FARLIGHT` (default 2) and mixed `KHY_OPTION_FARHAZE` (default 0.25) towards the biome's haze colour, so
the solid kit crowns read as hazy as the pack's open ones (G464 round 3; `FARLIGHT=1 FARHAZE=0` is round 2). The log says
"biomes: far trees (G464): ..." with how many of each.
