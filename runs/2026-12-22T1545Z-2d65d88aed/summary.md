# Windows test: FAILED

- **Runner:** Kees's PC (native, lavapipe)
- **Vulkan device:** llvmpipe (LLVM 23.1.2, 256 bits)

## What failed

- 14 unit test(s) failed
- 1 benchmark run(s) did not finish cleanly

## Unit tests

5508 tests, 14 failed, 0 errors.

- `Lightmap.TheBakeIsWrittenAsARadianceHdrFile`
- `GlShaderCross.SetsAndBindingsBecomeNames`
- `GlShaderCross.StorageBuffersAreRefusedOnTheGlTier`
- `GlShaderCross.FragmentConstantsAreSet`
- `GlShaderCross.NoGlTierShaderHoldsAFunctionThatDoesNothing`
- `AssetWarnings.ReportedOnceKeptInOrderAndClearable`
- `UpscalerPlugins.AShimDroppedInIsFoundAndNamed`
- `UpscalerPlugins.WrongAbiAndNoVulkanAndNotALibraryAreSkippedWithAReason`
- `Contexts/GlDraw.LogoQuadsLandWhereVulkanPutsThem/Gl33`
- `Contexts/GlDraw.LogoQuadsLandWhereVulkanPutsThem/Gles30`
- `Contexts/GlDraw.TexturedTextQuadSamplesItsTexture/Gl33`
- `Contexts/GlDraw.TexturedTextQuadSamplesItsTexture/Gles30`
- `Contexts/GlDraw.GlTierLitShadersLinkWithinSixteenTextureUnits/Gl33`
- `Contexts/GlDraw.GlTierLitShadersLinkWithinSixteenTextureUnits/Gles30`

## Demos (khy_benchmark)

| Demo | Status | FPS (CPU Vulkan) | Why |
|---|---|---|---|
| showcase_walk | ✅ ok | 13.6 | normal exit |
| showcase_stress | ✅ ok | 14.6 | normal exit |
| physics_bench | ✅ ok | 32.7 | normal exit |
| melt_demo | ✅ ok | 18.2 | normal exit |
| jiggle_demo | ✅ ok | 23.4 | normal exit |
| water_demo | ✅ ok | 7.1 | normal exit |
| sea_demo | ✅ ok | 27.4 | normal exit |
| audio_demo | ✅ ok | 14.1 | normal exit |
| sandbox | ✅ ok | 14.5 | normal exit |
| climb_race | ✅ ok | 12.1 | normal exit |
| flying_pileup | ✅ ok | 12.0 | normal exit |
| procedural_demo | ✅ ok | 15.8 | normal exit |
| cloth_stress | ✅ ok | 7.4 | normal exit |
| cloth_hair | ✅ ok | 0.1 | normal exit |
| cloth_tour | ✅ ok | 6.1 | normal exit |
| farm_demo | ✅ ok | 9.4 | normal exit |
| pet_companion | ✅ ok | 17.9 | normal exit |
| platoon | ✅ ok | 18.9 | normal exit |
| duel | ✅ ok | 16.9 | normal exit |
| goblin_horde | ✅ ok | 18.1 | normal exit |
| racing_pileup | ✅ ok | 5.0 | normal exit |
| tennis_singles | ✅ ok | 7.9 | normal exit |
| tennis_doubles | ✅ ok | 8.2 | normal exit |
| cookbook | ✅ ok | 14.8 | normal exit |
| walk_demo | ✅ ok | 8.1 | normal exit |
| wfc_demo | ✅ ok | 15.1 | normal exit |
| voxel_demo | ✅ ok | 10.9 | normal exit |
| worlds_demo | ❌ crashed | 15.2 | exited with code 3 (0x00000003) |

Frame rates come from lavapipe (Vulkan on the CPU): they show a demo runs, not how fast a real GPU would be.
