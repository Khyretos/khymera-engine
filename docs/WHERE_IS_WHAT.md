# Where is what

A map of the repository and of the build folder: where each thing lives,
and how to start it. Every top folder also has its own short README.

## I just want to play or try the editor

Build once ([BUILDING.md](BUILDING.md)), then everything you can start is
in `build/bin/`, one folder per kind, and one command starts any of it:

```bash
cd build/bin
./kke                 # what there is, and how to start it
./kke editor          # the editor (the showcase with the editor open)
./kke game racing     # a game
./kke demo cloth      # a feature demo ("_demo" may be left out)
./kke install-icon    # Linux: the Kreative Kompas icon in the taskbar and menu
```

A download from [Releases](RELEASES.md) has the same folders and the same
`./kke` at its top. On Windows, double-click `editor\kke_editor.exe` or a
program in `games\` or `demos\`.

## The build folder (`build/bin/`)

| Folder | What is in it |
|---|---|
| `kke` | The launcher above (Linux and macOS). |
| `editor/` | `kke_editor`: the showcase with the editor open at start (a link to `games/kke_demo`; a copy on Windows). |
| `games/` | The games: `kke_demo` (the showcase), `racing`, `tennis`, `duel`, `party`, ... |
| `demos/` | One demo per engine feature: `cloth_demo`, `water_demo`, `sea_demo`, ... |
| `tools/` | Helper programs: `kke_cook` (art cooker), `kke_lua_check`, `kke_server`, `kke_bench`, ... |
| `benchmark/` | `kke_benchmark`: plays every demo and writes a hardware report ([BENCHMARKS.md](BENCHMARKS.md)). |
| `tests/` | `kke_tests`: every unit test. |
| `runtime/` | What the programs read: compiled shaders, assets, scenes, fonts, UI files, saves. Programs find it themselves, from any folder. |
| `lib/` | Shared libraries the build makes (RmlUi) and Steam Audio's `libphonon` on Linux. A macOS download adds MoltenVK here. Windows keeps its DLLs next to each program. |

Web, Android and iOS builds keep one flat `bin/` folder: those platforms
pack everything into one page or one app anyway.

## The repository

| Folder | What is in it | Read first |
|---|---|---|
| `engine/` | The engine library: `include/kke/` (headers), `src/`, `shaders/` (GLSL), `api/` (the Lua API description) | [engine/README.md](../engine/README.md) |
| `games/` | The games, the game template and the showcase (`kke_demo`) | [games/README.md](../games/README.md) |
| `demos/` | One small program per engine feature | [demos/README.md](../demos/README.md) |
| `assets/` | Art that is in git: branding, fonts, moods, scenes, UI. Paid packs are never committed | [assets/README.md](../assets/README.md) |
| `tests/` | The unit tests (`kke_tests`) | [tests/README.md](../tests/README.md) |
| `tools/` | Helper programs, CI checks, packaging, benchmarks, the docs site, the launcher | [tools/README.md](../tools/README.md) |
| `docs/` | Every document; this page, the guides, the website | [docs/index.md](index.md) |
| `build-setup/` | How the engine is built: CMake helpers, Docker images, the Android project | [build-setup/README.md](../build-setup/README.md) |
| `third_party/` | Libraries kept in the repository, with their licences | [third_party/README.md](../third_party/README.md) |

At the top level there are only the files that tools expect there:
`CMakeLists.txt`, `CMakePresets.json`, `README.md`, `LICENSE`, and
`AGENTS.md` / `CLAUDE.md` (the rules for AI assistants).

## Where a thing goes

- A new game: `tools/new_game NAME` copies `games/template` to `games/NAME/` ([games/template/README.md](../games/template/README.md)).
- A demo for one feature: `demos/<name>_demo/`; every demo shows its own feature and all the engine's systems ([DEMO_COVERAGE.md](DEMO_COVERAGE.md)).
- A helper program: `tools/<name>/`; a CI check: `tools/ci/`.
- A shader: `engine/shaders/`. It is compiled into `bin/runtime/shaders/` at build time.
- A document: `docs/`, linked from [docs/index.md](index.md).
- A lesson (what a fix taught, with its settings): `docs/lessons/<area>/<slug>.md`, written with `tools/lessons/lessons.py new` ([lessons/index.md](lessons/index.md)).
- Art from a store pack: never in git. The build reads packs from the folder `KKE_ASSETS_DIR` names ([ASSETS.md](ASSETS.md)).
