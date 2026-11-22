# Projects: how a game or demo is laid out

Every demo and game is a **project**: one folder with a `game.json`. Open the folder and everything it is made of is in it.

```
games/racing/            (or demos/sea_demo/)
  game.json              name, description, tags and the engine modules it uses
  README.md              what it is, how to run it, how it is built (file by file)
  IDEA.md                the idea in plain words, and how to make a game like it
  TASKS.md               what is done and what is open for this project
  src/                   the C++: modules, rules, HUD, network. README.md lists every file
  animation/             the C++ that moves bodies: procedural animation, gaits, IK, controllers
  scripts/               Lua: levels, rules, controls (reloads while the game runs)
  ui/                    the screens: .rml (layout) and .rcss (style)
  assets/                a copy of every model, animation, texture and sound it uses (MANIFEST.md lists them)
  docs/                  notes for this project
```

Rules:

- **src/ and animation/ use only the engine's API** (`kke/...`). No SDL, RmlUi, ImGui, Jolt or Vulkan headers; `python3 tools/ci/check_layer.py` fails when one sneaks in. Quoted includes resolve across `src/` and `animation/`.
- **animation/** is where you read how the procedural animation ties together: `src/` decides what the character does, `animation/` decides how the body moves while it does it. A project with no animation code has no `animation/` folder.
- **ui/** screens are shown with `kke::ui::Page` (`kke/ui/Page.h`): the .rml reads values the game sets and calls handlers the game registers.
- **assets/** is filled by `python3 tools/project/gather_assets.py games/racing`; it copies what the project names from the asset folders so you can open it next to the code. To find a model or animation by name: `python3 tools/project/gather_assets.py --find wolf idle` (every word must be in the file name, any spelling); to pull some into a project: `python3 tools/project/gather_assets.py games/racing --add Wolf_Idle SK_Chr_Dog_01`.
- Each folder has a short `README.md`. `python3 tools/project/scaffold_docs.py games/racing` writes the missing ones from the code's own first-line comments.

Moving an older project into this layout: `python3 tools/project/restructure.py games/racing --animation Wheels` (moves the C++, rewrites the CMake source list and the repo paths in docs, tests and CI scripts), then `scaffold_docs.py`, then `gather_assets.py`.

Listing and opening projects: `kke projects` (tools/project/kke_project.py). A new game starts from `games/template` with `tools/new_game NAME`.
