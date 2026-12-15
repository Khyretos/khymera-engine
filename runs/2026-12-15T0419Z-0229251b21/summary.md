# Windows test: FAILED

- **Runner:** Kees's PC (native, lavapipe)
- **Vulkan device:** llvmpipe (LLVM 23.1.2, 256 bits)

## What failed

- 7 unit test(s) failed

## Unit tests

1356 tests, 7 failed, 0 errors.

- `Lights.EveryShaderCopyOfTheUboHasAllLights`
- `ButtonPrompts.EveryMappedGlyphIsInThePack`
- `ClimbMountains.TheTourLoadsInOrderWithoutProblems`
- `ClimbMountains.EveryMountainCanBeClimbedByTheBot`
- `ClimbMountains.TheRaceSetupCarriesTheMountainExactly`
- `ClimbProgress.FinishingAMountainOpensTheNext`
- `ClimbProgress.SavesAndLoadsAndRandomHasNoRecords`

## Demos (kke_benchmark)

| Demo | Status | FPS (CPU Vulkan) | Why |
|---|---|---|---|
| showcase_walk | ✅ ok | 3.8 | normal exit |
| showcase_stress | ✅ ok | 4.2 | normal exit |
| physics_demo | ✅ ok | 21.8 | normal exit |
| melt_demo | ✅ ok | 8.9 | normal exit |
| jiggle_demo | ✅ ok | 13.1 | normal exit |
| sea_demo | ✅ ok | 15.5 | normal exit |
| audio_demo | ✅ ok | 10.8 | normal exit |
| rmlui_demo | ✅ ok | 16.2 | normal exit |
| imgui_demo | ✅ ok | 25.1 | normal exit |
| sandbox | ✅ ok | 25.3 | normal exit |
| synty_demo | ✅ ok | 24.9 | normal exit |
| climb_race | ✅ ok | 8.3 | normal exit |
| flying_pileup | ✅ ok | 12.0 | normal exit |
| procedural_demo | ✅ ok | 9.7 | normal exit |
| cloth_stress | ✅ ok | 8.1 | normal exit |
| cloth_hair | ✅ ok | 0.1 | normal exit |
| cloth_tour | ✅ ok | 9.6 | normal exit |
| farm_demo | ✅ ok | 17.7 | normal exit |
| pet_companion | ✅ ok | 19.4 | normal exit |
| platoon | ✅ ok | 6.8 | normal exit |
| duel | ✅ ok | 10.7 | normal exit |
| goblin_horde | ✅ ok | 8.8 | normal exit |
| racing_pileup | ✅ ok | 5.3 | normal exit |
| tennis_singles | ✅ ok | 2.9 | normal exit |
| tennis_doubles | ✅ ok | 2.8 | normal exit |
| cookbook | ✅ ok | 15.6 | normal exit |

Frame rates come from lavapipe (Vulkan on the CPU): they show a demo runs, not how fast a real GPU would be.
