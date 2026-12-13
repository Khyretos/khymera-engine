# tools

Everything that is not the engine, a game or a demo, but helps make them.
The helper programs are built into `bin/tools/` (`./khy tool NAME`); the
scripts run from the repository.

| Here | What it is |
|---|---|
| `launcher/` | `khy`, the one command that starts anything in `bin/` ([docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md)). |
| `new_game` | Makes a new game from `games/template`: `tools/new_game NAME`. |
| `benchmarks/` | `khy_benchmark` (every demo, a hardware report), `khy_bench` (CPU micro-benchmarks), the suites ([docs/BENCHMARKS.md](../docs/BENCHMARKS.md)). |
| `ci/` | The checks CI runs: no warnings, demo coverage, dependencies, determinism, includes. |
| `ops/` | Task-list helpers: `row_done_check.py ROW` lists head commits and docs lines that name a TASKS row (G546, 101, 158-36), also inside ranges like "tasks 99-101" or "G545-G551". |
| `packaging/` | Makes the downloads: `package.sh` (Linux and Windows), AppImage, macOS app, web export. |
| `docs_site/` | Builds the manual: `book.py` makes the offline manual (Help > Manual) and the website from `docs/` ([docs/DOCS_SITE.md](../docs/DOCS_SITE.md)). |
| `api_index/` | Writes the Lua API reference and examples catalogue from `docs/api/lua/*.yaml`. |
| `vm/` | Runs the Windows and Android tests in a virtual machine ([docs/VM_TESTS.md](../docs/VM_TESTS.md)). |
| `cook/`, `texcook/`, `bake/`, `bakedata/`, `impostor/`, `packs/`, `assets/` | Art pipeline: cook models and textures, bake data, make impostors, list and check asset packs ([docs/COOKED_ART.md](../docs/COOKED_ART.md)). |
| `lua_check/` | `khy_lua_check`, the Lua checker ([docs/LUA_CHECK.md](../docs/LUA_CHECK.md)). |
| `khy_server/`, `send_run/`, `sync_canary/`, `web_net_probe/` | Networking: the dedicated server and network test tools. |
| `physics_lab/`, `physics_benchmark/` | Physics test bench and its benchmark. |
| `seal/`, `license/` | Pack sealing and licence keys ([docs/DRM.md](../docs/DRM.md)). |
| `model_info/`, `gl_view/`, `imgdiff/`, `audio_preview/`, `garment_thumbs/` | Small helpers: inspect a model, view one on GL, compare two pictures, play a sound, make clothing thumbnails. |
| `fsr2/`, `fsr3/`, `luts/`, `skies/`, `branding/`, `prompts/`, `makehuman/`, `vitruvian/`, `unity_store/`, `quality/`, `coverage/`, `check_game/`, `runner/`, `editor/` | Inputs and scripts for single jobs: upscaler shader builds, colour tables, sky lists, the logo, button prompts, human models, Unity pack import, quality notes, test coverage, game checks. |

The whole map: [docs/WHERE_IS_WHAT.md](../docs/WHERE_IS_WHAT.md).
