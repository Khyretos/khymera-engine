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
tools/coverage/report.py build-cov --demo kke_demo --seconds 20   # also a game, headless (needs a display)
tools/coverage/report.py build-cov --no-run    # report what earlier runs left
```

The report is about the engine's own code. Tests, tools, games and `external/` are left out, because they are not what the tests test.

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

## Where it stands (2026-11-07)

The run below used clang 18, a Debug build and `kke_tests` only, in the cloud with no GPU. It covered 602 engine source files.

| part | lines | covered |
|---|---|---|
| logic | 84,687 | **88.7%** |
| GPU code | 18,791 | 10.2% |
| game modules | 22,226 | 2.3% |
| **all** | 125,704 | **61.7%** (functions 64.4%, branches 54.2%) |

This is the second run, with the Lua checker added (its own files are 85-95% covered). The first run, before the checker, gave logic 88.7% and all 62.0%; GPU code read 13.0% there because more GL tests could run.

Of 2,282 tests, 3 failed in this build:

- **2 GL tests** (`GlShaderCross`): their shaders were not built, because only the `kke_tests` target was built. Build all targets.
- **`MpmWater.AnIceCubeKeepsItsShape`**: the lowest point came out at 0.0532 against a 0.05 limit, under clang at -O0. GCC builds pass it. The tolerance is tight for the compiler.

The biggest gaps in the logic part are in `gaps.csv`. These are the ones the next test rounds take first:

- `ScriptTerrain.cpp` (53%)
- `InputDevices.cpp` (51%)
- `ScriptTwoD.cpp` (82%)
- `ClothSystem.cpp` (85%)
- `StateMachine.cpp` (82%)
- `RigidWorld.cpp` (86%)
- `storage/ValkeyStore.cpp` (0%: it needs a Valkey server, so the test would start one)
- `CrashReporter.cpp` (33%)
- `SceneLoader.cpp` (36%)
- `net/RollbackOnline.cpp` (63%)
- `server/RunSender.cpp` (11%)
