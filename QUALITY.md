# Code quality checks

Every check the engine runs on its own code, what each one catches, and where it runs. The editor is built on the same checks: its squiggles, tooltips, autocomplete and Examples page read what these tools produce, so a gap here is a gap in the editor.

| check | catches | command | runs in |
|---|---|---|---|
| Compiler warnings | the usual C++ slips | `-Wall -Wextra`, `-Werror` in CI (`KHY_WARNINGS_AS_ERRORS=ON`) | every build |
| Strict warnings | shadowed names, missing `override`, fall-through, unreachable code, maybe-uninitialised values | `tools/quality/strict_warnings.py build` | CI's `changed-files` job over what changed since the last release; `strict-warnings` over everything before a release |
| Static analysis | bugs a compiler can't see: null dereferences, use after move, wrong rounding, overflow before a widening cast, slow copies | `tools/quality/clang_tidy_part.py build` (the checks are in `.clang-tidy`; headers included) | the same `changed-files` job; the `clang-tidy` jobs over everything, in parts, before a release |
| Sync validation | a missing Vulkan barrier (invisible on PCs, garbage on phone GPUs) | the validation layer in the smoke runs; `khy_sync_canary` proves it runs | CI (smoke tests); by hand on a PC ([below](#sync-validation)) |
| The GL tier | a Vulkan-only path reached on a PC with no Vulkan driver | every demo with `KHY_RENDERER=gl` | CI (smoke tests) |
| Unit tests | wrong behaviour | `build/bin/tests/khy_tests` | every build |
| Coverage | code no test runs | `tools/coverage/report.py build-cov` ([COVERAGE.md](COVERAGE.md)) | CI's coverage job |
| Lua checker | script mistakes, endless loops, misspelled hooks and functions | `khy_lua_check --strict` ([LUA_CHECK.md](LUA_CHECK.md)) | CI, on the games, recipes and tutorials |
| API docs | an engine function without docs, a long tooltip, a documented return count that differs from the code | `tools/api_index/lua_index.py --strict --check` ([API_INDEX.md](API_INDEX.md)) | CI (`api-docs`) |
| Doc examples | an example in the API docs that misuses the API | `khy_tests --gtest_filter=LuaCheck.ApiDocExamplesUseTheApiRight` | every build |
| Examples page | a catalogue that fell behind the recipes | `tools/api_index/examples_index.py --check` ([EXAMPLES.md](EXAMPLES.md)) | CI (`api-docs`) |
| Starter kits in the editor download | a file a kit lists that the download leaves out; a kit New project cannot make or open for someone with only the download | `tools/packaging/check_kits_in_download.py <unpacked editor download>` (needs bwrap and Xvfb; look at its pictures) | **every batch, after packaging**, before the download is published |
| Input reaches the UI | a menu, a HUD button, a text field, a tool panel or the pause menu that hears no mouse, key, text or pad | `tools/ci/check_input_smoke.py` ([TEST_HARNESS.md](TEST_HARNESS.md)) | CI |
| Includes, dependencies, determinism | a missing `#include`, a library without its licence row, a clock read that breaks replays | `tools/ci/check_*.py` | CI |

## Where it stands (2026-11-08)

| check | result |
|---|---|
| Build warnings | 0 (clang 18 with `-Werror` in the cloud; soucouyant builds with its own compiler too) |
| Unit tests | 2,315 of 2,340 pass, 24 skipped (art packs not in the repository, PostgreSQL); 1 fails under clang -O0 only (`MpmWater.AnIceCubeKeepsItsShape`, a tolerance). Run them from `build/bin` or the repository root: a few tests read `assets/` from the working folder. |
| Coverage, unit tests only | logic 90.3%, all 62.8% |
| Coverage: unit tests (without the slowest suites) plus 66 headless game, editor and render-mode runs (`tools/coverage/scenes.txt`) | logic 89.8%, GPU 70.5%, game modules 29.3%, lines **70.0%** (measured 2026-11-26) |
| clang-tidy | **0** in all 804 engine, game, tool, test and benchmark files, with every finding an error. A few checks are off, each with a reason ("Checks that are off"). No `NOLINT` anywhere. |
| Strict warnings | **0** in all 819 files (it was 94). |
| GL tier | all 29 built demos start with `KHY_RENDERER=gl` |
| Lua checker | 49 shipped scripts: 0 errors, 0 warnings, 1 note |
| API docs | 551 of 551 functions and every hook described; 401 return counts checked against the code |

What the round fixed: three wrong API docs (twod camera, atlas and gravity give values back), two API doc examples that misused the API, `guard_states.lua` crashing in the starter game (it read `player.*` before the game had added it), a `std::optional` unwrapped and wrapped again twice, an unused string in the replay reader, the gzip header reader's loop that read and moved on in one expression, and a few copies where a move does.

## Strict warnings

`tools/quality/strict_warnings.py` compiles every engine, game, tool, test and benchmark source with the warnings below on top of the build's own, and counts what they find (never in `third_party/` or `_deps/`). It needs a clang build directory with `compile_commands.json`.

`-Wshadow`, `-Wshadow-uncaptured-local`, `-Wshadow-field-in-constructor`, `-Wimplicit-fallthrough`, `-Woverloaded-virtual`, `-Wnon-virtual-dtor`, `-Wsuggest-override`, `-Wformat=2`, `-Wnull-dereference`, `-Wextra-semi`, `-Wunreachable-code`, `-Wcast-qual`, `-Wrange-loop-analysis`, `-Wloop-analysis`, `-Wcomma`, `-Wconditional-uninitialized`, `-Wsometimes-uninitialized`, `-Wdeprecated`, `-Wmissing-noreturn`, `-Wunused-lambda-capture`, and the conversions: `-Wconversion`, `-Wsign-conversion`, `-Wdouble-promotion`, `-Wold-style-cast`.

The conversion flags found 1,020 places where a value changed type without the code saying so (an `int` index into a vector, a `float` made a `double` for `printf`). Each one now says so: a `static_cast` where the conversion is meant, `khy::toIndex` for an index, `khy::bytes(text)` (khy/Bytes.h) for a string's bytes.

The count is 0 and stays 0: CI fails on one.

The script checks only what the build directory compiles. FEMFX is off by default, so `PhysicsModule.cpp`, `physics_demo`, `khy_physics_lab` and `khy_physics_benchmark` are checked only in a build configured with `-DKHY_ENABLE_FEMFX=ON`; that build is at 0 too (930 files). A file that stops at a compile error is listed and fails the run, because clang gives up on it before it has looked for warnings and it would otherwise count as clean.

In code where speed matters, the conversion is written at the spot where it already happened (`tets[t][static_cast<size_t>(k)]` with `k` still an `int`), not by changing a variable's type: the compiler then produces the same machine code as before. `tools/quality/same_code.py build <files>` proves it: it compiles each file as it was at `HEAD` (or `--rev`) and as it is now, at `-O2` with the build's flags, and fails when the disassembly differs (`--compiler g++` for GCC).

## Static analysis

`.clang-tidy` at the root holds the checks. They are bug finders only, no style rules:

- `bugprone-*`: a cast that widens after the multiplication has already overflowed, `(x + 0.5)` cast to an integer (wrong for negative numbers), a value used after `std::move`, a return value that must not be dropped, a suspicious `memset`, and so on;
- `clang-analyzer-core.*`, `cplusplus.*`, dead stores, `malloc` misuse: the path-sensitive analyser that follows every branch;
- `performance-*`: copies that could be references, a `push_back` loop without `reserve`, string concatenation that allocates each time;
- a few `misc-*` checks: redundant expressions, a `const` that applies to the pointer and not the thing it points at.

Every check is on except the ones listed under "Checks that are off" below (the first was Kees's choice, 2026-11-08; the others were added with TD-1, 2026-11-22, each with its reason). Every finding is an error (`WarningsAsErrors: '*'`) and the count is 0. When a check flags code that is right, the code is rewritten so it says so, not silenced with a `NOLINT`; there are none. The shapes that came up most, and the way each one is written now:

| finding | written now as |
|---|---|
| an `int` sum cast to `size_t` as an index (`y * w + x`) | `khy::toIndex(y * w + x)` (khy/Index.h), which also asserts it isn't negative |
| a product widened after it was worked out (`n * 4` as a `size_t`) | `size_t{ n } * 4` |
| `std::optional` read after gtest's `ASSERT_TRUE` | `KHY_ASSERT_HAS_VALUE(x)` or `khy::test::must(x)` (tests/TestOptional.h) |
| a `std::optional` checked once at the top, then read with `->` all through a long function (the check loses the test after a loop) | bind it right after the test: `if (!loaded) return fail(err); const Mood& original = *loaded;` (Mood.cpp `saveMoodChanges`) |
| an optional inside an optional (`back->sunColor->r`) in a test | `KHY_ASSERT_HAS_VALUE(back->sunColor); const glm::vec3 sun = *back->sunColor;` |
| a timer counted down inside a condition | `khy::tickDown(timer, dt)` (khy/Timers.h) |
| strings joined with `+` | `khy::concat(...)`, `khy::append(out, ...)` (khy/Concat.h) |
| an enum the size of an `int` | `enum class X : uint8_t` |
| `class Texture;` in RmlUi's Types.h next to `khy::Texture` | include `<RmlUi/Core/Texture.h>` in the header that includes RmlUi |

Findings in headers count too, but only when the header filter matches the folder the tree is in: `.clang-tidy`'s own wants one named `khymera-engine*` or `engine`, so a run in `/src` said 0 over broken headers. The script makes the filter from the tree's own path.

Third-party code is never checked (the header filter and the file list leave out `third_party/` and `_deps/`). A header library's implementation (stb_image, stb_image_write, cgltf) is compiled in its own file in `engine/third_party_impl/` (outside `engine/src`, so not in the file list), so an engine file sees only its declarations: compiled inside an engine file, the analyser followed calls into the library and reported its error paths as the engine's.

```sh
tools/quality/clang_tidy_part.py build -j 8                    # every file, headers included
tools/quality/clang_tidy_part.py build -j 8 --changed          # only what changed since the last release
clang-tidy-18 -p build engine/src/Terrain.cpp                  # one file
```

It reads `compile_commands.json`, so any configured clang build directory works. It is slow (about 20 seconds a file at -O0; the analyser checks alone took an hour over all 804 files on 4 cores), so an ordinary CI run checks only what changed since the last release (`tools/quality/changed_sources.py` says which files), and a release run checks every file, in parts because a runner stops a job after 3 hours (image `khy-ci:3`, which adds clang-18 and clang-tidy-18).

### Checks that are off

Each one is off for a reason, also written at the top of `.clang-tidy`. A new check is only turned off with a reason here.

| check | why it is off |
|---|---|
| `bugprone-easily-swappable-parameters` | flags every function with two parameters of one type, `(x, y)` and `(width, height)` included. Kees chose to leave it out (2026-11-08). |
| `bugprone-signed-bitwise` | ints used as bit masks and flags, as SDL, Vulkan and the key tables do; it would need an unsigned type on every flag. |
| `bugprone-throwing-static-initialization` | a namespace-scope `std::string` or table that could run out of memory before `main`; the engine cannot start without them anyway. |
| `bugprone-random-generator-seed` | fixed seeds are on purpose: replays, world generation and tests must repeat exactly (docs/DETERMINISM.md). |
| `bugprone-invalid-enum-default-initialization` | every `VkFooInfo info{}` is flagged because Vulkan's flag enums have no zero value; zero-initialising the C structs is the Vulkan, Miniaudio, OpenXR and FidelityFX idiom. |
| `performance-enum-size` | asks every enum for the smallest base type; the key, button and flag enums use `int32_t` on purpose, to match SDL's numbers. |
| `bugprone-implicit-widening-of-multiplication-result` | `w * 4` bytes per row, `kChunk * kChunk` array sizes and `2u * 1024u * 1024u` limits are int products of small constants and image sizes; they cannot overflow. The index form `static_cast<size_t>(y * w + x)` is a different check, still on: write `khy::toIndex(y * w + x)`. |
| `bugprone-integer-division` | `i % 3` and `i / 3` for grid rows and columns are integer division on purpose. |
| `performance-inefficient-string-concatenation` | `"a" + b + "c"` in error messages and one-off UI labels, never in a hot path; `khy::concat` is there when a loop needs it. |
| `bugprone-inc-dec-in-conditions`, `bugprone-assignment-in-if-condition` | the countdown idiom `if (n > 0 && --n == 0)` and `(t -= dt) <= 0` for frame and timer counters. |
| `bugprone-branch-clone` | switch cases that give the same colour or shape for different kinds, kept apart so each kind can change on its own. |
| `bugprone-suspicious-memory-comparison` | tests compare `vec3`, `quat` and `float` bit for bit on purpose (replays must repeat exactly). |
| `bugprone-nondeterministic-pointer-iteration-order` | ModelAsset fills an index-addressed array from a pointer-keyed map; the order cannot matter. |
| `bugprone-multi-level-implicit-pointer-conversion` | C APIs that take `void**` or hand out arrays (SDL, Vulkan); the call is the API. |
| `bugprone-exception-escape` | `main()` and destructors that stop a thread or close a file; an exception there ends the process, which is what we want. |
| `bugprone-command-processor` | tests and tools run a fixed command through `std::system` on purpose (the CPU check, the art guard). |
| `bugprone-macro-parentheses` | the GL function table is an X-macro whose arguments are pieces of a declaration (a return type, a parameter list), which cannot be wrapped in parentheses. |
| `misc-misplaced-const` | `const VkBuffer` is const on the handle, which is a pointer typedef; it is right as written. |

## Text from numbers (C++26 safe)

C++26 changes `std::to_string(float)` to the shortest text ("2" for `2.0f`,
"1e-05" for tiny values), and keys, labels, scripts and CSS values depend on
the old six-decimal text. Use `khy::floatText(x)` (khy/Text.h) for a float or
double. `python3 tools/ci/check_float_to_string.py build` compiles every file
that mentions `to_string` with a header that refuses a floating argument and
lists the calls left (task 119). It needs a configured build
(compile_commands.json); it reports the first call of each type in a file, so
run it again after fixing.

## Newer clang-tidy

CI uses clang-tidy 18. The editor's clangd (and the PC run) use clang-tidy 23, which has newer checks (`inefficient-vector-operation` on more shapes, `use-std-move`, `faster-string-find`, `unchecked-optional-access` in more places). Both read the same `.clang-tidy`. The goal is that VS Code shows zero hints, so the 23 run counts too: CI's `changed-files` and `clang-tidy` jobs run both (tidy 18 from the image, tidy 23 from a pip wheel). To run 23 yourself: `/tmp/ctvenv`-style `pip install clang-tidy` wheel, then the `run-clang-tidy` line above with `-clang-tidy-binary` pointing at it.

## Sync validation

The smoke runs in CI load the validation layer with synchronization checks, and a `SYNC-HAZARD` in a log fails them. On a PC the layer must be loaded by hand: a Release build doesn't load it. First prove it runs at all, since a 0 from a layer that never checked proves nothing:

```sh
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation \
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT build/bin/tools/khy_sync_canary
```

`khy_sync_canary` records one known hazard (two fills of the same buffer with no barrier between them) and says OK when the layer reports it; `--barrier` puts the barrier in and expects 0; `--force` turns the layer and the checks on from code. It exits 0 when the expectation holds, 1 when it doesn't, 2 with no Vulkan. Checked on lavapipe with layer 1.3.275 and on an RX 9070 XT with layer 1.4.363 (2026-11-08). Then run the game the same way and count `SYNC-HAZARD` in its log.

## GPU-assisted validation (shader safety)

Robust buffer access is off on our device (it costs speed), so a shader index outside a buffer is a real read or write somewhere in GPU memory. A new driver can turn that into a hang: the bug class behind an AMD driver freeze where an index was clamped at the top but not the bottom. A grep of the shaders can't prove there are none; the validation layer's GPU-assisted mode can. It adds a bounds check to every buffer and descriptor index each shader uses, while the program runs, and reports the shader and the line (Khronos, "GPU-Assisted Validation", `docs/gpu_validation.md` in KhronosGroup/Vulkan-ValidationLayers).

- `KHY_GPU_AV=1` turns it on in any developer build (it loads the validation layer too; several times slower, test runs only). Without the layer installed it logs an error that nothing is checked. Every run with validation on ends with `validation summary: N error(s), GPU-assisted on`.
- `build/bin/tools/khy_sync_canary --gpu-av` proves it runs on the machine: one compute shader write one past the end of a 64-value buffer must be reported (exit 0 when it is); `--gpu-av --in-range` writes inside and expects 0.
- `tools/ci/gpu_av_demos.sh [--games] [BIN_DIR] [OUT_DIR]` runs the canary, then every demo (600 frames at a fixed step, `KHY_QUIT_AT_FRAME` to change) and the MPM water's NaN test under it, and writes `report.md` with each run's errors and their distinct messages. Exit 0 only when every run is clean.

Rules for shaders that came out of it (task 124):
- An index built from a float or from data is clamped (or skipped) as an int, after the conversion: `int(floor(NaN))` is undefined in SPIR-V and a NaN passes every float comparison (`NaN < 0` is false), so a test on the float alone is not enough.
- When a float has to be tested for NaN, test its bits (`floatBitsToUint(v) & 0x7fffffff > 0x7f800000`): a driver's float optimisation can fold `v != v` away.
- The MPM water (`mpm_common.glsl` `cellsOf`): a particle's cell is always one whose 3 x 3 x 3 fits the grid, a NaN position counts as at the low wall, and a particle with a NaN or infinity anywhere comes back to rest there (the CPU does the same in `MpmWater::substep`). Sane particles are untouched, to the bit.

## What the editor takes from these

- The Problems panel: `khy::Diagnostic` from the Lua checker, the node-graph checks and the script VM (khy/Diagnostic.h).
- Autocomplete, hover and signature help: `engine/api/khy_lua_api.json`, and clangd for C++.
- The Examples page: `engine/api/khy_examples.json`.
- The coverage view: `build-cov/coverage/files.csv` (lines, functions and branches per file).

## Credits: every borrowed idea names its source

A release blocker (Kees, 2026-11-22): we learn from papers, talks, videos and
repositories and write the code anew, and we say whose idea it was.

- Where: a comment at the top of the file that uses the idea. Start it with
  "Learned from, written anew (nothing copied):" and list each source as author
  and year (`Karis 2014, "High Quality Temporal Supersampling"`), a talk (`GDC 2016`), a DOI,
  arXiv number or link. A link to a code repository also names its licence
  (MIT, BSD, zlib, Apache, ...) or says "idea only". An idea that is ours says
  `Credit: original`. A file that only uses an idea credited elsewhere says
  `Credit: see khy/Taa.h.`
- Page: `docs/CREDITS.md` is made from those comments
  (`python3 tools/ci/check_credits.py --update`); never edit it by hand.
- Check: `python3 tools/ci/check_credits.py` (CI) fails when a file in engine/
  names a technique from its list (XPBD, Voronoi, GGX, motion matching, ...)
  without a credit, when a repository link has no licence, or when the page is
  out of date. A new technique name goes into `TERMS` in the script.
  `--release` also needs `tools/ci/credits_pending.json` empty.
- Libraries are not credited here: they are in docs/DEPENDENCIES.md, and
  `python3 tools/ci/check_licences.py` checks that every row names its licence and that every
  folder in `third_party/` holds its licence file.
- The check finds techniques by name, so ideas it has no word for still need a
  person's eye: when you borrow, write the credit first.
