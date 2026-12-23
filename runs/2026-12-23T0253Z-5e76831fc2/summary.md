# Windows test: FAILED

- **Runner:** Kees's PC (native, lavapipe)
- **Vulkan device:** llvmpipe (LLVM 23.1.2, 256 bits)

## What failed

- 1 benchmark run(s) did not finish cleanly

## Unit tests

5508 tests, 0 failed, 0 errors.

## Demos (khy_benchmark)

| Demo | Status | FPS (CPU Vulkan) | Why |
|---|---|---|---|
| showcase_walk | ✅ ok | 14.2 | normal exit |
| showcase_stress | ✅ ok | 15.1 | normal exit |
| physics_bench | ✅ ok | 32.8 | normal exit |
| melt_demo | ✅ ok | 18.3 | normal exit |
| jiggle_demo | ✅ ok | 24.2 | normal exit |
| water_demo | ✅ ok | 7.0 | normal exit |
| sea_demo | ✅ ok | 28.1 | normal exit |
| audio_demo | ✅ ok | 24.1 | normal exit |
| sandbox | ✅ ok | 23.8 | normal exit |
| climb_race | ✅ ok | 15.7 | normal exit |
| flying_pileup | ✅ ok | 16.5 | normal exit |
| procedural_demo | ✅ ok | 21.8 | normal exit |
| cloth_stress | ✅ ok | 19.8 | normal exit |
| cloth_hair | ✅ ok | 0.3 | normal exit |
| cloth_tour | ✅ ok | 20.6 | normal exit |
| farm_demo | ✅ ok | 13.8 | normal exit |
| pet_companion | ✅ ok | 24.3 | normal exit |
| platoon | ✅ ok | 24.0 | normal exit |
| duel | ✅ ok | 19.4 | normal exit |
| goblin_horde | ✅ ok | 20.9 | normal exit |
| racing_pileup | ✅ ok | 4.9 | normal exit |
| tennis_singles | ✅ ok | 14.2 | normal exit |
| tennis_doubles | ✅ ok | 14.0 | normal exit |
| cookbook | ✅ ok | 23.8 | normal exit |
| walk_demo | ❌ crashed | 13.8 | exited with code 3 (0x00000003) |
| wfc_demo | ✅ ok | 22.1 | normal exit |
| voxel_demo | ✅ ok | 13.4 | normal exit |
| worlds_demo | ✅ ok | 22.0 | normal exit |

Frame rates come from lavapipe (Vulkan on the CPU): they show a demo runs, not how fast a real GPU would be.
