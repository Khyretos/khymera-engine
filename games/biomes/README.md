# Biomes: three landscapes on the engine's terrain

A camera flies through three landscapes, one after another:

| Key | Biome | Made of |
|---|---|---|
| 1 | **Meadow forest** | rolling hills worn by rain, a river, birches, meadow and fruit trees, bushes, wildflowers, mushrooms, grass |
| 2 | **Alpine valley** | ridged mountains, snow above 75 % of the relief, scree, a lake in the lowest hollow, pines up to the tree line |
| 3 | **Arid desert** | sharp ridges and canyons, red rock on the slopes, sand, hardpan where it is wetter, a sulphur spring, cacti, dead trees, a rock arch |

Space holds the current biome: its flight plays again instead of moving on.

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

## Run it

```sh
cmake --build build --target biomes
./build/bin/biomes
tools/check_game biomes --frames 900 --shots 450:meadow.png --headless
```

## Not yet

- The water is the pack's water plane in the alpine lake. The engine's own
  water (sea_demo's ocean, MPM water) has no Lua API yet, and rivers have no
  surface.
- The comparison of every rendering mode (shadow maps, KKE and classic ray
  shadows, software rays, GI, reflections) with frame times and pictures,
  which F87 asks for. It needs the software ray tracer (ENG-F86) first, and
  the RX 9070 XT rather than lavapipe for numbers worth comparing.
