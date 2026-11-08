# Code quality checks

Every check the engine runs on its own code, what each one catches, and where it runs. The editor is built on the same checks: its squiggles, tooltips, autocomplete and Examples page read what these tools produce, so a gap here is a gap in the editor.

| check | catches | command | runs in |
|---|---|---|---|
| Compiler warnings | the usual C++ slips | `-Wall -Wextra`, `-Werror` in CI (`KKE_WARNINGS_AS_ERRORS=ON`) | every build |
| Strict warnings | shadowed names, missing `override`, fall-through, unreachable code, maybe-uninitialised values | `tools/quality/strict_warnings.py build` | by hand, before a release |
| Static analysis | bugs a compiler can't see: null dereferences, use after move, wrong rounding, overflow before a widening cast, slow copies | `run-clang-tidy -p build` (the checks are in `.clang-tidy`) | by hand, before a release |
| Unit tests | wrong behaviour | `build/bin/kke_tests` | every build |
| Coverage | code no test runs | `tools/coverage/report.py build-cov` ([COVERAGE.md](COVERAGE.md)) | CI's coverage job |
| Lua checker | script mistakes, endless loops, misspelled hooks and functions | `kke_lua_check --strict` ([LUA_CHECK.md](LUA_CHECK.md)) | CI, on the games, recipes and tutorials |
| API docs | an engine function without docs, a long tooltip, a documented return count that differs from the code | `tools/api_index/lua_index.py --strict --check` ([API_INDEX.md](API_INDEX.md)) | CI (`api-docs`) |
| Doc examples | an example in the API docs that misuses the API | `kke_tests --gtest_filter=LuaCheck.ApiDocExamplesUseTheApiRight` | every build |
| Examples page | a catalogue that fell behind the recipes | `tools/api_index/examples_index.py --check` ([EXAMPLES.md](EXAMPLES.md)) | CI (`api-docs`) |
| Includes, dependencies, determinism | a missing `#include`, a library without its licence row, a clock read that breaks replays | `tools/ci/check_*.py` | CI |

## Where it stands (2026-11-08)

| check | result |
|---|---|
| Build warnings | 0 (clang 18 with `-Werror` in the cloud; soucouyant builds with its own compiler too) |
| Unit tests | 2,303 of 2,328 pass, 24 skipped (art packs not in the repository, PostgreSQL); 1 fails under clang -O0 only (`MpmWater.AnIceCubeKeepsItsShape`, a tolerance). Run them from `build/bin` or the repository root: a few tests read `assets/` from the working folder. |
| Coverage, unit tests only | logic 90.3%, all 62.8% |
| Coverage, with a starter game run and the 36 cookbook recipes | logic 90.9%, GPU 42.7%, game modules 39.4%, all **74.5%** |
| clang-tidy | 386 engine files; 233 findings read one by one. 16 fixed or marked `NOLINT` with the reason; 5 checks that only flagged correct code were left out (`.clang-tidy` says why). No null dereference, use-after-move or leak from the analyser. |
| Strict warnings | 94: shadowed names (56), the comma operator in `a = x, b = y` (33), `snprintf` with a format from a table (5). None from `-Wnull-dereference`, `-Wconditional-uninitialized`, `-Wimplicit-fallthrough`, `-Wsuggest-override` or `-Woverloaded-virtual`. |
| Lua checker | 49 shipped scripts: 0 errors, 0 warnings, 1 note |
| API docs | 551 of 551 functions and every hook described; 401 return counts checked against the code |

What the round fixed: three wrong API docs (twod camera, atlas and gravity give values back), two API doc examples that misused the API, `guard_states.lua` crashing in the starter game (it read `player.*` before the game had added it), a `std::optional` unwrapped and wrapped again twice, an unused string in the replay reader, the gzip header reader's loop that read and moved on in one expression, and a few copies where a move does.

## Strict warnings

`tools/quality/strict_warnings.py` compiles every engine, game, tool and test source with the warnings below on top of the build's own, and counts what they find (never in `external/` or `_deps/`). It needs a clang build directory with `compile_commands.json`.

`-Wshadow`, `-Wshadow-uncaptured-local`, `-Wshadow-field-in-constructor`, `-Wimplicit-fallthrough`, `-Woverloaded-virtual`, `-Wnon-virtual-dtor`, `-Wsuggest-override`, `-Wformat=2`, `-Wnull-dereference`, `-Wextra-semi`, `-Wunreachable-code`, `-Wcast-qual`, `-Wrange-loop-analysis`, `-Wloop-analysis`, `-Wcomma`, `-Wconditional-uninitialized`, `-Wsometimes-uninitialized`, `-Wdeprecated`, `-Wmissing-noreturn`, `-Wunused-lambda-capture`.

`-Wconversion` is not in the list. It flags tens of thousands of float and integer conversions that are intended (a pixel count to a float, a size to an index). The checks that matter in that family are in clang-tidy instead, which only flags the risky shapes.

## Static analysis

`.clang-tidy` at the root holds the checks. They are bug finders only, no style rules:

- `bugprone-*`: a cast that widens after the multiplication has already overflowed, `(x + 0.5)` cast to an integer (wrong for negative numbers), a value used after `std::move`, a return value that must not be dropped, a suspicious `memset`, and so on;
- `clang-analyzer-core.*`, `cplusplus.*`, dead stores, `malloc` misuse: the path-sensitive analyser that follows every branch;
- `performance-*`: copies that could be references, a `push_back` loop without `reserve`, string concatenation that allocates each time;
- a few `misc-*` checks: redundant expressions, a `const` that applies to the pointer and not the thing it points at.

The `bugprone` checks left out are the ones that flag correct code in this engine all the time: easily swapped parameters (`(x, y)`), narrowing conversions (see `-Wconversion` above), branch clones, and reserved identifiers.

```sh
run-clang-tidy -p build -j 8 -quiet '/engine/src/.*\.cpp$'     # the engine's sources, with its headers
clang-tidy -p build engine/src/Terrain.cpp                     # one file
```

It reads `compile_commands.json`, so any configured build directory works. It is slow (about 20 seconds a file at -O0), so it runs before a release rather than on every change.

## What the editor takes from these

- The Problems panel: `kke::Diagnostic` from the Lua checker, the node-graph checks and the script VM (kke/Diagnostic.h).
- Autocomplete, hover and signature help: `api/kke_lua_api.json`, and clangd for C++.
- The Examples page: `api/kke_examples.json`.
- The coverage view: `build-cov/coverage/files.csv` (lines, functions and branches per file).
