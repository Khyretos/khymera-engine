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
| showcase_walk | ✅ ok | 3.6 | normal exit |
| showcase_stress | ✅ ok | 3.7 | normal exit |
| physics_demo | ✅ ok | 22.2 | normal exit |
| melt_demo | ✅ ok | 8.9 | normal exit |
| jiggle_demo | ✅ ok | 13.5 | normal exit |
| sea_demo | ✅ ok | 17.1 | normal exit |
| audio_demo | ✅ ok | 10.8 | normal exit |
| rmlui_demo | ✅ ok | 17.6 | normal exit |
| imgui_demo | ✅ ok | 24.7 | normal exit |
| sandbox | ✅ ok | 24.8 | normal exit |
| synty_demo | ✅ ok | 24.8 | normal exit |
| climb_race | ✅ ok | 8.5 | normal exit |
| flying_pileup | ✅ ok | 11.4 | normal exit |
| procedural_demo | ✅ ok | 9.4 | normal exit |
| cloth_stress | ✅ ok | 8.1 | normal exit |
| cloth_hair | ✅ ok | 0.1 | normal exit |
| cloth_tour | ✅ ok | 9.5 | normal exit |
| farm_demo | ✅ ok | 17.5 | normal exit |
| pet_companion | ✅ ok | 20.4 | normal exit |
| platoon | ✅ ok | 6.8 | normal exit |
| duel | ✅ ok | 10.9 | normal exit |
| goblin_horde | ✅ ok | 8.7 | normal exit |
| racing_pileup | ✅ ok | 5.3 | normal exit |
| tennis_singles | ✅ ok | 2.9 | normal exit |
| tennis_doubles | ✅ ok | 2.8 | normal exit |
| cookbook | ✅ ok | 16.2 | normal exit |

Frame rates come from lavapipe (Vulkan on the CPU): they show a demo runs, not how fast a real GPU would be.
