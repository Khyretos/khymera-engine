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
| `KKE_OPTION_HOLD=low` | The sledge's standing hold: `shoulder` (the default, upright by the right shoulder) or `low` (across the hips) |
| `KKE_OPTION_VIEW=first` | Starts in first person (`KKE_OPTION_PITCH=-60` looks down) |

## Pay out and the ka-ching

Throw pieces into the skip; nothing pays on its own. Press the interact button at the panel by the skip
("Pay out"), and the pile vanishes piece by piece, each with a puff, a "+$" and its own ka-ching. They play in the
order the pieces are cashed, and the pitch rises a little with each piece through the run. All of it is
in `scripts/skip.lua`, table `SKIP`:

| Setting | What |
|---|---|
| `kaching` | The tiers: each piece rings the first tier whose `upTo` ($) is at least what it paid. Default: up to $1 `money.tier1`, up to $5 `money.tier2`, up to $8 `money.tier3`, more than that `money.tier4` (the cash register). The sound events are in `tools/sounds/sound_rules.json`; a tier with no recording rings `money.coin` |
| `kachingRise`, `kachingRiseMax` | Pitch added per piece through one pay-out, and its cap |
| `kachingPitch`, `kachingVolume` | A little random pitch so a run never sounds stamped; the volume |
| `kachingPriority` | With every voice busy, a ka-ching counts this many times its loudness, so it is never the one cut |
| `vanishEvery`, `vanishEveryMin`, `vanishAtMost` | The pace: seconds between pieces, never closer than the minimum, the whole pile in at most this long |

Prices (dollars per kg by material, size bonus) are in `scripts/00_balance.lua` (`B.price`). Hooks: `Paid`
(piece, dollars) for each piece, `PaidOut` (total, pieces) after the last.

## Day, night and the site's look

`scripts/look.lua` sets up how the site looks. Every number is in `scripts/00_balance.lua`, `B.look`:

| Setting | What |
|---|---|
| `clock` | `hour` the game starts at, `dayLength` in real seconds for a whole day (900 = 15 minutes) |
| `weather` | The engine weather, for the clouds (`clear`, `partly_cloudy`, `overcast`, ...) |
| `terrain` | The land round the site: flat under the level (`plain`), hills beyond (`height`, `seed`, `rim`); up to four `layers` (grass, rock on steep slopes, dirt, asphalt), each with a colour, a `texture` and its repeat `scale` in m; `paint` says which ground boxes of the level the terrain draws, in which layer |
| `materials` | The picture on what you break, per material (`texture`, repeat `size` in m). Broken faces show the material's colour |
| `post` | A light post's default lamp: model, `height`, `color`, `intensity`, `range`, `shadows` |

The light posts are `light_post` entities in `levels/site.level.json` (move them in the editor's Level
panel; props `model`, `light_height`, `color "r g b"`, `intensity`, `range`). They switch on at dusk and off at
dawn (the engine's `Dusk`/`Dawn` hooks). For tests: `shared.look.setHour(h)`, `shared.look.lightsOn()`.

The textures are CC0 (Poly Haven, ambientCG; credited in `docs/DEPENDENCIES.md` and `assets/README.md`). They live in
`assets/textures/<name>/` (color, normal, roughness) and are not in git: the list with the links is
`/mnt/project-files/kreative-destruction/textures-to-download.md`, or copy them from the PC. Without them the
ground draws the engine's pattern and the pieces keep their colour.

`B.look.toon = true` (the default) draws cartoony copies of them (Kees 2026-11-29): `color_toon.png` next to each
`color` file, made by `python3 games/kreative_destruction/tools/toon_textures.py` (fewer colour bands, softer detail,
stronger colour; `--colors`, `--smooth`, `--contrast`, `--saturation`, `--brightness`). The originals stay.

The hut (`scripts/hut.lua`) is built from single planks, level rows with a gap between them, nailed to the corner posts
and upright studs behind them; the roof's planks are nailed to the beams. `shared.hut.nails` lists every nail (place, the
plank it holds, the way its head faces) for the claw hammer's pull. The level's `wood_hut` props `planks` ("false": the
old solid walls), `plank_width` and `plank_thick` change it.

**Nails** (`scripts/nails.lua`, numbers in `B.nails`): each nail's head is drawn on its plank and rides the piece under
it when the wall breaks. With the claw hammer, alt fire on a nail puts the claw on it; hold, and the hammer tips back
while the bar under the crosshair fills. Let go in the green band and the nail comes out at once; elsewhere it comes out
by the force (full force: half of it), and a second pull finishes it. At `oneClickStrength` a click pulls it. A pulled
nail pops out and pays `pay`. When a plank's last nail is out the plank should come away whole: that waits on the
engine's `breakable.release` (asked). Hook `NailPulled` (nail, plankFree). Test: `tests/nail_pull.lua`.

**Crowbar lever** (`B.nails.lever`): alt fire with the crowbar puts its tip in a plank where you aim (within `snap` of
one of its nails); hold, and it levers back while the same bar fills. On release every nail of that plank within
`reach` of the tip comes out by its share of the force (the nearer the tip, the more); in the sweet spot they all come
out and the plank peels off.

**Skill tree** (`scripts/skills.lua`, the tree in `B.skills`, how much each does in `B.skillNumbers`): a skill point
each level (and one to start), spent on K (pad Y). Strength: Quick hands (the pull and lever bars fill faster), Strong
pull (a click pulls a nail), Pack mule (carry half as much again). Craft: Steady hands (wider sweet spots: swings,
nails, lever), Lever master (the crowbar takes the whole plank), Salvage eye (gold nail heads), Careful hands (long wood
pays more). Business: Nail collector (nails pay 5x), Haggler (+15% on everything). Hook `SkillLearned` (id);
`shared.hasSkill(id)`.

**Site life** (`scripts/site_life.lua`, numbers in `B.life`): footprints where you walk on soft ground (they fade after
`life` s), a little dust off every other step, darker mud patches on the dirt (seeded, the same each game; level
`site_spot` entities named "mud" add more), and sound beds that follow the clock: the town and birds by day, crickets by
night, the wind always (sound library events; silent without the library). A real sand and mud layer that dents and
piles up is asked of ENGINE.

**Screws** (other fastenings: `B.fasteners`, which goes where in hut.lua's `HUT.fastenings`, level props
`wall_fastening` / `roof_fastening`): the roof is screwed down (brass heads). The claw and the crowbar only get a share
of a nail's pull out of a screw (half in the sweet spot); the **Impact driver** (shop, $90) backs one out while you hold
alt fire on it, with a buzz (0.9 s; Quick hands makes it faster).

**Saving** (`scripts/save.lua`, what is kept in `B.save`): your money, level, stats, tools, skills and the tutorial's
step go into the save slot "progress" (`saves.*`, docs/SAVING.md) when you get paid, level up, buy a tool, learn a skill
or finish a job, and every 60 s; `scripts/01_state.lua` loads it when the game starts. Play > **New game** in the main
menu clears it and starts over at the hut. `KKE_OPTION_SAVE=off` saves nothing and always starts fresh (tests).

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
