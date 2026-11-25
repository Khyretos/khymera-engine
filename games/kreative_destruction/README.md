# Kreative Destruction

An incremental demolition game (task 224): break houses, carry the pieces to the skip, get paid,
buy better tools, get stronger. **Status (2026-11-23): MVP steps M1-M3 done in the cloud**: the job site (street, fenced plot, the base on the
left, the container on the right), the wooden hut that splinters, and the claw hammer and sledgehammer
that swing at it (left click). Carrying and the payout are the next steps in [TASKS.md](TASKS.md). Kees's answers to the design questions are in
[docs/DECISIONS.md](docs/DECISIONS.md).

## Run

```bash
cmake --build build --target kreative_destruction
cd build/bin && ./kke game kreative_destruction
```

In the play folder: `./kke game kreative_destruction`. Check the scripts without a window:
`tools/check_game kreative_destruction`.

Start switches for films and tests (environment variables):

| Switch | What it does |
|---|---|
| `KKE_OPTION_GIVE=sledge` | Starts with these tools owned and the first in your hands (a comma list of tool ids from `scripts/00_balance.lua`: `claw`, `sledge`, ...) |
| `KKE_OPTION_HOLD=diagonal` | The sledge's standing hold, to compare: `low` (today's, across the hips), `diagonal` (both hands across the body, the head low in front), `shoulder` (upright by the right shoulder) |
| `KKE_OPTION_VIEW=first` | Starts in first person (`KKE_OPTION_PITCH=-60` looks down) |

## Read first

| File | What |
|---|---|
| [IDEA.md](IDEA.md) | The pitch, what is fun about it |
| [docs/SPEC.md](docs/SPEC.md) | The whole design: core loop, MVP, numbers, controls, which file does what |
| [docs/DECISIONS.md](docs/DECISIONS.md) | Every choice and why; open questions for Kees |
| [docs/ASSETS.md](docs/ASSETS.md) | All 2,179 models of Synty Construction, Office and Town: their part in the game and when |
| [TASKS.md](TASKS.md) | The steps, one checkable thing each |

## Folders

| Folder | What |
|---|---|
| `scripts/` | The game in Lua (reloads while it runs). `00_assets.lua`: every Synty model the game may use, as `shared.assets` |
| `ui/` | HUD, shop and panels (RmlUi), from the MVP on |
| `src/` | C++: `main.cpp` (the modules), `PlayerModule` (from the template); `CarryModule` comes with MVP step M4 |
| `animation/` | The player's body from the template: walk, run, climb, hands on what they hold |
| `assets/` | Copies of every model and sound the game uses (`tools/project/gather_assets.py games/kreative_destruction`) |
| `docs/` | Design notes; `docs/pack/` the pack's file list the asset list is made from |
| `tools/` | `make_asset_list.py`: remakes docs/ASSETS.md and scripts/00_assets.lua |
