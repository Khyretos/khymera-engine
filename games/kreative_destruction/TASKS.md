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
- [ ] Kees answers the open questions Q1-Q9 in docs/DECISIONS.md (nothing past this point is built before that)
- [ ] PC: `assets/kits/POLYGON_Construction.kit.json` measured on the real pack (`./kke kit guess ... --measure`)

## 1. MVP: the foreman's first day (docs/SPEC.md section 2)

- [ ] M1 Site: `scripts/game.lua`: ground, a 30 x 30 m plot with the wire fence, the kerb and street; the base, ute and skip placed from `shared.assets`. Look: picture of the site from the gate.
- [ ] M2 Hut: `scripts/hut.lua`: a 4 x 3 m wooden hut as `breakable.structure` (plank walls, door and window holes, roof beams and planks). Check: it stands; a `breakable.blast` at a wall corner drops that wall and the roof sags.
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
- [ ] MVP proof on the PC: pictures of every step, a video of the whole day, fps while the hut comes down (60+).

## 2. After the MVP (phases from docs/ASSETS.md; each is planned with Kees first)

- P2: mallet, crowbar, hard hat, coffee and the stamina drink, wheelbarrow as a cart, big skip, first person, house walls from the Synty models (needs E2), more houses on one street.
- P3: saws and the grinder (needs a cut, E3), the trailer to move the base, the skip truck and the tip.
- P4: concrete and brick houses with steel frames, breakers and the jackhammer with recoil, vaults with cash, the mini loader.
- P5: big machines, the wrecking ball crane, C4.
- P6: profiles, character looks (Synty builders), split screen, online, creative mode, the town map, level 100, the super sledgehammer and the $1M laser sword.

## Engine requests (sent to the engine thread through the coordinator)

- E1: Lua access to a breakable's loose pieces (aim, carry, take). The game's CarryModule does it until then.
- E2: breakables drawn as a model (the Synty house walls), the same as bug 218-20.
- E3: cut along a line (saws, grinder).
