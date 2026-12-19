# Voxels: caves, ledges and ground you dig

Voxel worlds ([docs/VOXELS.md](../../docs/VOXELS.md), task 164) in a
heightfield land. The terrain stays the land; voxels fill the places it
can't. Five worlds:

- **A hill** with caves, ledges and a cave room with a campfire, in a round
  hole cut in the terrain. Its ground follows the terrain's own heights, so
  the two meet. A ramp goes down into the room. Marching cubes (smooth).
  You can dig and build anywhere on it.
- **A ruin** of cut stone walls, pillars and a doorway. Dual contouring
  (sharp) keeps the corners. It isn't marked deformable, so it stays as
  built: a dig there says so.
- **A block plot**: the same kind of field drawn as greedy-meshed cubes.
- **The same small hill twice**, 0.5 m cells and 0.25 m cells side by side.
  A dig on one is made on the other too, so you see the same hole at both
  sizes, and the panel shows what each costs (fill and mesh time, memory,
  triangles, the last dig).

Every world is made at the start on worker threads (the panel shows how
far); after that only digs and builds change it, and only the chunks a dig
touched are meshed again. A dig throws crumbs (physics balls), dust and a
rumble, and plays the material's sound from the sound library. Around it
the rest of the engine: the player with its animations, a mood with clouds,
weather and a clock, ground mist, POLYGON Nature trees and rocks, a brazier
with fire and torchlight in the cave, ambience that turns to cave drips
when there is ground over your head, and music.

## Run it

```bash
cd build/bin
./khy demo voxel
KHY_ASSETS_DIR=~/Synty ./khy demo voxel    # POLYGON Nature trees and rocks, when not in assets/synty
KHY_OPTION_STATION=compare ./khy demo voxel
```

Options (developer builds): `TOUR=1` (a camera tour with digs, mesher swaps
and the comparison, for videos; the benchmark suite uses it),
`STATION=hill|cave|ruin|blocks|compare`, `CELL=<m>` (the hill's cell size,
0.5 by default), `MESHER=smooth|sharp|nets|blocks` (the hill's),
`DIGBENCH=<n>` (n digs on the hill once it is ready, then the log says what
a dig costs), `NOTREES=1`, `VIEW=overview|hill|top|cave|tunnel|ruin|blocks|compare`
(holds the camera on one shot, for stills).

## Controls

The controls every demo shares (`docs/INPUT.md` "Demo controls"); the bar
at the bottom shows what each button does now.

| What | Controller | Keyboard and mouse |
|---|---|---|
| walk, camera, sprint, jump | left stick, right stick, click left stick, A | WASD, mouse, Shift, Space |
| use the tool where you look (hold to keep digging) | R2 | left click |
| build with the picked material | X | F |
| pick the material | d-pad right / left | X or Q / Z |
| dig ball, dig cube, smooth, paint | | 1, 2, 3, 4 |
| swap the mesher of the world you look at | Y | E |
| the next / previous place | RB / LB | Tab / ` |
| make every world again, without the digs | hold Y | R |

The editor (F2), View, Voxels shows every world's cost and changes every
setting while it runs: the mesher, the cell size, seed, caves, ledges,
layers and colours (Regenerate keeps your digs), and Copy as Lua.

## How to make one like it

1. Decide where the heightfield can't do it: a cave, a cliff with ledges,
   a plot to dig. Make the voxel world only there.
2. `voxel.create{ pos, size, ground = "terrain", caves, overhang, round,
   deformable = true }` and `terrain.hole(centre, radius)` a little smaller
   than the world, so the voxels show through and the edge stays under
   the terrain (`sink`).
3. Carve rooms and doorways with `blocks = { { min, max, carve = true } }`;
   add cut stone with solid blocks and `mesher = "sharp"`.
4. `voxel.ray` from the camera, then `voxel.dig` / `voxel.build`, and play
   `voxel.sound(w, material)`.

Without the Synty packs or the sound library the demo still runs: plain
shapes and no sounds, and the log lists what is missing.

## Weak GPUs (task 205)

On the GL tier (`KHY_RENDERER=gl`, a PC without Vulkan) the textured ground is
most of the frame: the terrain and the voxel ground blend their layers in every
pixel. Two developer switches time the cheaper looks, any game:

- `KHY_GL_ANISOTROPY=<1..16>`: at most that much anisotropic filtering on GL
  (default 8; 1 = none).
- `KHY_TERRAIN_LOOK=cheap` (from above only, no detiling, no height blend) or
  `flat` (vertex colours, no textures).

Cloud (llvmpipe, 1024x576, ms a frame): 283 as it is, 247 with filtering 1,
267 cheap, 213 flat. The picture with filtering 1 differs from the default in
431 pixels at the start view. The defaults wait for the Intel HD 4600 numbers.
