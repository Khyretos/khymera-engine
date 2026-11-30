# demos

One small program per engine feature. Each folder has a README that says
what you see and which keys to press; the build puts the programs in
`bin/demos/`, so `./khy demo cloth` starts `bin/demos/cloth_demo`.

| Demo | Feature |
|---|---|
| `anim_demo/` | Animation tools side by side |
| `audio_demo/` | Ten listening stations, one per sound feature |
| `cloth_demo/` | Cloth and other soft, thin things |
| `crowd_demo/` | Thousands of people living in a small town |
| `destruction_demo/` | Breaking things the way they really break |
| `dungeon_demo/` | A dungeon in the dark, lit by the torch you carry |
| `farm_demo/` | Animals that live their own lives (you are the dog) |
| `flying_demo/` | Stunt planes |
| `imgui_demo/` | Dear ImGui panels |
| `jiggle_demo/` | Secondary motion: lag, overshoot, settle |
| `physics_theory/` | Contact theory side by side: one wrap, convex pieces, real faces |
| `melt_demo/` | Lava melting a block |
| `particles_demo/` | Every particle effect |
| `physics_demo/` | Soft and breakable objects (AMD FEMFX) |
| `procedural_demo/` | Creatures with no animation clips |
| `rmlui_demo/` | Real game screens in RmlUi |
| `sea_demo/` | Ships on an open sea |
| `two_d_demo/` | The 2D toolkit (Lua only: `starter_game` runs it, see its README) |
| `unity_import_demo/` | Unity Asset Store packs as the engine reads them |
| `ragdoll_demo/` | Seven scenes of a powered ragdoll: stairs, a blast, a wall, hits, a ramp, eight bodies, and getting up from the back and the belly |
| `walk_demo/` | A walk where the body reacts to the world: dunes, stairs, a tight hallway, a narrow wall, a bell to reach, a lantern to pick up |
| `voxel_demo/` | Voxel worlds you dig and build in: a hill with caves in a hole cut in the terrain, a sharp stone ruin, a block plot, and the same hill at 0.5 m and 0.25 m with what each costs |
| `worlds_demo/` | Every way the engine builds worlds, one scene per algorithm with small demos in each: terrain, voxels, marching cubes, dual contouring, far land, WFC tiles and samples, dual-grid kits, dungeons, the city grammar, deformable zones; each scene's Lua is its docs example |
| `wfc_demo/` | Wave Function Collapse builds a dungeon and a town block from Synty pieces while you watch, then you walk in it |
| `water_demo/` | Water breaking out of a tank |

Every demo shows its own feature and all the engine's systems
([docs/DEMO_COVERAGE.md](../docs/DEMO_COVERAGE.md)). Games are in
[games/](../games/README.md); the whole map is
[docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
