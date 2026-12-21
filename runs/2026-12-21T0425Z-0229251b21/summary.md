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
| showcase_walk | ✅ ok | 2.7 | normal exit |
| showcase_stress | ✅ ok | 3.0 | normal exit |
| physics_demo | ✅ ok | 16.2 | normal exit |
| melt_demo | ✅ ok | 8.1 | normal exit |
| jiggle_demo | ✅ ok | 12.2 | normal exit |
| sea_demo | ✅ ok | 13.0 | normal exit |
| audio_demo | ✅ ok | 8.2 | normal exit |
| rmlui_demo | ✅ ok | 13.2 | normal exit |
| imgui_demo | ✅ ok | 18.7 | normal exit |
| sandbox | ✅ ok | 22.1 | normal exit |
| synty_demo | ✅ ok | 18.4 | normal exit |
| climb_race | ✅ ok | 6.6 | normal exit |
| flying_pileup | ✅ ok | 10.2 | normal exit |
| procedural_demo | ✅ ok | 6.5 | normal exit |
| cloth_stress | ✅ ok | 4.7 | normal exit |
| cloth_hair | ✅ ok | 0.1 | normal exit |
| cloth_tour | ✅ ok | 5.1 | normal exit |
| farm_demo | ✅ ok | 10.4 | normal exit |
| pet_companion | ✅ ok | 12.8 | normal exit |
| platoon | ✅ ok | 3.8 | normal exit |
| duel | ✅ ok | 6.5 | normal exit |
| goblin_horde | ✅ ok | 6.6 | normal exit |
| racing_pileup | ✅ ok | 3.8 | normal exit |
| tennis_singles | ✅ ok | 2.0 | normal exit |
| tennis_doubles | ✅ ok | 2.1 | normal exit |
| cookbook | ✅ ok | 10.2 | normal exit |

Frame rates come from lavapipe (Vulkan on the CPU): they show a demo runs, not how fast a real GPU would be.
