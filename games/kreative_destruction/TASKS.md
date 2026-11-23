# Kreative Destruction: tasks

How this list works: one line is one step that can be done and checked on its own (small enough for
a local model: it names the file to change and how to check it). `[x]` done, `[ ]` open, `[~]` started.
Each step's check is `tools/check_game kreative_destruction` (OK) plus what it says to look at.
Proof pictures and videos come from the PC. Design: [docs/SPEC.md](docs/SPEC.md);
choices: [docs/DECISIONS.md](docs/DECISIONS.md); models: [docs/ASSETS.md](docs/ASSETS.md).

## 0. Setup (done in the cloud, 2026-11-23)

- [x] Project folder from the template (`tools/new_game kreative_destruction`), in the root build (D-01)
- [x] Title "Kreative Destruction", tagline "Don't forget your helmet", mood clear_day, own input file
- [x] IDEA.md, docs/SPEC.md (MVP, loop, numbers), docs/DECISIONS.md (choices and open questions)
- [x] Every Synty POLYGON_Construction model registered: docs/ASSETS.md + scripts/00_assets.lua, made by tools/make_asset_list.py (D-05)
- [x] Kees answered Q1-Q9 (2026-11-23 14:09): docs/DECISIONS.md "Answered", D-15 to D-25
- [x] POLYGON Office (792) and POLYGON Town (704) registered too: 2,179 models in docs/ASSETS.md and scripts/00_assets.lua, kit files for all three packs (D-24)
- [ ] PC: `assets/kits/POLYGON_Construction.kit.json` measured on the real pack (`./kke kit guess ... --measure`)

## 1. MVP: the foreman's first day (docs/SPEC.md section 2)

- [x] M1 Site (cloud 2026-11-23; look check on the PC): `scripts/game.lua`: ground, the plot with the wire fence, the kerb and street; from the start point the hut plot ahead, the base on the left, the container on the right (D-21); ute, foreman spot and props from `shared.assets`. Look: picture of the site from the start point.
- [x] M2 Hut (cloud 2026-11-23, splinters seen in the cloud test; look check on the PC): `scripts/hut.lua`: a 4 x 3 m wooden hut as `breakable.structure` (plank walls, door and window holes, roof beams and planks). Check: it stands; a `breakable.blast` at a wall corner drops that wall and the roof sags.
- [ ] M2b Furniture inside the hut (POLYGON Office / Town props): breakable or carried, pays by material (D-24).
- [ ] M3a Tool in hand: `scripts/tools.lua`: the claw hammer held with `player.hold` (grip from the asset viewer). Look: picture, hand round the handle.
- [ ] M3b Swing: left click plays the swing (`player.strike`), the hit at the contact frame does `breakable.blast(pos, radius, impulse)` from the tool's power x strength. Check: 5 swings knock a plank loose.
- [ ] M3c Sounds and dust on a hit (sound library wood/brick hit, `fx.play` dust in the material's colour).
- [ ] M4a C++ `src/CarryModule.cpp`: `carry.aim()` returns the loose piece under the crosshair `{mass, material, size}` or nil. Unit test in the game's test file.
- [ ] M4b `carry.pickUp()` / `carry.drop()` / `carry.throw(speed)`: the piece follows the hands (a held body pulled to a point in front of the chest), heavier than the carry limit says "Too heavy (needs strength N)".
- [ ] M4c Carrying slows you by load / limit; a long piece goes on the shoulder.
- [ ] M5 Skip: `carry.inside(min, max)` finds pieces in the skip; `scripts/economy.lua` pays them (D-08), `carry.take(piece)` removes them, "+$5 wood 12 kg x1.4" floats up, a coin sound.
- [ ] M6a HUD (`ui/hud.rml`): money, level, XP bar, carry weight, stamina.
- [ ] M6b Level up: XP from `00_balance.lua`; a panel to put 3 points into strength, speed, stamina; the stats change swing power, carry limit, walk speed.
- [ ] M7 Shop at the base's computer (`ui/shop.rml`): buy the sledgehammer ($150); later tools greyed with "coming later".
- [ ] M8 Foreman (`scripts/foreman.lua`): the five tutorial steps (SPEC M8) as lines over his head, each waiting for its event.
- [ ] M9 Job done: 90% of the hut's mass delivered or dust -> summary page.
- [ ] M10 Save with `store`: money, level, stats, tools, tutorial step; "New game" in the pause menu resets it.
- [ ] M11 First person: V toggles; a dot crosshair with a size setting (0 = off); the tutorial starts in third person (D-20).
- [ ] MVP proof on the PC: pictures of every step, a video of the whole day, fps while the hut comes down (60+).

## 2. After the MVP (phases from docs/ASSETS.md; each is planned with Kees first)

- P2: mallet, crowbar, food and drink boosts (D-15), place the base yourself, delivery truck for orders, wheelbarrow as a cart, big skip, first person, house walls from the Synty models (needs E2), more houses on one street.
- P3: recycling streams, Dutch first (D-25); saws and the grinder (needs a cut, E3), the trailer to move the base, the skip truck and the tip.
- P4: concrete and brick houses with steel frames, breakers and the jackhammer with recoil, vaults with cash, the mini loader.
- P5: big machines, the wrecking ball crane, C4.
- P6: profiles, character looks (Synty builders), split screen, online, creative mode, the town map, level 100, the super sledgehammer and the $1M laser sword.

## Engine requests (sent to the engine thread through the coordinator)

- E1: Lua access to a breakable's loose pieces (aim, carry, take). The game's CarryModule does it until then.
- E2: breakables drawn as a model (the Synty house walls), the same as bug 218-20.
- E3: cut along a line (saws, grinder).
