# Kreative Destruction

An incremental demolition game (task 224): break houses, carry the pieces to the skip, get paid,
buy better tools, get stronger. **Status: setup and design only.** The game opens on the starter
template's level until the MVP steps in [TASKS.md](TASKS.md) are built; they wait for Kees's
answers in [docs/DECISIONS.md](docs/DECISIONS.md).

## Run

```bash
cmake --build build --target kreative_destruction
cd build/bin && ./kke game kreative_destruction
```

In the play folder: `./kke game kreative_destruction`. Check the scripts without a window:
`tools/check_game kreative_destruction`.

## Read first

| File | What |
|---|---|
| [IDEA.md](IDEA.md) | The pitch, what is fun about it |
| [docs/SPEC.md](docs/SPEC.md) | The whole design: core loop, MVP, numbers, controls, which file does what |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every choice and why; open questions for Kees |
| [docs/ASSETS.md](docs/ASSETS.md) | All 683 Synty POLYGON_Construction models: their part in the game and when |
| [TASKS.md](TASKS.md) | The steps, one checkable thing each |

## Folders

| Folder | What |
|---|---|
| `scripts/` | The game in Lua (reloads while it runs). `00_assets.lua`: every Synty Construction model as `shared.assets` |
| `ui/` | HUD, shop and panels (RmlUi), from the MVP on |
| `src/` | C++: `main.cpp` (the modules), `PlayerModule` (from the template); `CarryModule` comes with MVP step M4 |
| `animation/` | The player's body from the template: walk, run, climb, hands on what they hold |
| `assets/` | Copies of every model and sound the game uses (`tools/project/gather_assets.py games/kreative_destruction`) |
| `docs/` | Design notes; `docs/pack/` the pack's file list the asset list is made from |
| `tools/` | `make_asset_list.py`: remakes docs/ASSETS.md and scripts/00_assets.lua |
