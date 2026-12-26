# Kreative Destruction

An incremental demolition game: you are the new worker at a demolition firm. Break houses down, carry the pieces
to the skip or the yard's bins and get paid by weight, material and size, then buy better tools, learn skills and get
stronger. Every house is a breakable structure, so it comes down piece by piece wherever you hit it.

Work notes: the design choices are in [docs/DECISIONS.md](docs/DECISIONS.md), what is next in [TASKS.md](TASKS.md).

```sh
./khy game kreative_destruction    # from the play folder (tests and switches: further down)
```

## How it plays

- The first morning: the contractor has you sign your contract, and the foreman shows you the shed you start on.
- A work order says what to do next. A job is done when 90% of the house is down and 75% of it is recycled (paid out at the skip or a yard bin, or swept up as dust); each house gives a bronze, silver or gold medal.
- Look at a loose piece and press E to pick it up. Heavy pieces need two hands, and the grip changes with its size: under the arm, in front, over the head or on your back. Aim and Fire throw it or place it.
- Tools go from the hammer you start with to the claw hammer, crowbar (pry boards off), impact driver (screws out), sledgehammer, site vacuum (the small bits), hand breaker, steel saw, jackhammer and C4. Buy them at the computer in your base.
- Delivering pays money and XP. Each level gives points for strength, speed and stamina, and the notebook (K) holds the skills.
- Later you run the yard: a wheelbarrow, the pickup and trailer, and trucks you can drive once you pass their certificate course. The town map (M) shows the houses of town 1.

## Controls

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Move | W A S D | Left stick |
| Look | Mouse | Right stick |
| Jump | Space | A |
| Sprint | Left Shift (hold) | Click the left stick (toggle) |
| Crouch | C (toggle) | B (toggle) |
| Swing the tool (sideways, for walls) | Left mouse | RT |
| Overhead swing (for the ground), or aim what you carry | Right mouse (hold) | LT (hold) |
| Use: pick up a piece, open the computer, talk, get in a vehicle | E | Y |
| Next / previous tool | Q / Z | D-pad right / left |
| Tool bar slot | 1 to 9 | |
| Carrying: under the arm, in front, over the head, on the back | 1, 2, 3, 4 | D-pad left, right, up, down |
| Carrying: to the left or right side | Z / X | LB / RB |
| Carrying: turn it end first, drop it | R, G | |
| Carrying and aiming: switch between throw and place | F | X |
| Notebook: skills and stat points | K | View (Select) |
| Level-up points | L | |
| Town map | M | |
| First or third person | V | Click the right stick |
| Pause menu | Esc | Start |

## Run

```bash
cmake --build build --target kreative_destruction
cd build/bin && ./khy game kreative_destruction
```

In the play folder: `./khy game kreative_destruction`. Check the scripts without a window:
`tools/check_game kreative_destruction`.

Start switches for films and tests (environment variables):

| Switch | What it does |
|---|---|
| `KHY_OPTION_GIVE=sledge` | Starts with these tools owned and the first in your hands (a comma list of tool ids from `scripts/00_balance.lua`: `claw`, `sledge`, ...) |
| `KHY_OPTION_HOLD=low` | The sledge's standing hold: `shoulder` (the default, upright by the right shoulder) or `low` (across the hips) |
| `KHY_OPTION_VIEW=first` | Starts in first person (`KHY_OPTION_PITCH=-60` looks down) |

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
panel; props `model`, `light_height`, `color "r g b"`, `intensity`, `range`). Each is a Synty light tower
(`SM_Prop_Floodlights_01`) whose four lamp heads are listed in `B.look.post.heads` (measured off the FBX): at dusk a lens
on each head glows (`models/lamp_lens.obj`, `models.glow`) and its light sits just in front of it, aimed down, fading as
real light does, so the light comes from the lamps. They switch off at dawn (the engine's `Dusk`/`Dawn` hooks). For
tests: `shared.look.setHour(h)`, `shared.look.lightsOn()`.

The textures are CC0 (Poly Haven, ambientCG; credited in `docs/DEPENDENCIES.md` and `assets/README.md`). They live in
`assets/textures/<name>/` (color, normal, roughness) and are not in git: the list with the links is
`/mnt/project-files/kreative-destruction/textures-to-download.md`, or copy them from the PC. Without them the
ground draws the engine's pattern and the pieces keep their colour.

`B.look.toon = true` (the default) flattens them so they sit with the Synty props (Kees 2026-11-29): the engine
stylizes each photo texture as it loads (`materials.stylize`, the patterns and numbers in `B.look.stylize`: smoothed
detail, a few brightness steps, a pull toward the material's Synty colour) and the light falls in soft bands
(`shading.toon`, `B.look.toonLight`). The files on disk stay as they are. An engine without `materials.stylize` uses the
copies `python3 games/kreative_destruction/tools/toon_textures.py` makes (`color_toon.png` next to each `color` file).

The hut (`scripts/hut.lua`) is built from single planks, level rows with a gap between them, nailed to the corner posts
and upright studs behind them; the roof's planks are nailed to the beams. `shared.hut.nails` lists every nail (place, the
plank it holds, the way its head faces) for the claw hammer's pull. The level's `wood_hut` props `plank_width` and
`plank_thick` change it.

**The Synty shed** (`scripts/building.lua`, numbers in `B.building`): with the level's `wood_hut` prop `model` (or
`KHY_OPTION_HUT_MODEL=POLYGON_Town/SM_Bld_GardenShed_01`) the hut is that model cut into its own
boards, posts, door and roof sheets, each with its material (`cladding` wood boards, `sheet_steel` roof sheets) and
nailed or screwed where they meet; broken pieces keep the model's own faces. Test: `tests/shed_model.lua`.

**Nails** (`scripts/nails.lua`, numbers in `B.nails`): each nail's head is drawn on its plank and rides the piece under
it when the wall breaks. With the claw hammer, alt fire on a nail puts the claw on it; hold, and the hammer tips back
while the ring round the crosshair fills. Let go in the green segments and the nail comes out at once; elsewhere it comes out
by the force (full force: half of it), and a second pull finishes it. At `oneClickStrength` a click pulls it. A pulled
nail pops out and pays `pay`. When a plank's last nail is out the plank comes away whole with the
engine's `breakable.release`. Hook `NailPulled` (nail, plankFree). Test: `tests/nail_pull.lua`.

**Hit feel** (Kees 2026-11-29, "the hits don't feel impactful"): every swing that lands, a hammer ringing off steel, a
plank prised off and the C4 go through the engine's `impact.hit` (docs/IMPACT.md): camera shake by force, a short
hit-stop, speed lines, a heavier sound layer. The kinds and amounts are `B.impact` in `scripts/00_balance.lua`; the
force of a swing is `B.impactForce` (the tool's power, the charge, how much broke). Test: `tests/impact_feel.lua`.

**The nail you'd take** is ringed on screen with its name while you hold the claw, the crowbar or the driver; the heads
are dark steel and a little bigger than life so they read on the boards (`B.nails.headScale`, `headOut`, `highlight`).

**The meteorite house** (`scripts/meteor_house.lua`, numbers in `B.meteorHouse`, placed by the level's `wreck_house`
entity; needs POLYGON_Town): a lived-in Synty house next to the shed, built from the Town kit's own modules (outer walls
with windows and a front door, inner walls, floors, ceilings, the angled roof, gables boarded to match) with its
furniture, every piece breakable. At the start a 90 t ball comes down on it for real (physics: it breaks what it hits),
the wreck settles for 4 s and is frozen as it lies (`breakable.sleep`), the ball is taken away and scorch marks are
left on the wreck and the ground. `KHY_OPTION_METEOR=off`: the house whole. Test: `tests/meteor_house.lua`.

**The garden shed** (`scripts/building_shed.lua`, `B.shed`): built from separate Synty pieces (planks, posts, roof
sheets, hinges, padlock), each its own part with its own model, held by nails and screws, so what you see is what
breaks. `KHY_OPTION_SHED=cut`: the old shed cut into boxes. Test: `tests/shed_modular.lua`.

**Crowbar** (`scripts/pry.lua`, numbers in `B.pry`; Kees 2026-11-29: it pries whole pieces off, it doesn't pull
nails): both hands on the bar's grips (`interactions.json`, `SM_Tool_Crowbar_01`: `top`, `bottom`, `face`). Alt fire on a
wall plank: you step up, the bar's bent flat end goes under the plank's edge at the joint (the nail) nearest where you
aimed, and the bar stays wedged there (`player.pin`, the engine's `TwoHandFrame::itemPin`). Hold and it levers out while
the ring round the crosshair fills; let go in the green segments and the whole plank comes off with its nails still in it (`breakable.release`),
elsewhere it is pried loose by the force and a second pry finishes it. Hook `PlankPried` (part, nails left in it).

**Skill tree** (`scripts/skills.lua`, the tree in `B.skills`, how much each does in `B.skillNumbers`): a skill point
each level (and one to start), spent on K (pad Y). Strength: Quick hands (the pull and lever bars fill faster), Strong
pull (a click pulls a nail), Pack mule (carry half as much again). Craft: Steady hands (wider sweet spots: swings,
nails, the pry), Lever master (every pry takes the whole plank), Salvage eye (gold nail heads), Careful hands (long wood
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
menu clears it and starts over at the hut. `KHY_OPTION_SAVE=off` saves nothing and always starts fresh (tests).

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
| `src/` | C++: `main.cpp` (the modules), `PlayerModule` (the `player` table), `CarryModule` (the `carry` table) |
| `animation/` | The player's body (moving to the engine's shared player module: walk, run, climb, hands, the carry) |
| `tests/` | Scripted checks that print TEST lines (`tests/<name>.lua`, run with the game) |
| `assets/` | Copies of every model and sound the game uses (`tools/project/gather_assets.py games/kreative_destruction`) |
| `docs/` | Design notes; `docs/pack/` the pack's file list the asset list is made from |
| `tools/` | `make_asset_list.py`: remakes docs/ASSETS.md and scripts/00_assets.lua |
