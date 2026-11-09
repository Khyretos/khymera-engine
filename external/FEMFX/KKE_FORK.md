# KKE's FEMFX fork

AMD FEMFX is vendored here and is **our fork**: part of the Kreative
Kompas Engine, shaped to what KKE needs. Changes are welcome; every one
is listed here and marked `KKE addition` / `KKE change` in the source,
so an upstream diff stays easy to read.

| Change | Files | Why |
|---|---|---|
| Always `-O2`, even in Debug builds | `CMakeLists.txt` | Dense SIMD solver: -O0 made one glass break 200-400 ms/step (BUGS.md BUG-029). |
| `FmIsTetMeshSleeping()` | `inc/AMD_FEMFX.h`, `src/Simulation/FEMFXTetMesh.cpp` | Renderer skips sleeping objects (BUG-028). |
| Intrinsics through `inc/Vectormath/kke_simd.h`: the compiler's own headers on x86, SIMDe (external/simde) elsewhere; `FmCountSetBits` uses `__builtin_popcount` off MSVC | `inc/Vectormath/{kke_simd,simd_utils,simd_float,soa_float,sse_mathfun,avx_mathfun}.h`, `src/Common/FEMFXCommonInternal.h`, `CMakeLists.txt` | FEMFX on arm64 phones (ENG-G11). `-DKKE_FEMFX_FORCE_SIMDE` uses SIMDe on x86 too, to compare. |
| `FmGetTetMaxStress()` + `FmTetFractureMaterialParams::lastMaxStress` | `inc/AMD_FEMFX.h`, `src/Simulation/FEMFXTetMesh.{h,cpp}`, `src/Simulation/FEMFXUpdateTetState.cpp` | The per-tet stress FEMFX compares against the fracture threshold was computed and thrown away. KKE arms fracture *relative to each tet's settled stress* so props don't break under their own weight (BUG-043, `PhysicsModule::TetSpawnOptions::armFractureAfterSeconds`). |
| `FmGetSceneStepStageTimes()`: when each stage of the last step ended (hand-over, components, implicit step, contacts, wake, islands, solve, return) and what was awake | `inc/AMD_FEMFX.h`, `src/Scene/FEMFXScene.h`, `src/Simulation/FEMFXSimulate.cpp` | Profiler zones and benchmark parts for the step (task PF2c): a stage's cost and the task system's hand-over latency, without FEMFX's Windows-only `FM_TIMINGS`. |
| `FmComputeBoxAabb()`: per-axis box extent (sum of the rotated half sizes, plus spin over the step) instead of the enclosing sphere (upstream had `TODO: tighter fit`) | `src/PrimitiveCollision/FEMFXBoxCcd.cpp` | A tennis court's 40 m thin invisible wall reached 20 m out on every axis and paired with every ball and racket: contacts were 14.5 of an 18.5 ms step (task PF2c). Test `FemfxScene.AThinWallOnlyPairsWithWhatIsNearIt`. |
| Islands of only still kinematic bodies may sleep (`numFixedPoints == numRigidBodiesConnected`, no tet meshes) | `src/ConstraintSolver/FEMFXConstraintSolver.cpp` | Upstream wanted 3 fixed points, so a lone kinematic box never slept: 120 court boxes made 131 islands a step, now 11 (task PF2c). A mesh touching it still wakes it. Test `FemfxScene.AStillWallSleepsAndAMeshComingAtItWakesItAndStops`. |

Candidates for future changes (see OPTIMIZATION.md backlog): sleep
thresholds tuned for debris, per-tet stress relative to rest built in,
contact reports for impact sounds/effects.
