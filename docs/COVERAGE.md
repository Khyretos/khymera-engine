# Test coverage

Coverage tells you which engine lines, functions and branches the tests run. The measure uses clang's source-based coverage, which only instruments this project's own code, so third-party libraries stay fast and stay out of the report.

## Measuring

```sh
cmake -B build-cov -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
      -DKKE_ENABLE_COVERAGE=ON -DKKE_COVERAGE_TOOL=llvm
cmake --build build-cov                        # all targets: the GL tests need the shaders
tools/coverage/report.py build-cov             # runs kke_tests, prints the totals
tools/coverage/report.py build-cov --html cov/ # and a page per file, every line counted
tools/coverage/report.py build-cov --scenes tools/coverage/scenes.txt   # every game, demo and render mode in the list
tools/coverage/report.py build-cov --demo kke_demo --seconds 20   # also a game, headless (needs a display)
tools/coverage/report.py build-cov --no-run    # report what earlier runs left
```

The report is about the engine's own code. Tests, tools, games and `third_party/` are left out, because they are not what the tests test.

It writes these files to `build-cov/coverage/`:

| file | what |
|---|---|
| `totals.txt` | lines, functions, branches, regions, and lines per part (logic, gpu, modules) |
| `summary.txt` | llvm-cov's table, one row per file |
| `files.csv` | per file: lines, functions, branches and regions, each counted and covered |
| `gaps.csv` | the same rows, with the most lines no test runs first: the work list |

`report.py` exits with 1 if a test failed. The numbers still count everything that ran.

The old gcov build is still there for GCC (`-DKKE_COVERAGE_TOOL=gcov`, the default with `KKE_ENABLE_COVERAGE=ON`).

The tools are `llvm-profdata` and `llvm-cov`, which come with clang (Apache-2.0 with LLVM exception, FOSS). On Ubuntu, `libclang-rt-18-dev` provides the profile runtime.

## Reading the numbers

The engine's code falls into three parts, and unit tests reach them very differently:

- **Logic**: physics, animation, AI, networking, scripting, the node graph, file formats, audio. This is pure C++ that `kke_tests` runs directly. This part should come close to full coverage, and a gap here is a missing test.
- **GPU code**: render passes, Vulkan, swap chain, upscalers, texture streaming. It needs a GPU (lavapipe is enough) and a window. Unit tests reach the GL device and a few passes. The rest is covered by running games with `--demo`, and by the image comparisons in `tools/check_game` (docs/TEST_HARNESS.md).
- **Game modules**: `engine/src/modules/*` and `Application.cpp`. These run only inside a running game: the Lua bindings, the model, UI and audio modules. They are covered by `--demo` runs and by `tools/check_game` scripts.

Report each part on its own, so a GPU pass at 0% doesn't hide a physics file at 60%.

## Where it stands (2026-11-07, second round)

The run below used clang 18, a Debug build and `kke_tests` with the shaders built, in the cloud with no GPU, and a Valkey-compatible server on this machine (`KKE_TEST_VALKEY`, see "Servers" below). It covered 605 engine source files.

| part | lines | covered | first round |
|---|---|---|---|
| logic | 84,687 | **90.3%** | 88.7% |
| GPU code | 18,791 | 10.3% | 10.2% |
| game modules | 22,226 | 2.3% | 2.3% |
| **all** | 125,704 | **62.8%** (functions 65.4%, branches 55.4%) | 61.7% |

Of 2,328 tests, 2,303 passed, 24 were skipped (art packs that aren't in the repository, and PostgreSQL) and 1 failed: `MpmWater.AnIceCubeKeepsItsShape`. Its lowest point came out at 0.0532 against a 0.05 limit, under clang at -O0; GCC builds pass it.

The second round's tests, file by file:

| file | before | now | what the tests do |
|---|---|---|---|
| `InputDevices.cpp` | 51% | 90% | SDL events and virtual joysticks: keys, mice, wheels, rebinding capture, pads joining and leaving, aliases, twin swaps, replay tapes |
| `server/RunSender.cpp` | 11% | 92% | a real UDP server with a verified board: verified, rejected, refused, wrong game, cancel, time-out |
| `storage/ValkeyStore.cpp` | 0% | 65% | the store tests against a Valkey server, when one is named |
| `ScriptTerrain.cpp` | 53% | 72% | with a physics world: collision after edits, holes, save and load, erosion, rivers, biomes, water, streaming |
| `StateMachine.cpp` | 82% | 94% | every JSON mistake and every `finalize()` error |
| `RigidWorld2D.cpp` | 72% | 89% | every `twod` rigid body, joint, sensor and force call from Lua |
| `ScriptTwoD.cpp` | 82% | 89% | the same |

What is still open in the logic part, and why:

- `ScriptTerrain.cpp` (72%): the rest draws (chunk meshes, the textured look) or needs the models module (`terrain.scatter`, `terrain.grass`). A game run covers it.
- `CrashReporter.cpp` (33%): its crash handlers are tested, in child processes that really crash (`fork`, then a bad pointer, an abort, an uncaught exception). A process killed by a signal never writes its coverage profile, so those lines read 0 though they run.
- `SceneLoader.cpp` (36%): it needs the models module, so it is covered by running a scene in a game.
- `net/RollbackOnline.cpp` (63%), `ClothSystem.cpp` (85%), `RigidWorld.cpp` (86%): next.

## With the games playing

Unit tests can't start the whole engine, so the GPU code and the game modules stay low however good they are. A game run under coverage covers them. Lavapipe is enough (the cloud has no GPU and it worked there); a real GPU covers the paths lavapipe lacks.

```sh
cmake --build build-cov --target starter_game cookbook
tools/coverage/report.py build-cov --demo starter_game --recipes      # needs a display (Xvfb)
```

`--demo` plays a game for `--seconds` of fixed 60 Hz frames and lets it quit by itself (`KKE_QUIT_AT_FRAME`): a killed process never writes its counts. `--recipes` runs every cookbook recipe in the starter game (`tools/docs_site/run_recipes.py --recipes-only --seconds 45`, slow because the build is -O0).

The run on 2026-11-08 (cloud, lavapipe): the unit tests, one starter game run of 120 frames, and the 36 recipes.

| part | unit tests | + one game run | + the recipes |
|---|---|---|---|
| logic | 90.3% | 90.7% | 90.9% |
| GPU code | 10.3% | 35.5% | 42.7% |
| game modules | 2.3% | 33.5% | 39.4% |
| **all** | 62.8% | 72.3% | **74.5%** |

The recipes add little on top of the first game run, because they all play in the same game with the same renderer settings. The next gains are from other games (the cookbook game, the demos) and other render settings (each quality preset, each lighting mode, XR off and on). Biggest files still low: `Xr.cpp` (9%), `ParticleEffects.cpp` (26%), `ModelModule.cpp` (49%), `ScriptBindings.cpp` (50%), `Application.cpp` (51%).

## Servers

Two store backends need a server to test: Valkey (`KKE_TEST_VALKEY=valkey://host:port`) and PostgreSQL (`KKE_TEST_POSTGRES=postgresql://...`). Without the variable those tests are skipped, not failed. A throwaway local Valkey or Redis server is enough: `redis-server --bind 127.0.0.1 --port <port> --save ""`.

## More scenes (2026-11-26)

`tools/coverage/scenes.txt` lists the runs: each game and demo as it starts, `kke_demo` under five targets and tiers, render-pass switches, five destruction tool runs and the dungeon. `tools/coverage/run_scenes.py BUILD --jobs 3` plays them (it also works with the gcov build in CI); `report.py --scenes FILE` does the same for the llvm build.

Measured on the llvm coverage build, software Vulkan (lavapipe), unit tests without Cloth, Demolition, Wildlife, Voxels and BodyMeasure suites, plus the scenes at 2 seconds each:

| Part | Unit tests only | With scenes |
| --- | --- | --- |
| GPU | 11.8% of 23873 lines | 70.5% of 23890 |
| Game modules | 2.5% of 75274 lines | 29.3% of 76443 |
| Logic | 86.4% of 154650 lines | 89.8% of 156717 |
| All lines | 54.5% | 70.0% |

(Measured on b62 with the editor runs below; the "unit tests only" column is the first run on b56. Between the two the source changed, so the line counts differ a little.)

These are not comparable with the older 74.5% figure: the parts are counted differently now (far more files), and the slow unit suites were skipped here, so logic reads lower than before. Game modules stay low because most of their code is Lua binding paths that need scripted play, not just starting up.

The seven heavy programs (walk_demo, cloth_demo, water_demo, voxel_demo, character_creator, chaos_buddies, crowd_demo with 5 cameras) run in a short mode at the end of the scenes file: a 640x360 window, `KKE_TARGET=software-gpu` and 30 frames. 56 runs in all. A run that still goes past its time limit gets SIGTERM, and a coverage build writes its counters first (`kke::installCoverageFlush`, `engine/src/CoverageFlush.cpp`: a weak reference to clang's `__llvm_profile_write_file`, so it does nothing in any other build). character_creator is such a run: it is cut short and its counters are kept. Before this a killed run wrote nothing.

The first run of chaos_buddies in this mode found a bug: `RigidWorld::staticTriangles` (the nav build) asked a compound static body, such as a level wall made of parts, for its triangles directly, which Jolt refuses (an assert in a debug build, undefined otherwise). It now splits the body into its parts first (test `RigidWorld.StaticTrianglesOfACompoundBodyAreItsPartsTriangles`).

### The editor in coverage

Most of what the game modules left uncovered was the editor's own panels (`Editor*Ui.cpp`: 0% in the first two measurements), because the editor was never open in a coverage run. The editor runs inside any game with `KKE_EDITOR=1`, and `KKE_EDITOR_RUN=<frame>:<command>,...` opens its workspaces and panels (docs/EDITOR.md), so `scenes.txt` now has ten editor runs in the starter game: one for each workspace (code, scene, graph, procedural, animation, assets, ui), the settings and files side bars, the clip viewer on the Player, and a selection. They are 1280x720, 90 frames, about 25 s each on the llvm build. Game modules went from 22.0% to 29.3%. More panels (the Look, Watch, Level, Machine, Builder views, the Inspector) need their own `KKE_EDITOR_*` switches or `KKE_EDITOR_RUN` commands: the next gain is adding a run for each.

One unit test fails on this build that is not a timing test: `DungeonPlaythrough.EveryRoomsChallengeCanBeDoneAndItsBarsOpen` ("easy seed 3: bars:6 never opened"). The four that fail at -O0 on timing (MpmWater.AnIceCubeKeepsItsShape, RigidBreakables.ABallCutsTheWallWhereItHits, ImpactFracture.ShardsAreSmallAtTheHitAndGrowAwayFromIt, PlayerGestures.CostPerFrame) are as before.
